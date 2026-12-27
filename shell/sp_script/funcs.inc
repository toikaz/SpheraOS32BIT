; SPDX-License-Identifier: Proprietary
; shell/sp_script/funcs.inc - SP function table pre-scan

; -----------------------------------------------------------------------------
;  Function table pre-scan
; -----------------------------------------------------------------------------
sp_scan_funcs:
    pushad
    mov esi, [sp_buf_start]
    mov edx, [sp_buf_end]
    mov ebx, esi
.loop:
    mov edx, [sp_buf_end]
    cmp ebx, edx
    jae .done
    mov esi, ebx
    mov edi, sp_scanbuf
    mov ecx, 255
    call sp_line_read
    mov ebx, esi
    mov esi, sp_scanbuf
    call sp_skip_ws
    jc .loop
    cmp byte [esi], '#'
    je .loop
    cmp byte [esi], ';'
    je .loop
    mov edi, sp_tok_buf
    mov ecx, 23
    call sp_take_word
    test edx, edx
    jz .loop
    mov esi, sp_tok_buf
    mov edi, str_sp_func
    call stricmp
    test eax, eax
    jz .loop
    ; Skip the FUNC token again to obtain the name that follows it.
    mov esi, sp_scanbuf
    call sp_skip_ws
    jc .loop
    mov edi, sp_tok_buf
    mov ecx, 23
    call sp_take_word
    mov esi, eax
    mov edi, sp_namebuf
    mov ecx, 15
    call sp_take_word
    test edx, edx
    jz .loop

    mov eax, [sp_state]
    mov ecx, [eax + SPO_FUNCN]
    cmp ecx, SP_FUNC_MAX
    jae .loop
    imul ecx, SP_FUNC_ENTRY
    lea edi, [eax + ecx + SPO_FUNCS]
    mov [sp_fn_entry], edi
    mov esi, sp_namebuf
    mov ecx, SP_VAR_NAMELEN - 1
    call str_copy_n
    mov edi, [sp_fn_entry]
    mov [edi + 16], ebx
    mov eax, [sp_state]
    inc dword [eax + SPO_FUNCN]
    jmp .loop
.done:
    popad
    ret

