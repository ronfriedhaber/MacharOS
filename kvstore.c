#include "kvstore.h"
#include "mem.h"
#include <stdint.h>

static size_t string_size(const char *text)
{
    const char *end = text;
    while (*end) {
        ++end;
    }
    return (size_t)(end - text) + 1;
}

static int key_order(const char *left, const char *right)
{
    while (*left && *left == *right) {
        ++left;
        ++right;
    }
    return (unsigned char)*left - (unsigned char)*right;
}

static size_t find_key(const KvStore *store, const char *key)
{
    size_t i = 0;
    while (i < store->count && key_order(store->entries[i].key, key) != 0) {
        ++i;
    }
    return i;
}

static void move_bytes(char *dest, const char *src, size_t size)
{
    if ((uintptr_t)dest < (uintptr_t)src) {
        for (size_t i = 0; i < size; ++i) {
            dest[i] = src[i];
        }
    } else {
        while (size > 0) {
            --size;
            dest[size] = src[size];
        }
    }
}

static bool replace_value(KvStore *store, size_t index, const char *value,
                          size_t new_size, size_t free_bytes)
{
    char *old = store->entries[index].value;
    size_t old_size = string_size(old);
    if (new_size > old_size && new_size - old_size > free_bytes) {
        return false;
    }

    // Keep the end of this value fixed and shift the packed strings below it.
    char *next = old + old_size - new_size;
    ptrdiff_t shift = next - old;
    char *start = store->strings;
    size_t prefix_size = old - start;

    if (shift < 0) {
        move_bytes(start + shift, start, prefix_size);
        if ((uintptr_t)value >= (uintptr_t)start && (uintptr_t)value < (uintptr_t)old) {
            value += shift;
        }
        move_bytes(next, value, new_size);
    } else {
        move_bytes(next, value, new_size);
        if (shift > 0) {
            move_bytes(start + shift, start, prefix_size);
        }
    }

    for (size_t i = 0; i < store->count; ++i) {
        KvEntry *entry = &store->entries[i];
        if (entry->key < old) {
            entry->key += shift;
        }
        if (entry->value < old) {
            entry->value += shift;
        }
    }
    store->entries[index].value = next;
    store->strings += shift;
    return true;
}

void kvstore_init(KvStore *store, void *memory, size_t bytes)
{
    size_t alignment = _Alignof(KvEntry);
    size_t padding = (alignment - (uintptr_t)memory % alignment) % alignment;
    store->entries = NULL;
    store->strings = NULL;
    store->count = 0;

    if (memory && bytes >= padding) {
        store->entries = (KvEntry *)((char *)memory + padding);
        store->strings = (char *)memory + bytes;
    }
}

bool kvstore_set(KvStore *store, const char *key, const char *value)
{
    if (!store->entries) {
        return false;
    }

    // The entry array grows forward and the packed strings grow backward.
    size_t free_bytes = store->strings - ((char *)store->entries + store->count * sizeof(KvEntry));
    size_t index = find_key(store, key);
    size_t value_size = string_size(value);
    if (index < store->count) {
        return replace_value(store, index, value, value_size, free_bytes);
    }

    size_t key_size = string_size(key);
    if (free_bytes < sizeof(KvEntry) || key_size > free_bytes - sizeof(KvEntry) ||
        value_size > free_bytes - sizeof(KvEntry) - key_size) {
        return false;
    }

    store->strings -= key_size;
    char *key_copy = memcpy(store->strings, key, key_size);
    store->strings -= value_size;
    char *value_copy = memcpy(store->strings, value, value_size);
    store->entries[store->count++] = (KvEntry){key_copy, value_copy};
    return true;
}

const char *kvstore_get(const KvStore *store, const char *key)
{
    size_t index = find_key(store, key);
    return index < store->count ? store->entries[index].value : NULL;
}

void kvstore_sort(KvStore *store)
{
    for (size_t i = 1; i < store->count; ++i) {
        KvEntry entry = store->entries[i];
        size_t pos = i;
        while (pos > 0 && key_order(entry.key, store->entries[pos - 1].key) < 0) {
            store->entries[pos] = store->entries[pos - 1];
            --pos;
        }
        store->entries[pos] = entry;
    }
}
