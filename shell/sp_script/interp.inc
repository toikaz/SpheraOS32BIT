; SPDX-License-Identifier: Proprietary
; shell/sp_script/interp.inc - SP script loader & interpreter loop

; -----------------------------------------------------------------------------
;  Script loader / interpreter loop
; -----------------------------------------------------------------------------
sp_run_path:                        ; ESI=path, EDX=quiet -> CF on error
    push ebp
    mov ebp, esp
    sub esp, 64
    mov [ebp - 4], esi              ; path
    mov [ebp - 8], edx              ; quiet
    mov dword [ebp - 12], 0         ; script buffer
    mov dword [ebp - 16], 0         ; script size
    mov dword [ebp - 20], 0         ; cursor
    mov dword [ebp - 24], 0         ; end
    mov dword [ebp - 32], 0         ; current raw line start
    mov eax, [sp_state]
    mov [ebp - 28], eax
    mov eax, [sp_buf_start]
    mov [ebp - 36], eax
    mov eax, [sp_buf_end]
    mov [ebp - 40], eax

    cmp byte [fat_mounted], 1
    jne .fail_fs

    mov eax, [sp_depth]
    cmp eax, SP_MAX_DEPTH
    jae .too_deep
    shl eax, 16
    add eax, SP_BUF
    mov [ebp - 12], eax

    mov esi, [ebp - 4]
    call split_path
    jc .not_found
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .not_found
    test byte [ENTRY_OUT + E_ATTR], 0x10
    jnz .is_dir
    mov eax, [ENTRY_OUT + E_SIZE]
    mov [ebp - 16], eax
    cmp eax, SP_MAX
    ja .too_large
    mov eax, [ENTRY_OUT + E_CLUSTER]
    mov edx, [ebp - 16]
    mov edi, [ebp - 12]
    call read_file_to_buf
    cmp eax, [ebp - 16]
    jb .io_err
    mov eax, [ebp - 16]
    test eax, eax
    jz .ok_empty

    ; Initialise per-level interpreter state.
    mov eax, [sp_depth]
    shl eax, 13
    add eax, SP_STATE_BASE
    mov [sp_state], eax
    mov dword [eax + SPO_VARN], 0
    mov dword [eax + SPO_FUNCN], 0
    mov dword [eax + SPO_CALLSP], 0
    mov dword [eax + SPO_LOOPSP], 0

    mov esi, [ebp - 12]
    mov [sp_buf_start], esi
    mov eax, [ebp - 16]
    add eax, esi
    mov [sp_buf_end], eax
    mov [ebp - 20], esi
    mov [ebp - 24], eax
    mov [ebp - 32], esi

    inc dword [sp_depth]

    call sp_scan_funcs
    mov esi, tag_kern
    mov edi, msg_sp_start
    call dlog_msg

.line_loop:
    mov esi, [ebp - 20]
    cmp esi, [ebp - 24]
    jae .run_done
    mov [ebp - 32], esi
    mov edi, LINE_BUF
    mov edx, [ebp - 24]
    mov ecx, 254
    call sp_line_read
    mov [ebp - 20], esi

    mov esi, LINE_BUF
    call sp_skip_ws
    jc .line_loop
    cmp byte [esi], '#'
    je .line_loop
    cmp byte [esi], ';'
    je .line_loop

    mov esi, LINE_BUF
    mov edi, sp_expbuf
    mov ecx, 1023
    call sp_expand

    mov esi, sp_expbuf
    mov edi, sp_tok_buf
    mov ecx, 23
    call sp_take_word
    mov [sp_arg_ptr], eax
    cmp byte [sp_tok_buf], 0
    je .line_loop
    cmp byte [sp_tok_buf], ':'
    je .line_loop

    mov esi, sp_expbuf
    mov edi, LINE_BUF
    mov ecx, 254
    call str_copy_n

    mov esi, sp_tok_buf
    mov edi, str_sp_set
    call stricmp
    test eax, eax
    jnz .do_set
    mov esi, sp_tok_buf
    mov edi, str_sp_let
    call stricmp
    test eax, eax
    jnz .do_set
    mov esi, sp_tok_buf
    mov edi, str_sp_unset
    call stricmp
    test eax, eax
    jnz .do_unset
    mov esi, sp_tok_buf
    mov edi, str_sp_if
    call stricmp
    test eax, eax
    jnz .do_if
    mov esi, sp_tok_buf
    mov edi, str_sp_else
    call stricmp
    test eax, eax
    jnz .do_else
    mov esi, sp_tok_buf
    mov edi, str_sp_endif
    call stricmp
    test eax, eax
    jnz .line_loop
    mov esi, sp_tok_buf
    mov edi, str_sp_fi
    call stricmp
    test eax, eax
    jnz .line_loop
    mov esi, sp_tok_buf
    mov edi, str_sp_while
    call stricmp
    test eax, eax
    jnz .do_while
    mov esi, sp_tok_buf
    mov edi, str_sp_endwhile
    call stricmp
    test eax, eax
    jnz .do_endwhile
    mov esi, sp_tok_buf
    mov edi, str_sp_endw
    call stricmp
    test eax, eax
    jnz .do_endwhile
    mov esi, sp_tok_buf
    mov edi, str_sp_break
    call stricmp
    test eax, eax
    jnz .do_break
    mov esi, sp_tok_buf
    mov edi, str_sp_continue
    call stricmp
    test eax, eax
    jnz .do_continue
    mov esi, sp_tok_buf
    mov edi, str_sp_func
    call stricmp
    test eax, eax
    jnz .do_func
    mov esi, sp_tok_buf
    mov edi, str_sp_endfunc
    call stricmp
    test eax, eax
    jnz .do_return
    mov esi, sp_tok_buf
    mov edi, str_sp_return
    call stricmp
    test eax, eax
    jnz .do_return
    mov esi, sp_tok_buf
    mov edi, str_sp_call
    call stricmp
    test eax, eax
    jnz .do_call
    mov esi, sp_tok_buf
    mov edi, str_sp_goto
    call stricmp
    test eax, eax
    jnz .do_goto
    mov esi, sp_tok_buf
    mov edi, str_sp_exit
    call stricmp
    test eax, eax
    jnz .run_done
    mov esi, sp_tok_buf
    mov edi, str_sp_inc
    call stricmp
    test eax, eax
    jnz .do_inc
    mov esi, sp_tok_buf
    mov edi, str_sp_dec
    call stricmp
    test eax, eax
    jnz .do_dec
    mov esi, sp_tok_buf
    mov edi, str_sp_input
    call stricmp
    test eax, eax
    jnz .do_input

    ; Ordinary shell command, with variable-expanded arguments.
    call parse_args
    cmp dword [argc], 0
    je .line_loop
    ; Commands are free to use EBP as a scratch register; our interpreter
    ; frame lives in EBP, so keep it safe across the call.
    push ebp
    call execute_command
    pop ebp
    jmp .line_loop

; ---- INPUT var [prompt] ----------------------------------------------------
.do_input:
    mov esi, [sp_arg_ptr]
    mov edi, sp_namebuf
    mov ecx, 31
    call sp_take_word
    test edx, edx
    jz .line_loop
    mov esi, eax
    call sp_skip_ws
    jc .input_read
    mov edi, sp_valbuf
    mov ecx, 255
    call sp_take_arg
    mov esi, sp_valbuf
    call print_string
.input_read:
    mov edi, sp_valbuf
    call getline
    mov edi, sp_valbuf
    call sp_trim_tail
    mov esi, sp_namebuf
    mov edi, sp_valbuf
    call sp_var_set
    test eax, eax
    jz .err_var_full
    jmp .line_loop

; ---- SET / LET -------------------------------------------------------------
.do_set:
    mov esi, [sp_arg_ptr]
    mov edi, sp_namebuf
    mov ecx, 31
    call sp_take_word
    test edx, edx
    jz .line_loop
    mov esi, eax
    call sp_skip_ws
    cmp byte [esi], '='
    jne .set_value
    inc esi
.set_value:
    mov edi, sp_valbuf
    mov ecx, 255
    call str_copy_n
    mov edi, sp_valbuf
    call sp_trim_tail
    mov esi, sp_namebuf
    mov edi, sp_valbuf
    call sp_var_set
    test eax, eax
    jz .err_var_full
    jmp .line_loop

.do_unset:
    mov esi, [sp_arg_ptr]
    mov edi, sp_namebuf
    mov ecx, 31
    call sp_take_word
    test edx, edx
    jz .line_loop
    mov esi, sp_namebuf
    call sp_var_unset
    jmp .line_loop

; ---- IF / ELSE / ENDIF -----------------------------------------------------
.do_if:
    mov esi, [sp_arg_ptr]
    call sp_eval_cond
    test eax, eax
    jnz .line_loop
    mov esi, [ebp - 20]
    mov edx, [ebp - 24]
    call sp_scan_else
    mov [ebp - 20], esi
    jmp .line_loop

.do_else:
    mov esi, [ebp - 20]
    mov edx, [ebp - 24]
    call sp_scan_endif
    mov [ebp - 20], esi
    jmp .line_loop

; ---- WHILE / BREAK / CONTINUE ---------------------------------------------
.do_while:
    mov esi, [sp_arg_ptr]
    call sp_eval_cond
    test eax, eax
    jz .while_skip
    mov ebx, [sp_state]
    mov ecx, [ebx + SPO_LOOPSP]
    cmp ecx, SP_LOOP_MAX
    jae .err_loop_full
    lea edx, [ebx + SPO_LOOP]
    mov eax, [ebp - 32]
    mov [edx + ecx*8], eax
    mov eax, [ebp - 20]
    mov [edx + ecx*8 + 4], eax
    inc dword [ebx + SPO_LOOPSP]
    jmp .line_loop
.while_skip:
    mov esi, [ebp - 20]
    mov edx, [ebp - 24]
    call sp_scan_endwhile
    mov [ebp - 20], esi
    jmp .line_loop

.do_endwhile:
    mov ebx, [sp_state]
    mov ecx, [ebx + SPO_LOOPSP]
    test ecx, ecx
    jz .err_loop_under
    dec ecx
    mov [ebx + SPO_LOOPSP], ecx
    lea edx, [ebx + SPO_LOOP]
    mov eax, [edx + ecx*8]
    mov [ebp - 20], eax
    jmp .line_loop

.do_break:
    mov ebx, [sp_state]
    mov ecx, [ebx + SPO_LOOPSP]
    test ecx, ecx
    jz .err_loop_under
    mov esi, [ebp - 20]
    mov edx, [ebp - 24]
    call sp_scan_endwhile
    mov [ebp - 20], esi
    dec dword [ebx + SPO_LOOPSP]
    jmp .line_loop

.do_continue:
    mov ebx, [sp_state]
    mov ecx, [ebx + SPO_LOOPSP]
    test ecx, ecx
    jz .err_loop_under
    dec ecx
    mov [ebx + SPO_LOOPSP], ecx
    lea edx, [ebx + SPO_LOOP]
    mov eax, [edx + ecx*8]
    mov [ebp - 20], eax
    jmp .line_loop

; ---- functions ------------------------------------------------------------
.do_func:
    mov esi, [ebp - 20]
    mov edx, [ebp - 24]
    call sp_skip_endfunc
    mov [ebp - 20], esi
    jmp .line_loop

.do_return:
    mov ebx, [sp_state]
    mov ecx, [ebx + SPO_CALLSP]
    test ecx, ecx
    jz .err_ret_outside
    dec ecx
    mov [ebx + SPO_CALLSP], ecx
    lea edx, [ebx + SPO_CALL]
    mov eax, [edx + ecx*4]
    mov [ebp - 20], eax
    jmp .line_loop

.do_call:
    mov esi, [sp_arg_ptr]
    mov edi, sp_namebuf
    mov ecx, 31
    call sp_take_word
    test edx, edx
    jz .err_bad_call

    mov esi, sp_namebuf
    call sp_func_find
    test eax, eax
    jz .err_fn_bad
    mov [sp_call_target], eax

    mov ebx, [sp_state]
    mov ecx, [ebx + SPO_CALLSP]
    cmp ecx, SP_CALL_MAX
    jae .err_call_full
    lea edx, [ebx + SPO_CALL]
    mov eax, [ebp - 20]
    mov [edx + ecx*4], eax
    inc dword [ebx + SPO_CALLSP]

    ; Clear $1..$9, then fill them from the call arguments.
    mov esi, [sp_arg_ptr]
    mov edi, sp_namebuf
    mov ecx, 31
    call sp_take_word
    mov [sp_call_rest], eax

    mov byte [sp_namebuf2], '1'
    mov byte [sp_namebuf2 + 1], 0
.clear_args:
    mov byte [sp_valbuf], 0
    mov esi, sp_namebuf2
    mov edi, sp_valbuf
    call sp_var_set
    inc byte [sp_namebuf2]
    cmp byte [sp_namebuf2], '9'
    jbe .clear_args

    mov byte [sp_namebuf2], '1'
.fill_args:
    mov esi, [sp_call_rest]
    call sp_skip_ws
    jc .args_done
    mov edi, sp_valbuf
    mov ecx, 63
    call sp_take_arg
    mov [sp_call_rest], eax
    mov esi, sp_namebuf2
    mov edi, sp_valbuf
    call sp_var_set
    inc byte [sp_namebuf2]
    cmp byte [sp_namebuf2], '9'
    jbe .fill_args
.args_done:
    mov eax, [sp_call_target]
    mov [ebp - 20], eax
    jmp .line_loop

; ---- GOTO -----------------------------------------------------------------
.do_goto:
    mov esi, [sp_arg_ptr]
    mov edi, sp_namebuf
    mov ecx, 31
    call sp_take_word
    test edx, edx
    jz .err_lb_bad
    mov edi, sp_namebuf
    call sp_find_label
    test eax, eax
    jz .err_lb_bad
    mov [ebp - 20], esi
    jmp .line_loop

; ---- INC / DEC ------------------------------------------------------------
.do_inc:
    mov dword [sp_inc_flag], 0
    jmp .inc_common
.do_dec:
    mov dword [sp_inc_flag], 1
    nop
.inc_common:
    mov esi, [sp_arg_ptr]
    mov edi, sp_namebuf
    mov ecx, 31
    call sp_take_word
    test edx, edx
    jz .line_loop
    mov esi, eax
    call sp_skip_ws
    jc .inc_default
    call sp_parse_int
    test edx, edx
    jz .inc_default
    mov [sp_tmpint], eax
    jmp .inc_read
.inc_default:
    mov dword [sp_tmpint], 1
.inc_read:
    mov esi, sp_namebuf
    call sp_var_find
    test eax, eax
    jz .inc_from_zero
    mov esi, eax
    call sp_parse_int
    test edx, edx
    jz .inc_from_zero
    jmp .inc_apply
.inc_from_zero:
    xor eax, eax
.inc_apply:
    mov ecx, [sp_tmpint]
    cmp dword [sp_inc_flag], 0
    jne .inc_sub
    add eax, ecx
    jmp .inc_store
.inc_sub:
    sub eax, ecx
.inc_store:
    mov edi, sp_itoabuf
    call sp_itoa
    mov esi, sp_namebuf
    mov edi, sp_itoabuf
    call sp_var_set
    test eax, eax
    jz .err_var_full
    jmp .line_loop

; ---- interpreter errors ---------------------------------------------------
.err_var_full:
    mov esi, msg_sp_var_full
    call print_string
    jmp .abort
.err_fn_bad:
    mov esi, msg_sp_fn_bad
    call print_string
    mov esi, sp_namebuf
    call print_string
    call print_nl
    jmp .abort
.err_lb_bad:
    mov esi, msg_sp_lb_bad
    call print_string
    mov esi, sp_namebuf
    call print_string
    call print_nl
    jmp .abort
.err_call_full:
    mov esi, msg_sp_call_of
    call print_string
    jmp .abort
.err_loop_full:
    mov esi, msg_sp_loop_of
    call print_string
    jmp .abort
.err_loop_under:
    mov esi, msg_sp_loop_un
    call print_string
    jmp .abort
.err_ret_outside:
    mov esi, msg_sp_ret_bad
    call print_string
    jmp .abort
.err_bad_call:
    mov esi, msg_sp_bad_call
    call print_string
.abort:
    jmp .run_done

; ---- script exit ----------------------------------------------------------
.run_done:
    dec dword [sp_depth]
    mov esi, tag_kern
    mov edi, msg_sp_exit
    call dlog_msg
.ok_empty:
    mov eax, [ebp - 28]
    mov [sp_state], eax
    mov eax, [ebp - 36]
    mov [sp_buf_start], eax
    mov eax, [ebp - 40]
    mov [sp_buf_end], eax
    mov eax, 1
    add esp, 64
    pop ebp
    clc
    ret

.fail_fs:
    mov esi, msg_not_fat32_drv
    jmp .report
.too_deep:
    mov esi, msg_sp_too_deep
    jmp .report
.not_found:
    mov esi, msg_file_not_found
    jmp .report
.is_dir:
    mov esi, msg_is_dir
    jmp .report
.too_large:
    mov esi, msg_sp_too_large
    jmp .report
.io_err:
    mov esi, msg_io_error
.report:
    mov [sp_err_msg], esi
    cmp dword [ebp - 8], 0
    jne .quiet
    mov esi, [sp_err_msg]
    call print_string
    jmp .fail_out
.quiet:
    cmp esi, msg_file_not_found
    je .fail_out
    mov edi, [sp_err_msg]
    mov esi, tag_warn
    call dlog_msg
.fail_out:
    mov eax, [ebp - 28]
    mov [sp_state], eax
    mov eax, [ebp - 36]
    mov [sp_buf_start], eax
    mov eax, [ebp - 40]
    mov [sp_buf_end], eax
    xor eax, eax
    add esp, 64
    pop ebp
    stc
    ret

cmd_sp:
    pushad
    cmp dword [argc], 2
    jb .usage
    mov esi, [argv + 4]
    xor edx, edx
    call sp_run_path
    popad
    ret
.usage:
    mov esi, msg_sp_usage
    call print_string
    popad
    ret

edit_was_1024 db 0

; ---- strings for the cross-drive commands ---------------------------------
init_sp_path        db '/INIT.SP', 0
msg_usage_move      db 'Usage: MOVE source destination', 10, 0
msg_copy_same       db 'Source and destination are the same.', 10, 0
msg_copy_self       db 'Cannot copy a directory into itself.', 10, 0
msg_copy_depth      db 'Directory nesting is too deep.', 10, 0
autoexec_sp_path    db '/AUTOEXEC.SP', 0
msg_log_autoexec    db 'autoexec.sp start', 0
msg_log_autoexec_skip db 'autoexec.sp skipped (init disabled)', 0