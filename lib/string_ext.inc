; SPDX-License-Identifier: Proprietary
; lib/string_ext.inc - Extended string helper routines

; -----------------------------------------------------------------------------
;  Small string helpers
; -----------------------------------------------------------------------------
str_copy_n:                         ; ESI=src, EDI=dst, ECX=max chars
    pushad
    xor ebx, ebx
.loop:
    cmp ebx, ecx
    jae .done
    mov al, [esi]
    test al, al
    jz .done
    mov [edi + ebx], al
    inc ebx
    inc esi
    jmp .loop
.done:
    mov byte [edi + ebx], 0
    popad
    ret

toupper_al:
    cmp al, 'a'
    jb .done
    cmp al, 'z'
    ja .done
    sub al, 32
.done:
    ret

toupper_dl:
    cmp dl, 'a'
    jb .done
    cmp dl, 'z'
    ja .done
    sub dl, 32
.done:
    ret

parse_u32:                          ; ESI=string -> EAX, CF=1 on error
    push ebx
    push ecx
    push edx
    push esi
    xor eax, eax
    cmp byte [esi], '0'
    jne .dec
    mov bl, [esi+1]
    cmp bl, 'x'
    je .hex
    cmp bl, 'X'
    je .hex
.dec:
    xor ecx, ecx
.dec_loop:
    mov bl, [esi]
    test bl, bl
    jz .ok
    cmp bl, '0'
    jb .bad
    cmp bl, '9'
    ja .bad
    imul eax, eax, 10
    sub bl, '0'
    movzx ebx, bl
    add eax, ebx
    inc esi
    inc ecx
    cmp ecx, 9
    ja .bad
    jmp .dec_loop
.hex:
    add esi, 2
    xor ecx, ecx
.hex_loop:
    mov bl, [esi]
    test bl, bl
    jz .ok
    cmp bl, '0'
    jb .hex_alpha
    cmp bl, '9'
    jbe .hex_digit
.hex_alpha:
    mov bl, [esi]
    or bl, 32
    cmp bl, 'a'
    jb .bad
    cmp bl, 'f'
    ja .bad
    movzx ebx, bl
    sub ebx, 'a' - 10
    jmp .hex_acc
.hex_digit:
    movzx ebx, bl
    sub ebx, '0'
.hex_acc:
    shl eax, 4
    add eax, ebx
    inc esi
    inc ecx
    cmp ecx, 8
    ja .bad
    jmp .hex_loop
.ok:
    clc
    jmp .out
.bad:
    stc
.out:
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

