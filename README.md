# zzos

A tiny x86-64 BIOS OS with a freestanding C kernel. It has no runtime libraries.
On macOS, the build uses Clang, NASM, the `x86_64-elf` GNU binutils, and
Make. QEMU uses software emulation, so it works on Apple Silicon.

```sh
make
make run
```

QEMU prints `zzos: hello from 64-bit C`, the heap bounds, and a final `>`.
Press Ctrl+C to exit.

## How boot works

1. `make` puts the 512-byte boot sector from `boot.asm` in the
   first sector of the disk image and the raw kernel in the following sectors.
   The linker script at `linker.ld` places `kernel_main` at
   `0x10000` and checks that the kernel fits the reserved disk and memory regions.
2. The BIOS loads the first sector at `0x7c00` and starts it in 16-bit real
   mode. The bootloader clears 64 KiB at `0x10000` so the C kernel's
   uninitialized globals start at zero. It then uses the BIOS extended disk
   read to copy sectors 1 through 64 to that address. It queries the BIOS
   memory map with `INT 0x15`, `EAX = 0xE820`, and saves the entries at
   `0x4008` with the count at `0x4000`.
3. The bootloader enables A20 and sets up page tables that map the first 2 MiB
   of virtual memory to the same physical addresses. It loads a descriptor
   table with a 64-bit code segment, enables PAE and long mode, then turns on
   protected mode and paging. A far jump into the 64-bit code segment starts
   64-bit execution.
4. The 64-bit entry code sets the stack pointer to `0x90000` and calls
   `kernel_main` in `kernel.c` at `0x10000`, passing the memory map pointer
   and entry count in `RDI` and `ESI`. The kernel finds the largest run of
   usable 4 KiB pages between 1 MiB and 2 MiB, prints its start, exclusive
   end, and size to COM1, then halts. Maskable interrupts stay disabled
   after the final BIOS call because the kernel has no interrupt handlers yet.
