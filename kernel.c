#include <stdint.h>
#include "mem.h"

enum {
    COM1 = 0x3f8,
    E820_USABLE = 1,
    PAGE_SIZE = 4096,
    HEAP_MIN = 0x100000,
    MAPPED_END = 0x200000,
};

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

static struct heap_range find_heap(const struct e820_entry *entries, unsigned count)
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

static void outb(unsigned short port, unsigned char value)
{
    __asm__ volatile ("outb %0, %1" : : "a"(value), "Nd"(port));
}

static unsigned char inb(unsigned short port)
{
    unsigned char value;
    __asm__ volatile ("inb %1, %0" : "=a"(value) : "Nd"(port));
    return value;
}

static void serial_putchar(unsigned char ch)
{
    while ((inb(COM1 + 5) & 0x20) == 0) {
    }
    outb(COM1, ch);
}

static void serial_write(const char *text)
{
    for (; *text; ++text) {
        serial_putchar((unsigned char)*text);
    }
}

static void serial_write_hex(uint64_t value)
{
    static const char digits[] = "0123456789abcdef";
    unsigned shift = 60;

    while (shift > 0 && (value >> shift) == 0) {
        shift -= 4;
    }
    serial_write("0x");
    for (;;) {
        serial_putchar(digits[(value >> shift) & 0xf]);
        if (shift == 0) {
            break;
        }
        shift -= 4;
    }
}

__attribute__((section(".text.entry"), noreturn))
void kernel_main(const struct e820_entry *entries, unsigned count)
{
    outb(COM1 + 1, 0x00);  // Disable UART interrupts.
    outb(COM1 + 3, 0x80);  // Enable the baud divisor registers.
    outb(COM1 + 0, 0x01);  // Set 115200 baud.
    outb(COM1 + 1, 0x00);
    outb(COM1 + 3, 0x03);  // Eight data bits, no parity, one stop bit.

    uintptr_t mem0;
    uint64_t meml;

    serial_write("zzos: hello from 64-bit C\r\n");
    struct heap_range heap = find_heap(entries, count);
    if (heap.size == 0) {
        serial_write("no usable memory\r\n");
        *(int *)0 = 0;
    }

    serial_write("heap: start=");
    serial_write_hex(heap.base);
    serial_write(" end=");
    serial_write_hex(heap.base + heap.size);
    serial_write(" size=");
    serial_write_hex(heap.size);
    serial_write("\r\n");
    mem0 = heap.base;meml=heap.base+heap.size;

    memcpy((char*)(mem0+5), "hello\0", 6);
    serial_write((char*)(mem0+5));


   for (;;) {
        __asm__ volatile ("hlt");
    }
}
