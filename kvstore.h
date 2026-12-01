#ifndef ZZOS_KVSTORE_H
#define ZZOS_KVSTORE_H

#include <stdbool.h>
#include <stddef.h>

typedef struct {
    char *key;
    char *value;
} KvEntry;

typedef struct {
    KvEntry *entries;  // Starts at the aligned buffer beginning and grows upward.
    char *string_top; // Starts at the buffer end and grows downward.
    size_t count;
} KvStore;

// The caller keeps the backing buffer available exclusively to the store.
void kvstore_init(KvStore *store, void *memory, size_t bytes);

// Copies both NUL-terminated strings. Returns false if the pair does not fit.
bool kvstore_set(KvStore *store, const char *key, const char *value);

// Returns NULL for a missing key. The result is valid until the next successful set.
const char *kvstore_get(const KvStore *store, const char *key);

// Sorts the current entries in place by key.
void kvstore_sort(KvStore *store);

#endif
