; SPDX-License-Identifier: Proprietary
; lib/string.inc - Core string helper routines

; =============================================================================
;  String helpers
; =============================================================================
strlen:
    push esi
    xor eax, eax
.loop:
    cmp byte [esi+eax], 0
    je .done
    inc eax
    jmp .loop
.done:
    pop esi
    ret

stricmp:
    push ebx
    push esi
    push edi
.loop:
    mov al, [esi]
    mov bl, [edi]
    cmp al, 'a'
    jb .a1
    cmp al, 'z'
    ja .a1
    sub al, 32
.a1:
    cmp bl, 'a'
    jb .a2
    cmp bl, 'z'
    ja .a2
    sub bl, 32
.a2:
    cmp al, bl
    jne .no
    test al, al
    jz .yes
    inc esi
    inc edi
    jmp .loop
.yes:
    mov eax, 1
    jmp .out
.no:
    xor eax, eax
.out:
    pop edi
    pop esi
    pop ebx
    ret

memcpy:
    push ecx
    push esi
    push edi
    rep movsb
    pop edi
    pop esi
    pop ecx
    ret

memset:
    push eax
    push ecx
    push edi
    rep stosb
    pop edi
    pop ecx
    pop eax
    ret

