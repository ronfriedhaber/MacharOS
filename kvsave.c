#include "kvsave.h"
#include "mem.h"
#include "nvme.h"

enum { MAX_BLOCK_SIZE = 4096 };

typedef struct {
    uint64_t magic;
    uint64_t generation;
    uint64_t length;
    uint32_t payload_hash;
    uint32_t header_hash;
} Snapshot;

static const uint64_t snapshot_magic = 0x00317653534f5a5aull;
static const uint32_t hash_seed = 2166136261u;
static size_t snapshot_limit;
static bool autosave;

static uint32_t hash_bytes(uint32_t hash, const unsigned char *data, size_t bytes)
{
    while (bytes--) {
        hash = (hash ^ *data++) * 16777619u;
    }
    return hash;
}

static uint32_t header_hash(const Snapshot *header)
{
    return hash_bytes(hash_seed, (const unsigned char *)header, offsetof(Snapshot, header_hash));
}

static bool read_header(uint64_t start, Snapshot *header, bool *blank)
{
    unsigned char block[MAX_BLOCK_SIZE];
    if (!nvme_read(start, block, sizeof block)) {
        return false;
    }
    memcpy(header, block, sizeof *header);
    if (blank) {
        *blank = true;
        for (size_t i = 0; i < nvme_block_size(); ++i) {
            if (block[i]) {
                *blank = false;
                break;
            }
        }
    }
    return true;
}

static bool read_payload(uint64_t start, uint64_t slot_blocks, const Snapshot *header,
                         unsigned char *output, size_t capacity, bool *read_failed)
{
    uint64_t remaining = header->length;
    size_t block_size = nvme_block_size();
    if (!block_size || header->magic != snapshot_magic || !header->generation ||
        header->header_hash != header_hash(header) ||
        remaining / block_size + (remaining % block_size != 0) >= slot_blocks ||
        (output && remaining > capacity)) {
        return false;
    }

    unsigned char block[MAX_BLOCK_SIZE];
    uint32_t hash = hash_seed;
    while (remaining) {
        size_t length = remaining < block_size ? (size_t)remaining : block_size;
        if (!nvme_read(++start, block, sizeof block)) {
            if (read_failed) {
                *read_failed = true;
            }
            return false;
        }
        hash = hash_bytes(hash, block, length);
        if (output) {
            memcpy(output, block, length);
            output += length;
        }
        remaining -= length;
    }
    return hash == header->payload_hash;
}

static bool restore_entries(KvStore *store, char *data, size_t length)
{
    KvStore restored = *store;
    char *end = data + length;
    while (data < end) {
        char *key = data;
        while (data < end && *data) {
            ++data;
        }
        if (data == end) {
            return false;
        }
        char *value = ++data;
        while (data < end && *data) {
            ++data;
        }
        if (data == end || !kvstore_set(&restored, key, value)) {
            return false;
        }
        ++data;
    }
    *store = restored;
    return true;
}

bool kvstore_restore(KvStore *store, void *scratch, size_t bytes)
{
    snapshot_limit = bytes;
    autosave = nvme_init();
    if (store->count || !scratch || !autosave) {
        return false;
    }
    uint64_t slot_blocks = nvme_block_count() / 2;
    Snapshot headers[2];
    if (slot_blocks < 2 || !read_header(0, &headers[0], NULL) ||
        !read_header(slot_blocks, &headers[1], NULL)) {
        return false;
    }

    unsigned slot = headers[1].generation > headers[0].generation;
    for (unsigned i = 0; i < 2; ++i, slot ^= 1) {
        if (read_payload(slot * slot_blocks, slot_blocks, &headers[slot], scratch, bytes, NULL) &&
            restore_entries(store, scratch, headers[slot].length)) {
            return true;
        }
    }
    return false;
}

static bool snapshot_size(const KvStore *store, size_t *length)
{
    *length = 0;
    for (size_t i = 0; i < store->count; ++i) {
        const char *strings[] = {store->entries[i].key, store->entries[i].value};
        for (unsigned part = 0; part < 2; ++part) {
            const char *text = strings[part];
            do {
                if (*length == snapshot_limit) {
                    return false;
                }
                ++(*length);
            } while (*text++);
        }
    }
    return true;
}

static bool write_payload(const KvStore *store, uint64_t lba, size_t block_size,
                          uint32_t *hash)
{
    unsigned char block[MAX_BLOCK_SIZE];
    size_t used = 0;
    *hash = hash_seed;

    for (size_t i = 0; i < store->count; ++i) {
        const char *strings[] = {store->entries[i].key, store->entries[i].value};
        for (unsigned part = 0; part < 2; ++part) {
            const char *text = strings[part];
            do {
                block[used++] = *text;
                if (used == block_size) {
                    *hash = hash_bytes(*hash, block, used);
                    if (!nvme_write(lba++, block, sizeof block)) {
                        return false;
                    }
                    used = 0;
                }
            } while (*text++);
        }
    }

    if (!used) {
        return true;
    }
    *hash = hash_bytes(*hash, block, used);
    for (size_t i = used; i < block_size; ++i) {
        block[i] = 0;
    }
    return nvme_write(lba, block, sizeof block);
}

bool kvstore_save(const KvStore *store)
{
    size_t length;
    if (!autosave || !nvme_block_size() || !snapshot_size(store, &length)) {
        return false;
    }
    size_t block_size = nvme_block_size();
    uint64_t slot_blocks = nvme_block_count() / 2;
    if (slot_blocks < 2 || length / block_size + (length % block_size != 0) >= slot_blocks) {
        return false;
    }

    Snapshot headers[2];
    bool blank[2];
    if (!read_header(0, &headers[0], &blank[0]) ||
        !read_header(slot_blocks, &headers[1], &blank[1])) {
        return false;
    }
    bool read_failed = false;
    bool first_valid = read_payload(0, slot_blocks, &headers[0], NULL, 0, &read_failed);
    bool second_valid = read_payload(slot_blocks, slot_blocks, &headers[1], NULL, 0, &read_failed);
    if (read_failed) {
        return false;
    }
    if (!first_valid && !second_valid &&
        ((!blank[0] && headers[0].magic != snapshot_magic) ||
         (!blank[1] && headers[1].magic != snapshot_magic))) {
        return false;
    }
    unsigned newest = second_valid && (!first_valid || headers[1].generation > headers[0].generation);
    uint64_t generation = first_valid || second_valid ? headers[newest].generation : 0;
    if (generation == UINT64_MAX) {
        return false;
    }
    uint64_t start = generation ? (newest ^ 1u) * slot_blocks : 0;

    uint32_t payload_hash;
    if (!write_payload(store, start + 1, block_size, &payload_hash) || !nvme_flush()) {
        return false;
    }

    Snapshot header = {
        .magic = snapshot_magic,
        .generation = generation + 1,
        .length = length,
        .payload_hash = payload_hash,
    };
    header.header_hash = header_hash(&header);
    unsigned char block[MAX_BLOCK_SIZE];
    for (size_t i = 0; i < block_size; ++i) {
        block[i] = 0;
    }
    memcpy(block, &header, sizeof header);
    return nvme_write(start, block, sizeof block) && nvme_flush();
}

const char *kvstore_update(KvStore *store, const char *key, const char *value)
{
    if (!kvstore_set(store, key, value)) {
        return "store full";
    }
    if (autosave && !kvstore_save(store)) {
        return "save failed (update is in RAM)";
    }
    return "ok";
}
