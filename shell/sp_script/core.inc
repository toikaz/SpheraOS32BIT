; SPDX-License-Identifier: Proprietary
; shell/sp_script/core.inc - SP script runner core

; =============================================================================
;  SP script runner / interpreter
;
;  SP files are plain text, one command per line.  Lines starting with '#' or
;  ';' are comments.  Besides the normal shell commands the interpreter adds:
;
;    SET name value          LET name value        UNSET name
;    IF <cond> ... ELSE ... ENDIF
;    WHILE <cond> ... ENDWHILE
;    BREAK                   CONTINUE
;    FUNC name ... ENDFUNC   CALL name [args]      RETURN
;    GOTO label              :label                EXIT
;    INC name [n]            DEC name [n]
;
;  Conditions are:  <value>  |  NOT <value>  |  <a> <op> <b>  |
;                   EXISTS <path> | ISDIR <path> | ISFILE <path> |
;                   EMPTY <path>
;  Ops: == = != < > <= >=      Values may be quoted with double quotes.
;  $name and ${name} expand variables; $1..$9 are CALL arguments.
;
;  State is per nesting level so a script invoked from another script keeps
;  its own variables and stacks.
; =============================================================================
SP_BUF          equ 0x2B0000        ; 4 x 64 KiB script buffers
SP_LEVEL_SIZE   equ 0x10000
SP_MAX          equ 0x10000
SP_MAX_DEPTH    equ 4

SP_STATE_BASE   equ 0x2F0000        ; 8 KiB interpreter state per level
SP_STATE_SIZE   equ 0x2000
SP_VAR_MAX      equ 64
SP_VAR_NAMELEN  equ 16
SP_VAR_VALLEN   equ 64
SP_VAR_SIZE     equ 80
SP_FUNC_MAX     equ 12
SP_FUNC_ENTRY   equ 24
SP_CALL_MAX     equ 16
SP_LOOP_MAX     equ 16

SPO_VARS        equ 0
SPO_VARN        equ SP_VAR_MAX*SP_VAR_SIZE
SPO_FUNCS       equ SPO_VARN+4
SPO_FUNCN       equ SPO_FUNCS+SP_FUNC_MAX*SP_FUNC_ENTRY
SPO_CALL        equ SPO_FUNCN+4
SPO_CALLSP      equ SPO_CALL+SP_CALL_MAX*4
SPO_LOOP        equ SPO_CALLSP+4
SPO_LOOPSP      equ SPO_LOOP+SP_LOOP_MAX*8
SPO_END         equ SPO_LOOPSP+4

sp_depth        dd 0
sp_err_msg      dd 0
sp_state        dd 0
sp_buf_start    dd 0
sp_buf_end      dd 0
sp_arg_ptr      dd 0
sp_fn_entry     dd 0
sp_call_target  dd 0
sp_call_rest    dd 0
sp_scan_cursor  dd 0
sp_exp_src      dd 0
sp_brace_src    dd 0
sp_vs_name      dd 0
sp_vs_val       dd 0
sp_label_target dd 0
sp_fs_mode      dd 0
sp_fs_path      dd 0
sp_fs_res       dd 0
sp_num1         dd 0
sp_num2         dd 0
sp_cmpres       dd 0
sp_tmpint       dd 0
sp_inc_flag     dd 0

sp_scanbuf      times 256 db 0
sp_expbuf       times 1024 db 0
sp_cw1          times 256 db 0
sp_cw2          times 256 db 0
sp_cw3          times 256 db 0
sp_tok_buf      times 24 db 0
sp_namebuf      times 64 db 0
sp_namebuf2     times 64 db 0
sp_valbuf       times 256 db 0
sp_expname      times 64 db 0
sp_itoabuf      times 16 db 0

str_sp_set      db 'SET', 0
str_sp_let      db 'LET', 0
str_sp_unset    db 'UNSET', 0
str_sp_if       db 'IF', 0
str_sp_else     db 'ELSE', 0
str_sp_endif    db 'ENDIF', 0
str_sp_fi       db 'FI', 0
str_sp_while    db 'WHILE', 0
str_sp_endwhile db 'ENDWHILE', 0
str_sp_endw     db 'ENDW', 0
str_sp_break    db 'BREAK', 0
str_sp_continue db 'CONTINUE', 0
str_sp_func     db 'FUNC', 0
str_sp_endfunc  db 'ENDFUNC', 0
str_sp_return   db 'RETURN', 0
str_sp_call     db 'CALL', 0
str_sp_goto     db 'GOTO', 0
str_sp_exit     db 'EXIT', 0
str_sp_inc      db 'INC', 0
str_sp_dec      db 'DEC', 0
str_sp_input    db 'INPUT', 0
str_sp_not      db 'NOT', 0
str_sp_exists   db 'EXISTS', 0
str_sp_isdir    db 'ISDIR', 0
str_sp_isfile   db 'ISFILE', 0
str_sp_empty    db 'EMPTY', 0
str_sp_eq       db '==', 0
str_sp_assign   db '=', 0
str_sp_ne       db '!=', 0
str_sp_lt       db '<', 0
str_sp_gt       db '>', 0
str_sp_le       db '<=', 0
str_sp_ge       db '>=', 0
str_sp_zero     db '0', 0
str_sp_false    db 'FALSE', 0
str_sp_no       db 'NO', 0

msg_sp_usage    db 'Usage: SP script.sp', 10, 0
msg_sp_too_deep db 'SP: scripts nested too deeply.', 10, 0
msg_sp_too_large db 'SP: script is too large (max 64 KiB).', 10, 0
msg_sp_start    db 'SP script start', 0
msg_sp_exit     db 'SP script exit', 0
msg_sp_fn_bad   db 'SP: function not found: ', 0
msg_sp_lb_bad   db 'SP: label not found: ', 0
msg_sp_call_of  db 'SP: call stack overflow.', 10, 0
msg_sp_loop_of  db 'SP: loop stack overflow.', 10, 0
msg_sp_loop_un  db 'SP: loop stack underflow.', 10, 0
msg_sp_ret_bad  db 'SP: RETURN outside a function.', 10, 0
msg_sp_var_full db 'SP: too many variables.', 10, 0
msg_sp_bad_call db 'SP: CALL needs a function name.', 10, 0

