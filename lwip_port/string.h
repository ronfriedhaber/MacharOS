#ifndef ZZOS_LWIP_STRING_H
#define ZZOS_LWIP_STRING_H

#include "mem.h"

void *memset(void *dest, int value, size_t size);
void *memmove(void *dest, const void *src, size_t size);
int memcmp(const void *left, const void *right, size_t size);
int strncmp(const char *a, const char *b, size_t size);
size_t strlen(const char *text);

#endif
