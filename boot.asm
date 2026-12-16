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

    ; Stage 1: загружаем Stage 2 (8 секторов с LBA 8) в 0x7E00
    mov si, dap
    mov dl, [drv]
    mov ah, 0x42
    int 0x13
    jc .err

    mov dl, [drv]
    jmp 0x0000:STAGE2_ADDR

.err:
    mov si, m_er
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

drv      db 0
tick_end dd 0
m_ui     db 'SpheraOS/32', 13, 10, 'Enter=boot I=init.sp Esc=reb', 13, 10, 0
m_tog    db 13, 10, 'init.sp=', 0
m_ld     db 13, 10, 'Stage2...', 13, 10, 0
m_er     db 'S1 Err', 13, 10, 0

dap:
    db 16, 0
    dw STAGE2_SEC
    dw STAGE2_ADDR
    dw 0x0000
    dq STAGE2_LBA

    times 510 - ($ - $$) db 0
    dw 0xAA55