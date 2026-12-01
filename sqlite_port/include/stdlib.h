#ifndef ZZOS_SQLITE_STDLIB_H
#define ZZOS_SQLITE_STDLIB_H
#include <stddef.h>
int abs(int);
void qsort(void *, size_t, size_t, int (*)(const void *, const void *));
_Noreturn void abort(void);
#endif
