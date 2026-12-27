; SPDX-License-Identifier: Proprietary
; shell/sp_script/scan.inc - SP block/label/function line scanner

; -----------------------------------------------------------------------------
;  Line/token scanning for blocks, labels and function bodies
; -----------------------------------------------------------------------------

; ESI=cursor, EDX=end -> ESI=next line, EAX=1 if first token non-empty
sp_next_token:
    push ebx
    push ecx
    push edx
    push edi
    mov edi, sp_scanbuf
    mov ecx, 255
    call sp_line_read
    mov ebx, esi
    mov esi, sp_scanbuf
    mov edi, sp_tok_buf
    mov ecx, 23
    call sp_take_word
    mov esi, ebx
    xor eax, eax
    cmp byte [sp_tok_buf], 0
    je .out
    mov eax, 1
.out:
    pop edi
    pop edx
    pop ecx
    pop ebx
    ret

; ESI=cursor -> ESI after matching ELSE/ENDIF (or EOF)
sp_scan_else:
    push ebx
    xor ebx, ebx
.loop:
    cmp esi, edx
    jae .done
    call sp_next_token
    test eax, eax
    jz .loop
    mov [sp_scan_cursor], esi
    mov esi, sp_tok_buf
    mov edi, str_sp_if
    call stricmp
    test eax, eax
    jnz .is_if
    mov esi, sp_tok_buf
    mov edi, str_sp_endif
    call stricmp
    test eax, eax
    jnz .is_endif
    mov esi, sp_tok_buf
    mov edi, str_sp_fi
    call stricmp
    test eax, eax
    jnz .is_endif
    mov esi, sp_tok_buf
    mov edi, str_sp_else
    call stricmp
    test eax, eax
    jnz .is_else
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_if:
    inc ebx
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_endif:
    test ebx, ebx
    jz .found
    dec ebx
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_else:
    test ebx, ebx
    jz .found
    mov esi, [sp_scan_cursor]
    jmp .loop
.found:
    mov esi, [sp_scan_cursor]
.done:
    pop ebx
    ret

; ESI=cursor -> ESI after matching ENDIF (or EOF)
sp_scan_endif:
    push ebx
    xor ebx, ebx
.loop:
    cmp esi, edx
    jae .done
    call sp_next_token
    test eax, eax
    jz .loop
    mov [sp_scan_cursor], esi
    mov esi, sp_tok_buf
    mov edi, str_sp_if
    call stricmp
    test eax, eax
    jnz .is_if
    mov esi, sp_tok_buf
    mov edi, str_sp_endif
    call stricmp
    test eax, eax
    jnz .is_endif
    mov esi, sp_tok_buf
    mov edi, str_sp_fi
    call stricmp
    test eax, eax
    jnz .is_endif
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_if:
    inc ebx
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_endif:
    test ebx, ebx
    jz .found
    dec ebx
    mov esi, [sp_scan_cursor]
    jmp .loop
.found:
    mov esi, [sp_scan_cursor]
.done:
    pop ebx
    ret

; ESI=cursor -> ESI after matching ENDWHILE (or EOF)
sp_scan_endwhile:
    push ebx
    xor ebx, ebx
.loop:
    cmp esi, edx
    jae .done
    call sp_next_token
    test eax, eax
    jz .loop
    mov [sp_scan_cursor], esi
    mov esi, sp_tok_buf
    mov edi, str_sp_while
    call stricmp
    test eax, eax
    jnz .is_while
    mov esi, sp_tok_buf
    mov edi, str_sp_endwhile
    call stricmp
    test eax, eax
    jnz .is_end
    mov esi, sp_tok_buf
    mov edi, str_sp_endw
    call stricmp
    test eax, eax
    jnz .is_end
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_while:
    inc ebx
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_end:
    test ebx, ebx
    jz .found
    dec ebx
    mov esi, [sp_scan_cursor]
    jmp .loop
.found:
    mov esi, [sp_scan_cursor]
.done:
    pop ebx
    ret

; ESI=cursor -> ESI after matching ENDFUNC (or EOF); assumes depth 1
sp_skip_endfunc:
    push ebx
    mov ebx, 1
.loop:
    cmp esi, edx
    jae .done
    call sp_next_token
    test eax, eax
    jz .loop
    mov [sp_scan_cursor], esi
    mov esi, sp_tok_buf
    mov edi, str_sp_func
    call stricmp
    test eax, eax
    jnz .is_func
    mov esi, sp_tok_buf
    mov edi, str_sp_endfunc
    call stricmp
    test eax, eax
    jnz .is_end
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_func:
    inc ebx
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_end:
    dec ebx
    jz .found
    mov esi, [sp_scan_cursor]
    jmp .loop
.found:
    mov esi, [sp_scan_cursor]
.done:
    pop ebx
    ret

; EDI=label name -> EAX=1 and ESI after label line, or EAX=0
sp_find_label:
    push ebx
    push ecx
    push edx
    push esi
    push edi
    mov [sp_label_target], edi
    mov esi, [sp_buf_start]
    mov edx, [sp_buf_end]
.loop:
    mov edx, [sp_buf_end]
    cmp esi, edx
    jae .not_found
    mov edi, sp_scanbuf
    mov ecx, 255
    call sp_line_read
    mov ebx, esi
    mov esi, sp_scanbuf
    call sp_skip_ws
    jc .next
    cmp byte [esi], ':'
    jne .next
    inc esi
    call sp_skip_ws
    mov edi, sp_tok_buf
    mov ecx, 31
    call sp_take_word
    test edx, edx
    jz .next
    mov esi, sp_tok_buf
    mov edi, [sp_label_target]
    call stricmp
    test eax, eax
    jz .next
    mov esi, ebx
    mov eax, 1
    jmp .out
.next:
    mov esi, ebx
    jmp .loop
.not_found:
    xor eax, eax
.out:
    pop edi
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

