#include "platform.h"
#include "arch/cc.h"
#include "dbg.h"
#include "string.h"

static uint64_t start_ticks;
static uint64_t ticks_per_ms;

static void outb(uint16_t port, uint8_t value)
{
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}

static uint8_t inb(uint16_t port)
{
    uint8_t value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static uint64_t ticks(void)
{
    uint32_t low, high;
    __asm__ volatile ("lfence; rdtsc" : "=a"(low), "=d"(high) : : "memory");
    return ((uint64_t)high << 32) | low;
}

bool lwip_clock_start(void)
{
    // Measure the timestamp counter against a 10 ms one-shot on PIT channel 2.
    const unsigned count = 11932;
    uint8_t speaker = inb(0x61);
    outb(0x61, speaker & ~3u);
    outb(0x43, 0xb0);
    outb(0x42, count & 0xff);
    outb(0x42, count >> 8);
    uint64_t start = ticks();
    outb(0x61, (speaker & ~2u) | 1u);
    for (unsigned i = 0; i < 1000000; ++i) {
        if (inb(0x61) & 0x20) {
            start_ticks = ticks();
            ticks_per_ms = (start_ticks - start) / 10;
            break;
        }
        __asm__ volatile ("pause");
    }
    outb(0x61, speaker);
    return ticks_per_ms != 0;
}

uint32_t sys_now(void)
{
    return (ticks() - start_ticks) / ticks_per_ms;
}

uint32_t lwip_random(void)
{
    static uint32_t state;
    if (!state) {
        state = (uint32_t)ticks() | 1u;
    }
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return state;
}

_Noreturn void lwip_panic(const char *message)
{
    dbg_serial_write("lwIP: ");
    dbg_serial_write(message);
    dbg_serial_write("\r\n");
    for (;;) {
        __asm__ volatile ("hlt");
    }
}

void *memset(void *dest, int value, size_t size)
{
    unsigned char *bytes = dest;
    for (size_t i = 0; i < size; ++i) {
        bytes[i] = (unsigned char)value;
    }
    return dest;
}

void *memmove(void *dest, const void *src, size_t size)
{
    unsigned char *out = dest;
    const unsigned char *in = src;
    if ((uintptr_t)out < (uintptr_t)in) {
        for (size_t i = 0; i < size; ++i) {
            out[i] = in[i];
        }
    } else {
        while (size) {
            --size;
            out[size] = in[size];
        }
    }
    return dest;
}

int memcmp(const void *left, const void *right, size_t size)
{
    const unsigned char *a = left;
    const unsigned char *b = right;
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
    return end - text;
}

int strncmp(const char *a, const char *b, size_t size)
{
    while (size && *a && *a == *b) {
        ++a;
        ++b;
        --size;
    }
    return size ? (unsigned char)*a - (unsigned char)*b : 0;
}

int atoi(const char *text)
{
    // lwIP uses this for the decimal suffix of interface names.
    unsigned value = 0;
    while (*text >= '0' && *text <= '9') {
        unsigned digit = *text++ - '0';
        if (value > (255u - digit) / 10u) {
            return 0;
        }
        value = value * 10 + digit;
    }
    return (int)value;
}
