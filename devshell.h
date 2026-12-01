#ifndef ZZOS_DEVSHELL_H
#define ZZOS_DEVSHELL_H

#include "kvstore.h"

void devshell_run(KvStore *store, char *line, size_t line_size);

#endif
