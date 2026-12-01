#ifndef ZZOS_E820_H
#define ZZOS_E820_H

#include <stdint.h>

struct e820_entry {
    uint64_t base;
    uint64_t length;
    uint32_t type;
    uint32_t attributes;
};

_Static_assert(sizeof(struct e820_entry) == 24, "E820 entry layout");

struct heap_range {
    uintptr_t base;
    uint64_t size;
};

struct heap_range find_heap(const struct e820_entry *entries, unsigned count);

#endif
