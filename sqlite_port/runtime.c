#include <stdint.h>
#include <string.h>
#include <math.h>

void *memset(void *dst, int value, size_t size)
{
    unsigned char *out = dst;
    for (size_t i = 0; i < size; ++i) {
        out[i] = (unsigned char)value;
    }
    return dst;
}

void *memmove(void *dst, const void *src, size_t size)
{
    unsigned char *out = dst;
    const unsigned char *in = src;
    if ((uintptr_t)out <= (uintptr_t)in) {
        for (size_t i = 0; i < size; ++i) {
            out[i] = in[i];
        }
    } else {
        while (size) {
            --size;
            out[size] = in[size];
        }
    }
    return dst;
}

int memcmp(const void *left, const void *right, size_t size)
{
    const unsigned char *a = left, *b = right;
    for (size_t i = 0; i < size; ++i) {
        if (a[i] != b[i]) {
            return a[i] - b[i];
        }
    }
    return 0;
}

size_t strlen(const char *text)
{
    const char *end = text;
    while (*end) {
        ++end;
    }
    return (size_t)(end - text);
}

int strcmp(const char *left, const char *right)
{
    while (*left && *left == *right) {
        ++left;
        ++right;
    }
    return (unsigned char)*left - (unsigned char)*right;
}

int strncmp(const char *left, const char *right, size_t size)
{
    while (size && *left && *left == *right) {
        ++left;
        ++right;
        --size;
    }
    return size ? (unsigned char)*left - (unsigned char)*right : 0;
}

char *strchr(const char *text, int ch)
{
    for (;;) {
        if ((unsigned char)*text == (unsigned char)ch) {
            return (char *)text;
        }
        if (!*text++) {
            return NULL;
        }
    }
}

char *strrchr(const char *text, int ch)
{
    const char *last = NULL;
    do {
        if ((unsigned char)*text == (unsigned char)ch) {
            last = text;
        }
    } while (*text++);
    return (char *)last;
}

size_t strspn(const char *text, const char *accept)
{
    size_t length = 0;
    while (text[length] && strchr(accept, text[length])) {
        ++length;
    }
    return length;
}

size_t strcspn(const char *text, const char *reject)
{
    size_t length = 0;
    while (!strchr(reject, text[length])) {
        ++length;
    }
    return length;
}

double fabs(double value)
{
    return __builtin_fabs(value);
}
