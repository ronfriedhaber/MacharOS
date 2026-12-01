#include <stdint.h>
#include "dbg.h"
#include "e820.h"
#include "mem.h"

__attribute__((section(".text.entry"), noreturn))
void kernel_main(const struct e820_entry *entries, unsigned count)
{
    uintptr_t mem0;
    uint64_t meml;

    dbg_serial_write("zzos: hello from 64-bit C\r\n");
    struct heap_range heap = find_heap(entries, count);
    if (heap.size == 0) {
        dbg_serial_write("no usable memory\r\n");
        *(int *)0 = 0;
    }

    mem0 = heap.base;meml=heap.base+heap.size;

    memcpy((char*)(mem0+5), "hello\0", 6);
    dbg_serial_write((char*)(mem0+5));


   for (;;) {
        __asm__ volatile ("hlt");
    }
}
