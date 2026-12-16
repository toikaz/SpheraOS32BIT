[BITS 16]
[ORG 0x7E00]

KERNEL_LBA   equ 16
KERNEL_LOAD  equ 0x08000000          ; 64 MiB
BOUNCE_SEG   equ 0x1000              ; 0x10000..0x18000 (32 KiB)
BOUNCE_ADDR  equ 0x10000

stage2_entry:
    cli
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti
    mov [drv], dl

    ; Включаем A20 (Fast A20 через порт 0x92, не трогая bit 0 reset)
    in al, 0x92
    test al, 2
    jnz .a20_ok
    or al, 2
    and al, 0xFE
    out 0x92, al
.a20_ok:

    ; Копируем 8x16 BIOS ROM шрифт (4096 байт) в 0x5000 для 1024x768 консоли
    push es
    push ds
    mov ax, 0x1130
    mov bh, 0x06
    int 0x10                         ; ES:BP = 8x16 font
    mov ax, es
    mov ds, ax
    mov si, bp
    xor ax, ax
    mov es, ax
    mov di, 0x5000
    mov cx, 2048
    cld
    rep movsw
    pop ds
    pop es

    mov si, m_s2
    call puts

    ; Читаем 1-й сектор ядра (LBA 16), чтобы узнать точный размер kernel.bin (+4)
    mov word [dap_cnt], 1
    mov word [dap_off], 0
    mov word [dap_seg], BOUNCE_SEG
    mov dword [dap_lba], KERNEL_LBA
    mov dword [dap_lba+4], 0
    call rd13

    mov ax, BOUNCE_SEG
    mov es, ax
    mov eax, [es:4]                  ; kernel_end - kernel_start (в байтах)
    xor bx, bx
    mov es, bx

    test eax, eax
    jz .bad_hdr
    add eax, 511
    shr eax, 9                       ; eax = всего секторов
    mov [sec_left], eax

    mov dword [cur_lba], KERNEL_LBA
    mov dword [dst_addr], KERNEL_LOAD
    mov dword [dot_cnt], 0

.load_loop:
    mov eax, [sec_left]
    test eax, eax
    jz .boot_kernel

    cmp eax, 64
    jbe .chunk_ok
    mov eax, 64
.chunk_ok:
    mov [chunk_sec], ax
    mov [dap_cnt], ax
    mov word [dap_off], 0
    mov word [dap_seg], BOUNCE_SEG
    mov eax, [cur_lba]
    mov [dap_lba], eax
    mov dword [dap_lba+4], 0
    call rd13

    ; Временный переход в 32-bit PM для копирования 32 KiB в 0x08000000+
    cli
    lgdt [gdtr]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp 0x08:.pm_copy

[BITS 32]
.pm_copy:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov esi, BOUNCE_ADDR
    mov edi, [dst_addr]
    movzx ecx, word [chunk_sec]
    shl ecx, 7                       ; (секторов * 512) / 4 dword
    cld
    rep movsd
    mov [dst_addr], edi
    jmp 0x18:.pm16

[BITS 16]
.pm16:
    mov ax, 0x20
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov eax, cr0
    and eax, 0xFFFFFFFE
    mov cr0, eax
    jmp 0x0000:.rm_back

.rm_back:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    sti

    movzx eax, word [chunk_sec]
    add [cur_lba], eax
    sub [sec_left], eax

    inc dword [dot_cnt]
    test dword [dot_cnt], 31         ; точка каждые ~1 MiB
    jnz .load_loop
    mov al, '.'
    mov ah, 0x0E
    mov bx, 7
    int 0x10
    jmp .load_loop

.boot_kernel:
    mov si, m_go
    call puts

    cli
    lgdt [gdtr]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp 0x08:.pm_final

[BITS 32]
.pm_final:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x90000
    jmp 0x08:KERNEL_LOAD

[BITS 16]
.bad_hdr:
    mov si, m_hdr
    call puts
    cli
    hlt
    jmp $

rd13:
    mov si, dap
    mov dl, [drv]
    mov ah, 0x42
    int 0x13
    jc .err
    ret
.err:
    mov si, m_err
    call puts
    cli
    hlt
    jmp $

puts:
    lodsb
    test al, al
    jz .d
    mov ah, 0x0E
    mov bx, 7
    int 0x10
    jmp puts
.d:
    ret

drv       db 0
chunk_sec dw 0
sec_left  dd 0
cur_lba   dd 0
dst_addr  dd 0
dot_cnt   dd 0

m_s2      db 'Loading kernel+ExtFS', 0
m_go      db 13, 10, 'Booting 32-bit kernel...', 13, 10, 0
m_hdr     db 'Bad kernel hdr', 13, 10, 0
m_err     db 'Disk Err', 13, 10, 0

dap:
    db 16, 0
dap_cnt: dw 1
dap_off: dw 0
dap_seg: dw BOUNCE_SEG
dap_lba: dq KERNEL_LBA

gdt:
    dq 0                             ; 0x00: null
    dq 0x00CF9A000000FFFF            ; 0x08: 32-bit code
    dq 0x00CF92000000FFFF            ; 0x10: 32-bit data
    dq 0x00009A000000FFFF            ; 0x18: 16-bit code
    dq 0x000092000000FFFF            ; 0x20: 16-bit data
gdt_end:

gdtr:
    dw gdt_end - gdt - 1
    dd gdt
