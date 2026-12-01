#include "mem.h"

void *memcpy(void *restrict dest, const void *restrict src, size_t count)
{
    unsigned char *out = dest;
    const unsigned char *in = src;

    for (size_t i = 0; i < count; ++i) {
        out[i] = in[i];
    }

    return dest;
}
