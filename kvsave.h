#ifndef ZZOS_KVSAVE_H
#define ZZOS_KVSAVE_H

#include "kvstore.h"

// Configure persistence and restore into an empty store. Scratch must be separate.
bool kvstore_restore(KvStore *store, void *scratch, size_t bytes);
bool kvstore_save(const KvStore *store);

// Shared command response for a set, including any automatic save failure.
const char *kvstore_update(KvStore *store, const char *key, const char *value);

#endif
