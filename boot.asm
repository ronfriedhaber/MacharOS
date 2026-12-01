bits 16
org 0x7c00

; E820 map at 0x4000, just above the page tables.
e820_count equ 0x4000
e820_entries equ 0x4008
e820_entry_size equ 24
e820_capacity equ (0x5000 - e820_entries) / e820_entry_size

    jmp 0x0000:start

start:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7c00
    cld

    ; Clear 0x10000–0x6ffff, including the kernel's .bss.
    xor ax, ax
    mov bx, 0x1000
.clear:
    mov es, bx
    xor di, di
    mov cx, 0x8000
    rep stosw
    add bx, 0x1000
    cmp bx, 0x7000
    jb .clear
    mov es, ax

    ; Read four 32 KiB chunks to 0x10000. DL is the BIOS drive number.
    mov bp, 4
.read:
    push bp
    push dx
    push ds
    mov si, disk_packet
    mov ah, 0x42
    sti
    int 0x13
    cli
    pop ds
    pop dx
    pop bp
    jc disk_error
    add word [disk_packet + 6], 0x800
    add word [disk_packet + 8], 64
    dec bp
    jnz .read

    call read_memory_map

    ; Enable A20.
    in al, 0x92
    and al, 0xfe
    or al, 2
    out 0x92, al

    ; Identity-map the first 2 MiB.
    xor ax, ax
    mov es, ax
    mov di, 0x1000
    mov cx, 0x1800
    cld
    rep stosw
    mov dword [es:0x1000], 0x2003
    mov dword [es:0x2000], 0x3003
    mov dword [es:0x3000], 0x0083

    xor ax, ax
    mov ds, ax
    lgdt [gdt_pointer]

    mov eax, cr4
    or eax, 1 << 5                  ; PAE
    mov cr4, eax
    mov eax, 0x1000
    mov cr3, eax
    mov ecx, 0xc0000080             ; IA32_EFER
    rdmsr
    or eax, 1 << 8                  ; Long mode enable
    wrmsr
    mov eax, cr0
    or eax, (1 << 31) | 1           ; Paging and protected mode
    mov cr0, eax
    jmp 0x08:long_mode

read_memory_map:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov word [e820_count], 0
    mov di, e820_entries
    xor ebx, ebx
.next:
    mov dword [es:di + 20], 1         ; Default for a 20-byte reply.
    mov eax, 0xe820
    mov edx, 0x534d4150              ; 'SMAP'
    mov ecx, e820_entry_size
    push ds
    push es
    push di
    sti
    int 0x15
    cli
    pop di
    pop es
    pop ds
    jc .done
    cmp eax, 0x534d4150
    jne .invalid
    cmp ecx, 20
    je .accept
    cmp ecx, e820_entry_size
    jne .invalid
    test byte [es:di + 20], 1
    jz .continue
.accept:
    inc word [e820_count]
    add di, e820_entry_size
.continue:
    test ebx, ebx
    jz .done
    cmp word [e820_count], e820_capacity
    jb .next
.invalid:
    mov word [e820_count], 0
.done:
    ret

disk_error:
    mov ax, 0x0e45                  ; Print 'E' on BIOS video output.
    xor bx, bx
    int 0x10
.halt:
    hlt
    jmp .halt

align 4, db 0
disk_packet:
    db 0x10, 0
    dw 64
    dw 0, 0x1000
    dq 1

align 8, db 0
gdt:
    dq 0
    dq 0x00af9a000000ffff           ; 64-bit code
    dq 0x00cf92000000ffff           ; Data
gdt_pointer:
    dw gdt_pointer - gdt - 1
    dd gdt

bits 64
long_mode:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov esp, 0x90000
    mov edi, e820_entries
    movzx esi, word [abs e820_count]
    mov eax, 0x10000
    call rax
.halt:
    hlt
    jmp .halt

times 510 - ($ - $$) db 0
dw 0xaa55
