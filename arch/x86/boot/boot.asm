[BITS 16]
[ORG 0x7C00]

STAGE2_LBA     equ 8
STAGE2_SEC     equ 8
STAGE2_ADDR    equ 0x7E00
INIT_FLAG_ADDR equ 0x0500

start:
    jmp short go16
    nop
    times 87 db 0

go16:
    cli
    cld
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov sp, 0x7C00
    sti
    mov [drv], dl
    mov [es:0x0501], dl

    mov ax, 3
    int 0x10

    mov byte [es:INIT_FLAG_ADDR], 1

    mov si, m_ui
    call puts

    mov eax, [es:0x46C]
    add eax, 36
    mov [tick_end], eax

.key:
    mov ah, 1
    int 0x16
    jz .tick
    xor ah, ah
    int 0x16
    cmp al, 13
    je .boot
    cmp al, 27
    je .reb
    or al, 0x20
    cmp al, 'i'
    je .tog_init
    jmp .key

.tog_init:
    xor byte [es:INIT_FLAG_ADDR], 1
    mov si, m_tog
    call puts
    mov al, '0'
    add al, [es:INIT_FLAG_ADDR]
    mov ah, 0x0E
    mov bx, 7
    int 0x10
    jmp .key

.tick:
    mov eax, [es:0x46C]
    cmp eax, [tick_end]
    jb .key
    jmp .boot

.reb:
    mov al, 0xFE
    out 0x64, al
    int 0x19
    cli
    hlt
    jmp $

.boot:
    mov si, m_ld
    call puts

    ; Stage 1: load Stage 2 (8 sectors from LBA 8) -> 0x7E00 with 3x retry + reset
    mov cx, 3
.rd_try:
    push cx
    mov si, dap
    mov dl, [drv]
    mov ah, 0x42
    int 0x13
    pop cx
    jnc .rd_ok
    mov [err_code], ah
    push cx
    xor ah, ah
    mov dl, [drv]
    int 0x13
    pop cx
    loop .rd_try
    jmp .err

.rd_ok:
    mov dl, [drv]
    jmp 0x0000:STAGE2_ADDR

.err:
    mov si, m_er
    call puts
    mov al, [err_code]
    call put_hex8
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

put_hex8:
    push ax
    shr al, 4
    call .nib
    pop ax
    and al, 0x0F
.nib:
    add al, '0'
    cmp al, '9'
    jbe .out
    add al, 7
.out:
    mov ah, 0x0E
    mov bx, 7
    int 0x10
    ret

drv      db 0
err_code db 0
tick_end dd 0
m_ui     db 'SpheraOS/32', 13, 10, 'Enter=boot I=init.sp Esc=reb', 13, 10, 0
m_tog    db 13, 10, 'init.sp=', 0
m_ld     db 13, 10, 'Stage2...', 13, 10, 0
m_er     db 'S1 Err 0x', 0

dap:
    db 16, 0
    dw STAGE2_SEC
    dw STAGE2_ADDR
    dw 0x0000
    dq STAGE2_LBA

    times 510 - ($ - $$) db 0
    dw 0xAA55
