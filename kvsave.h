#ifndef ZZOS_KVSAVE_H
#define ZZOS_KVSAVE_H

#include "kvstore.h"

// Restore into an empty store. Scratch must be separate from its backing memory.
bool kvstore_restore(KvStore *store, void *scratch, size_t bytes);
bool kvstore_save(const KvStore *store, void *scratch, size_t bytes);

#endif
