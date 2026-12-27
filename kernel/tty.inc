; SPDX-License-Identifier: Proprietary
; kernel/tty.inc - getchar / getline interactive line input

getchar:
.loop:
    call serial_try
    jnc .got
    call kbd_try
    jnc .got
    pause
    jmp .loop
.got:
    test al, al
    jz .loop
    ret

getline:
    push eax
    push ebx
    push esi
    push edi
    mov esi, edi
    xor ebx, ebx
.loop:
    call getchar
    cmp al, 10
    je .enter
    cmp al, 8
    je .backspace
    cmp al, 0x20
    jb .loop
    cmp al, 0x7E
    ja .loop
    cmp ebx, 254
    jae .loop
    mov [esi+ebx], al
    inc ebx
    call print_char
    jmp .loop
.backspace:
    test ebx, ebx
    jz .loop
    dec ebx
    mov al, 8
    call print_char
    mov al, ' '
    call print_char
    mov al, 8
    call print_char
    jmp .loop
.enter:
    mov byte [esi+ebx], 0
    mov al, 10
    call print_char
    pop edi
    pop esi
    pop ebx
    pop eax
    ret

