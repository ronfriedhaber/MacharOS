#include "dbg.h"
#include "devshell.h"
#include "e820.h"
#include "kvsave.h"
#ifdef ZZOS_NETWORK
#include "serverd.h"
#endif

__attribute__((section(".text.entry"), noreturn))
void kernel_main(const struct e820_entry *entries, unsigned count)
{
    dbg_serial_write("zzos: hello from 64-bit C\r\n");

    struct heap_range heap = find_heap(entries, count);
    if (heap.size) {
        KvStore store;
        char *memory = (char *)heap.base;
        size_t line_size = heap.size / 3;
        kvstore_init(&store, memory + line_size, heap.size - line_size);
        if (kvstore_restore(&store, memory, line_size)) {
            dbg_serial_write("store restored\r\n");
        }
#ifdef ZZOS_NETWORK
        dbg_serial_write(serverd_start(&store) ? "TCP store listening on port 7379\r\n" :
                         "TCP store unavailable\r\n");
#endif
        devshell_run(&store, memory, line_size);
    } else {
        dbg_serial_write("no usable memory\r\n");
    }

    for (;;) {
        __asm__ volatile ("hlt");
    }
}
