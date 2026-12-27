; SPDX-License-Identifier: Proprietary
; shell/sp_script/vars.inc - SP variable expansion ($name, $1..$9, $$)

; -----------------------------------------------------------------------------
;  Variable expansion ($name, ${name}, $1..$9, $$)
; -----------------------------------------------------------------------------
; ESI=src, EDI=dst, ECX=max chars
sp_expand:
    pushad
    xor ebx, ebx
.loop:
    mov al, [esi]
    test al, al
    jz .done
    cmp al, '$'
    je .dollar
.store:
    cmp ebx, ecx
    jae .store_skip
    mov [edi + ebx], al
.store_skip:
    inc ebx
    inc esi
    jmp .loop
.dollar:
    inc esi
    mov al, [esi]
    test al, al
    jz .literal_dollar
    cmp al, '$'
    je .escape_dollar
    cmp al, '{'
    je .braced
    mov ebp, sp_expname
    xor edx, edx
.name_loop:
    mov al, [esi]
    test al, al
    jz .name_done
    cmp al, 'A'
    jb .name_digit
    cmp al, 'Z'
    jbe .name_ok
    cmp al, 'a'
    jb .name_done
    cmp al, 'z'
    jbe .name_ok
    jmp .name_done
.name_digit:
    cmp al, '0'
    jb .name_us
    cmp al, '9'
    jbe .name_ok
.name_us:
    cmp al, '_'
    jne .name_done
.name_ok:
    cmp edx, 15
    jae .name_skip
    mov [ebp + edx], al
.name_skip:
    inc edx
    inc esi
    jmp .name_loop
.name_done:
    test edx, edx
    jz .literal_dollar
    mov eax, edx
    cmp eax, 15
    jbe .name_nul
    mov eax, 15
.name_nul:
    mov byte [ebp + eax], 0
    jmp .lookup
.literal_dollar:
    mov al, '$'
    jmp .store
.escape_dollar:
    inc esi
    mov al, '$'
    jmp .store
.braced:
    mov [sp_brace_src], esi
    inc esi
    mov ebp, sp_expname
    xor edx, edx
.brace_loop:
    mov al, [esi]
    test al, al
    jz .brace_unclosed
    cmp al, '}'
    je .brace_close
    cmp edx, 15
    jae .brace_skip
    mov [ebp + edx], al
.brace_skip:
    inc edx
    inc esi
    jmp .brace_loop
.brace_close:
    inc esi
    mov eax, edx
    cmp eax, 15
    jbe .brace_nul
    mov eax, 15
.brace_nul:
    mov byte [ebp + eax], 0
    jmp .lookup
.brace_unclosed:
    mov al, '$'
    cmp ebx, ecx
    jae .brace_skip_dollar
    mov [edi + ebx], al
.brace_skip_dollar:
    inc ebx
    mov esi, [sp_brace_src]
    jmp .loop
.lookup:
    mov [sp_exp_src], esi
    mov esi, sp_expname
    call sp_var_find
    test eax, eax
    jz .unknown
    mov esi, eax
.value_copy:
    mov al, [esi]
    test al, al
    jz .value_done
    cmp ebx, ecx
    jae .value_skip
    mov [edi + ebx], al
.value_skip:
    inc ebx
    inc esi
    jmp .value_copy
.value_done:
    mov esi, [sp_exp_src]
    jmp .loop
.unknown:
    mov al, '$'
    cmp ebx, ecx
    jae .unknown_1
    mov [edi + ebx], al
.unknown_1:
    inc ebx
    mov esi, sp_expname
.unknown_loop:
    mov al, [esi]
    test al, al
    jz .unknown_done
    cmp ebx, ecx
    jae .unknown_skip
    mov [edi + ebx], al
.unknown_skip:
    inc ebx
    inc esi
    jmp .unknown_loop
.unknown_done:
    mov esi, [sp_exp_src]
    jmp .loop
.done:
    mov eax, ebx
    cmp eax, ecx
    jbe .done_nul
    mov eax, ecx
.done_nul:
    mov byte [edi + eax], 0
    popad
    ret

