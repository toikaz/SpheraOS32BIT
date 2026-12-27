; SPDX-License-Identifier: Proprietary
; lib/glob.inc - Case-insensitive glob matching ('*', '?')

; -----------------------------------------------------------------------------
;  Glob matching ('*', '?', case insensitive)
; -----------------------------------------------------------------------------
glob_match:                         ; ESI=pattern, EDI=text -> EAX=1/0
    push ebx
    push ecx
    push edx
    push esi
    push edi
    xor ebx, ebx
    xor ecx, ecx
.loop:
    mov al, [edi]
    test al, al
    jz .end_text
    mov al, [esi]
    test al, al
    jz .back
    cmp al, '*'
    je .star
    cmp al, '?'
    je .advance
    mov dl, [edi]
    call toupper_al
    call toupper_dl
    cmp al, dl
    je .advance
.back:
    test ebx, ebx
    jz .no
    inc ecx
    mov esi, ebx
    inc esi
    mov edi, ecx
    jmp .loop
.advance:
    inc esi
    inc edi
    jmp .loop
.star:
    mov ebx, esi
    inc esi
    mov ecx, edi
    jmp .loop
.end_text:
.skip_star:
    cmp byte [esi], '*'
    jne .check_end
    inc esi
    jmp .skip_star
.check_end:
    cmp byte [esi], 0
    jne .no
    mov eax, 1
    jmp .out
.no:
    xor eax, eax
.out:
    pop edi
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

glob_list_match:                    ; ESI=name, EDI=list -> EAX=1/0
    pushad
    mov [gl_name], esi
    mov [gl_list], edi
.next:
    mov edi, [gl_list]
    mov al, [edi]
    test al, al
    jz .no
    cmp al, ','
    je .skip
    cmp al, ';'
    je .skip
    cmp al, ' '
    je .skip
    mov esi, edi
    mov edi, glob_buf
    xor ecx, ecx
.copy:
    lodsb
    test al, al
    jz .copied
    cmp al, ','
    je .sep
    cmp al, ';'
    je .sep
    cmp al, ' '
    je .sep
    cmp ecx, 63
    jae .copy
    stosb
    inc ecx
    jmp .copy
.sep:
    mov byte [edi], 0
    mov [gl_list], esi
    jmp .test
.copied:
    mov byte [edi], 0
    mov [gl_list], esi
.test:
    mov esi, glob_buf
    mov edi, [gl_name]
    call glob_match
    test eax, eax
    jnz .yes
    jmp .next
.skip:
    inc edi
    mov [gl_list], edi
    jmp .next
.yes:
    popad
    mov eax, 1
    ret
.no:
    popad
    xor eax, eax
    ret

