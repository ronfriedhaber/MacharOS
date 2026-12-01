#include "e820.h"

enum {
    E820_USABLE = 1,
    PAGE_SIZE = 4096,
    HEAP_MIN = 0x100000,
    MAPPED_END = 0x200000,
};

static int page_is_usable(const struct e820_entry *entries, unsigned count,
                          uintptr_t page)
{
    uint64_t page_end = page + PAGE_SIZE;
    int usable = 0;

    for (unsigned i = 0; i < count; ++i) {
        const struct e820_entry *entry = &entries[i];
        if (entry->length == 0 || entry->base >= page_end) {
            continue;
        }
        uint64_t end = entry->base + entry->length;
        if (end < entry->base) {
            end = UINT64_MAX;
        }
        if (end <= page) {
            continue;
        }
        if (entry->type != E820_USABLE) {
            return 0;
        }
        if (entry->base <= page && end >= page_end) {
            usable = 1;
        }
    }
    return usable;
}

struct heap_range find_heap(const struct e820_entry *entries, unsigned count)
{
    struct heap_range best = {0, 0};
    struct heap_range current = {HEAP_MIN, 0};

    for (uintptr_t page = HEAP_MIN; page < MAPPED_END; page += PAGE_SIZE) {
        if (!page_is_usable(entries, count, page)) {
            current = (struct heap_range){page + PAGE_SIZE, 0};
            continue;
        }
        current.size += PAGE_SIZE;
        if (current.size > best.size) {
            best = current;
        }
    }
    return best;
}
