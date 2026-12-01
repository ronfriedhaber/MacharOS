ENTRY(kernel_main)

SECTIONS
{
    . = 0x10000;
    .text : {
        KEEP(*(.text.entry))
        *(.text .text.*)
    }
    .rodata : { *(.rodata .rodata.*) }
    .data : { *(.data .data.*) }
    ASSERT(. <= 0x30000, "Kernel exceeds the 128 KiB disk load")

    .bss : { *(.bss .bss.*) *(COMMON) }
    ASSERT(. <= 0x70000, "Kernel BSS exceeds the cleared region")

    /DISCARD/ : { *(.eh_frame*) *(.comment) *(.note*) }
}
