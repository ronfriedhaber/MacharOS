; QEMU enters the Xen PVH entry point in 32-bit protected mode.
bits 32
global sqlite_entry
extern sqlite_main

section .note.Xen note alloc align=4
    dd 4, 4, 18
    db "Xen", 0
    dd sqlite_entry

section .text
sqlite_entry:
    cli
    lgdt [gdt_pointer]
    jmp 8:.protected
.protected:
    mov ax, 16
    mov ds, ax
    mov es, ax
    mov ss, ax

    ; Enable PAE and SSE, then install an identity map for the first 8 MiB.
    mov eax, cr4
    or eax, (1 << 5) | (1 << 9) | (1 << 10)
    mov cr4, eax
    mov eax, pml4
    mov cr3, eax
    mov ecx, 0xc0000080
    rdmsr
    or eax, 1 << 8
    wrmsr
    mov eax, cr0
    and eax, ~((1 << 2) | (1 << 3))
    or eax, (1 << 31) | (1 << 1)
    mov cr0, eax
    jmp 24:.long

bits 64
.long:
    cld
    fninit
    ldmxcsr [rel mxcsr_default]
    lea rsp, [rel stack_top]
    call sqlite_main
.halt:
    hlt
    jmp .halt

section .rodata
align 8
mxcsr_default: dd 0x1f80
align 8
gdt:
    dq 0, 0x00cf9a000000ffff, 0x00cf92000000ffff, 0x00af9a000000ffff
gdt_pointer:
    dw $ - gdt - 1
    dd gdt

section .data
align 4096
pml4:
    dq pdpt + 3
    times 511 dq 0
pdpt:
    dq pd + 3
    times 511 dq 0
pd:
    dq 0x000083, 0x200083, 0x400083, 0x600083
    times 508 dq 0

section .bss
align 16
    resb 65536
stack_top:

section .note.GNU-stack noalloc noexec nowrite progbits
