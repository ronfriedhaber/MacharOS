#ifndef ZZOS_SERVERD_H
#define ZZOS_SERVERD_H

#include "kvstore.h"

bool serverd_start(KvStore *store);
void serverd_poll(void);

#endif
