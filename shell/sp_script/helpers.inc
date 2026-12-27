; SPDX-License-Identifier: Proprietary
; shell/sp_script/helpers.inc - SP script helper routines

; -----------------------------------------------------------------------------
;  Small helpers
; -----------------------------------------------------------------------------

; DL=debug marker character; preserves every register and flag.
sp_dbg:
    pushfd
    pushad
    mov al, dl
    call print_char
    popad
    popfd
    ret

; ESI=start, EDX=end, EDI=dest (or 0), ECX=max chars
; -> ESI=next line, EAX=raw line length
sp_line_read:
    push ebx
    xor eax, eax
.copy:
    cmp esi, edx
    jae .eof
    mov bl, [esi]
    cmp bl, 13
    je .cr
    cmp bl, 10
    je .lf
    test edi, edi
    jz .nostore
    cmp eax, ecx
    jae .nostore
    mov [edi + eax], bl
.nostore:
    inc eax
    inc esi
    jmp .copy
.cr:
    inc esi
    cmp esi, edx
    jae .term
    cmp byte [esi], 10
    jne .term
    inc esi
    jmp .term
.lf:
    inc esi
.term:
.eof:
    test edi, edi
    jz .out
    mov ebx, eax
    cmp ebx, ecx
    jbe .nul
    mov ebx, ecx
.nul:
    mov byte [edi + ebx], 0
.out:
    pop ebx
    ret

; ESI=string -> CF=1 at end, else ESI at first non-space
sp_skip_ws:
.loop:
    mov al, [esi]
    cmp al, ' '
    je .next
    cmp al, 9
    je .next
    test al, al
    jz .end
    clc
    ret
.next:
    inc esi
    jmp .loop
.end:
    stc
    ret

; ESI=src, EDI=dst, ECX=max -> EAX=rest, EDX=length
sp_take_word:
    push ebx
    push esi
    xor edx, edx
.skip:
    mov al, [esi]
    cmp al, ' '
    je .skip1
    cmp al, 9
    je .skip1
    jmp .copy
.skip1:
    inc esi
    jmp .skip
.copy:
    mov al, [esi]
    test al, al
    jz .end
    cmp al, ' '
    je .end
    cmp al, 9
    je .end
    cmp edx, ecx
    jae .skipstore
    mov [edi + edx], al
.skipstore:
    inc edx
    inc esi
    jmp .copy
.end:
    mov ebx, edx
    cmp ebx, ecx
    jbe .nul
    mov ebx, ecx
.nul:
    mov byte [edi + ebx], 0
    mov edx, ebx
    mov eax, esi
    pop esi
    pop ebx
    ret

; ESI=src, EDI=dst, ECX=max; supports "quoted words"
; -> EAX=rest, EDX=length
sp_take_arg:
    push ebx
    push esi
    xor edx, edx
.skip:
    mov al, [esi]
    cmp al, ' '
    je .skip1
    cmp al, 9
    je .skip1
    jmp .start
.skip1:
    inc esi
    jmp .skip
.start:
    cmp al, '"'
    jne .plain
    inc esi
.quoted:
    mov al, [esi]
    test al, al
    jz .end
    cmp al, '"'
    je .close
    cmp edx, ecx
    jae .qskip
    mov [edi + edx], al
.qskip:
    inc edx
    inc esi
    jmp .quoted
.close:
    inc esi
    jmp .end
.plain:
.loop:
    mov al, [esi]
    test al, al
    jz .end
    cmp al, ' '
    je .end
    cmp al, 9
    je .end
    cmp edx, ecx
    jae .pskip
    mov [edi + edx], al
.pskip:
    inc edx
    inc esi
    jmp .loop
.end:
    mov ebx, edx
    cmp ebx, ecx
    jbe .nul
    mov ebx, ecx
.nul:
    mov byte [edi + ebx], 0
    mov edx, ebx
    mov eax, esi
    pop esi
    pop ebx
    ret

; EDI=string, strip trailing spaces/tabs
sp_trim_tail:
    push eax
    push edx
    push esi
    mov esi, edi
    xor eax, eax
.find:
    cmp byte [esi + eax], 0
    je .got
    inc eax
    jmp .find
.got:
.trim:
    test eax, eax
    jz .done
    mov dl, [esi + eax - 1]
    cmp dl, ' '
    je .cut
    cmp dl, 9
    je .cut
    jmp .done
.cut:
    dec eax
    mov byte [esi + eax], 0
    jmp .trim
.done:
    pop esi
    pop edx
    pop eax
    ret

; ESI=name -> EAX=value pointer or 0
sp_var_find:
    push ebx
    push ecx
    push edx
    push esi
    push edi
    mov ebx, [sp_state]
    test ebx, ebx
    jz .no
    mov ecx, [ebx + SPO_VARN]
    xor edx, edx
.loop:
    cmp edx, ecx
    jae .no
    mov eax, edx
    imul eax, SP_VAR_SIZE
    lea edi, [ebx + eax + SPO_VARS]
    call stricmp
    test eax, eax
    jnz .found
    inc edx
    jmp .loop
.found:
    mov eax, edx
    imul eax, SP_VAR_SIZE
    lea eax, [ebx + eax + SPO_VARS + SP_VAR_NAMELEN]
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

; ESI=name, EDI=value -> EAX=value pointer or 0
sp_var_set:
    push ebx
    push ecx
    push edx
    push esi
    push edi
    mov [sp_vs_name], esi
    mov [sp_vs_val], edi
    call sp_var_find
    test eax, eax
    jnz .have
    mov ebx, [sp_state]
    mov ecx, [ebx + SPO_VARN]
    cmp ecx, SP_VAR_MAX
    jae .full
    mov eax, ecx
    imul eax, SP_VAR_SIZE
    lea edi, [ebx + eax + SPO_VARS]
    mov esi, [sp_vs_name]
    mov ecx, SP_VAR_NAMELEN - 1
    call str_copy_n
    mov ebx, [sp_state]
    inc dword [ebx + SPO_VARN]
    mov eax, [ebx + SPO_VARN]
    dec eax
    imul eax, SP_VAR_SIZE
    lea eax, [ebx + eax + SPO_VARS + SP_VAR_NAMELEN]
.have:
    mov edi, eax
    mov esi, [sp_vs_val]
    mov ecx, SP_VAR_VALLEN - 1
    call str_copy_n
    mov eax, edi
    jmp .out
.full:
    xor eax, eax
.out:
    pop edi
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

; ESI=name, remove a variable if present
sp_var_unset:
    push eax
    push ebx
    push ecx
    push esi
    push edi
    call sp_var_find
    test eax, eax
    jz .done
    sub eax, SP_VAR_NAMELEN
    mov edi, eax
    mov ebx, [sp_state]
    mov ecx, [ebx + SPO_VARN]
    dec ecx
    mov eax, ecx
    imul eax, SP_VAR_SIZE
    lea esi, [ebx + eax + SPO_VARS]
    cmp esi, edi
    je .drop
    mov ecx, SP_VAR_SIZE
    call memcpy
.drop:
    mov ecx, [ebx + SPO_VARN]
    dec ecx
    mov [ebx + SPO_VARN], ecx
.done:
    pop edi
    pop esi
    pop ecx
    pop ebx
    pop eax
    ret

; ESI=name -> EAX=function body pointer or 0
sp_func_find:
    push ebx
    push ecx
    push edx
    push esi
    push edi
    mov ebx, [sp_state]
    mov ecx, [ebx + SPO_FUNCN]
    xor edx, edx
.loop:
    cmp edx, ecx
    jae .no
    mov eax, edx
    imul eax, SP_FUNC_ENTRY
    lea edi, [ebx + eax + SPO_FUNCS]
    call stricmp
    test eax, eax
    jnz .found
    inc edx
    jmp .loop
.found:
    mov eax, edx
    imul eax, SP_FUNC_ENTRY
    lea eax, [ebx + eax + SPO_FUNCS + 16]
    mov eax, [eax]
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

; ESI=string -> EAX=value, EDX=1 ok / 0 not a number
sp_parse_int:
    push ebx
    push ecx
    push edx
    push esi
    xor eax, eax
    xor ebx, ebx
    cmp byte [esi], '-'
    jne .plus
    mov ebx, 1
    inc esi
    jmp .digits
.plus:
    cmp byte [esi], '+'
    jne .digits
    inc esi
.digits:
    xor ecx, ecx
.loop:
    mov dl, [esi]
    cmp dl, '0'
    jb .end
    cmp dl, '9'
    ja .end
    imul eax, 10
    sub dl, '0'
    movzx edx, dl
    add eax, edx
    inc ecx
    inc esi
    jmp .loop
.end:
    test ecx, ecx
    jz .bad
    test ebx, ebx
    jz .ok
    neg eax
.ok:
    mov edx, 1
    jmp .out
.bad:
    xor edx, edx
.out:
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

; EAX=value, EDI=dest
sp_itoa:
    pushad
    mov ebx, edi
    test eax, eax
    jns .positive
    mov byte [ebx], '-'
    inc ebx
    neg eax
.positive:
    mov edi, sp_itoabuf + 15
    mov byte [edi], 0
    mov ebp, 10
.divide:
    xor edx, edx
    div ebp
    add dl, '0'
    dec edi
    mov [edi], dl
    test eax, eax
    jnz .divide
    mov esi, edi
    mov edi, ebx
.copy:
    mov al, [esi]
    test al, al
    jz .done
    mov [edi], al
    inc esi
    inc edi
    jmp .copy
.done:
    mov byte [edi], 0
    popad
    ret

; ESI=a, EDI=b -> EAX=-1/0/1
sp_str_cmp:
.loop:
    mov al, [esi]
    mov dl, [edi]
    cmp al, dl
    jb .less
    ja .greater
    test al, al
    jz .equal
    inc esi
    inc edi
    jmp .loop
.less:
    mov eax, -1
    ret
.greater:
    mov eax, 1
    ret
.equal:
    xor eax, eax
    ret

; ESI=string -> EAX=1 true / 0 false
sp_truth:
    push esi
    push edi
    cmp byte [esi], 0
    je .false
    mov edi, str_sp_zero
    call stricmp
    test eax, eax
    jnz .false
    mov edi, str_sp_false
    call stricmp
    test eax, eax
    jnz .false
    mov edi, str_sp_no
    call stricmp
    test eax, eax
    jnz .false
    mov eax, 1
    jmp .out
.false:
    xor eax, eax
.out:
    pop edi
    pop esi
    ret

