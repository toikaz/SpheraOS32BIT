; =============================================================================
; sol_compile.inc — Solis v1.0 Release Bytecode Compiler (.sol -> SLB1)
; =============================================================================

MAX_VARS        equ 64
MAX_FUNCS       equ 32
MAX_BLOCKS      equ 16

BLK_REPEAT      equ 1
BLK_IF          equ 2
BLK_FN          equ 3
BLK_MAIN        equ 4
BLK_WHILE       equ 5

; Pre-pass: expands `import "file.sol"` lines into SOL_EXPANDED_BUF
sol_preprocess:
        pushad
        mov     esi, SOL_SRC_BUF
        mov     edi, SOL_EXP_BUF
.scan:
        call    skip_ws_nl
        mov     al, [esi]
        test    al, al
        jz      .done

        ; Check `import "path"`
        push    edi
        mov     edi, tok_import
        call    str_starts_with
        pop     edi
        je      .do_import

        ; Copy whole line
.cp_line:
        lodsb
        test    al, al
        jz      .done
        stosb
        cmp     al, 10
        jne     .cp_line
        jmp     .scan

.do_import:
        add     esi, 7                  ; past "import "
        call    skip_ws_quote
        push    edi
        mov     edi, imp_fname
        call    copy_until_quote_or_eol
        pop     edi
        call    skip_to_eol

        ; Read library file into SOL_FILE_BUF and inline into expanded buffer
        push    esi edi
        mov     eax, API_READFILE
        mov     ebx, imp_fname
        mov     ecx, SOL_FILE_BUF
        mov     edx, 32767
        int     60h
        pop     edi esi
        test    eax, eax
        js      .imp_err
        mov     byte [SOL_FILE_BUF + eax], 0

        push    esi
        mov     esi, SOL_FILE_BUF
.cp_lib:
        lodsb
        test    al, al
        jz      .cp_lib_done
        stosb
        jmp     .cp_lib
.cp_lib_done:
        mov     al, 10
        stosb
        pop     esi
        jmp     .scan

.imp_err:
        push    esi
        mov     esi, msg_imp_warn
        call    rt_puts
        mov     esi, imp_fname
        call    rt_println
        pop     esi
        jmp     .scan

.done:
        mov     byte [edi], 0
        popad
        ret

sol_compile_slb1:
        pushad
        call    sol_preprocess

        mov     edi, SOL_BC_BUF
        mov     dword [edi + 0], 31424C53h ; 'SLB1'
        mov     dword [edi + 4], 0
        mov     dword [edi + 8], 0
        add     edi, 12
        mov     [bc_ptr], edi
        mov     dword [str_len], 0
        mov     dword [var_count], 0
        mov     dword [fn_count], 0
        mov     dword [blk_sp], 0

        mov     esi, SOL_EXP_BUF
.scan:
        call    skip_ws_nl
        mov     al, [esi]
        test    al, al
        jz      .emit_halt

        cmp     al, '/'
        jne     .chk_rbrace
        cmp     byte [esi + 1], '/'
        jne     .chk_rbrace
        call    skip_to_eol
        jmp     .scan

.chk_rbrace:
        cmp     al, '}'
        jne     .chk_stmt
        inc     esi
        call    close_block
        jmp     .scan

.chk_stmt:
        mov     edi, tok_class
        call    str_starts_with
        je      .skip_line
        mov     edi, tok_fn
        call    str_starts_with
        je      .do_fn_def
        mov     edi, tok_var
        call    str_starts_with
        je      .do_var
        mov     edi, tok_if
        call    str_starts_with
        je      .do_if
        mov     edi, tok_while
        call    str_starts_with
        je      .do_while
        mov     edi, tok_repeat
        call    str_starts_with
        je      .do_repeat
        mov     edi, tok_call
        call    str_starts_with
        je      .do_call_fn
        mov     edi, tok_println
        call    str_starts_with
        je      .do_println
        mov     edi, tok_print_num
        call    str_starts_with
        je      .do_print_num
        mov     edi, tok_print
        call    str_starts_with
        je      .do_print
        mov     edi, tok_cls
        call    str_starts_with
        je      .do_cls
        mov     edi, tok_sleep
        call    str_starts_with
        je      .do_sleep
        mov     edi, tok_wait_key
        call    str_starts_with
        je      .do_wait_key
        mov     edi, tok_rep_line
        call    str_starts_with
        je      .do_replace_line
        mov     edi, tok_file_write
        call    str_starts_with
        je      .do_file_write
        mov     edi, tok_gui_win
        call    str_starts_with
        je      .do_gui_window
        mov     edi, tok_gui_rect
        call    str_starts_with
        je      .do_gui_rect
        mov     edi, tok_gui_pix
        call    str_starts_with
        je      .do_gui_pixel
        mov     edi, tok_gui_vid
        call    str_starts_with
        je      .do_gui_video
        mov     edi, tok_gui_text_num
        call    str_starts_with
        je      .do_gui_text_num
        mov     edi, tok_gui_text
        call    str_starts_with
        je      .do_gui_text
        mov     edi, tok_gui_wclose
        call    str_starts_with
        je      .do_gui_wclose
        mov     edi, tok_sys_shell
        call    str_starts_with
        je      .do_sys_shell
        mov     edi, tok_sys_exit
        call    str_starts_with
        je      .do_sys_exit

        ; Fallback: check if assignment `ident = expr`
        call    try_assign_stmt
        call    skip_to_eol
        jmp     .scan

.skip_line:
        call    skip_to_eol
        jmp     .scan

; fn name() { ... }  (skips library fn body during top-level flow using OP_JMP!)
.do_fn_def:
        add     esi, 3
        call    skip_ws
        mov     edi, tmp_ident
        call    copy_ident
        ; If it's `main`, just track block without skipping
        push    esi
        mov     esi, tmp_ident
        mov     edi, kw_main
        call    str_eq
        pop     esi
        je      .fn_is_main

        ; Emit JMP over function body (patched when '}' closes!)
        mov     al, OP_JMP
        call    emit_b
        mov     eax, [bc_ptr]
        mov     [tmp_patch], eax
        xor     ax, ax
        call    emit_w

        ; Record function entry offset in SOL_FN_NAMES / fn_offs
        mov     eax, [bc_ptr]
        sub     eax, SOL_BC_BUF + 12
        call    fn_register

        ; Push BLK_FN
        mov     ebx, [blk_sp]
        mov     byte [blk_type + ebx], BLK_FN
        mov     eax, [tmp_patch]
        mov     [blk_patch + ebx*4], eax
        inc     dword [blk_sp]
        call    skip_to_eol
        jmp     .scan

.fn_is_main:
        mov     ebx, [blk_sp]
        mov     byte [blk_type + ebx], BLK_MAIN
        inc     dword [blk_sp]
        call    skip_to_eol
        jmp     .scan

.do_call_fn:
        add     esi, 5                  ; past "call "
        call    skip_ws
        mov     edi, tmp_ident
        call    copy_ident
        call    fn_find                 ; EAX = bc offset (or -1)
        cmp     eax, -1
        je      .skip_line
        push    eax
        mov     al, OP_CALL_FN
        call    emit_b
        pop     eax
        call    emit_w
        call    skip_to_eol
        jmp     .scan

.do_var:
        add     esi, 4
        call    skip_ws
        mov     edi, tmp_ident
        call    copy_ident
        call    var_get_or_add
        push    eax
        call    skip_to_eq
        call    emit_expr
        pop     eax
        mov     bl, al
        mov     al, OP_STORE_VAR
        call    emit_b
        mov     al, bl
        call    emit_b
        call    skip_to_eol
        jmp     .scan

.do_while:
        add     esi, 6
        mov     eax, [bc_ptr]
        sub     eax, SOL_BC_BUF + 12
        mov     ebx, [blk_sp]
        mov     [blk_off + ebx*2], ax
        call    skip_to_lparen
        call    emit_val_arg
        call    skip_ws
        mov     al, [esi]
        cmp     al, '='
        je      .wh_eq
        cmp     al, '!'
        je      .wh_ne
        cmp     al, '<'
        je      .wh_lt
        mov     bl, OP_CMP_GT
        inc     esi
        jmp     .wh_rhs
.wh_eq: mov     bl, OP_CMP_EQ
        add     esi, 2
        jmp     .wh_rhs
.wh_ne: mov     bl, OP_CMP_NE
        add     esi, 2
        jmp     .wh_rhs
.wh_lt: mov     bl, OP_CMP_LT
        inc     esi
.wh_rhs:
        push    ebx
        call    emit_val_arg
        pop     ebx
        mov     al, bl
        call    emit_b
        mov     al, OP_JZ
        call    emit_b
        mov     eax, [bc_ptr]
        mov     ebx, [blk_sp]
        mov     byte [blk_type + ebx], BLK_WHILE
        mov     [blk_patch + ebx*4], eax
        inc     dword [blk_sp]
        xor     ax, ax
        call    emit_w
        call    skip_to_eol
        jmp     .scan

.do_if:
        add     esi, 3
        call    skip_to_lparen
        call    emit_val_arg            ; lhs
        call    skip_ws
        mov     al, [esi]
        cmp     al, '='
        je      .if_eq
        cmp     al, '!'
        je      .if_ne
        cmp     al, '<'
        je      .if_lt
        mov     bl, OP_CMP_GT
        inc     esi
        jmp     .if_rhs
.if_eq: mov     bl, OP_CMP_EQ
        add     esi, 2
        jmp     .if_rhs
.if_ne: mov     bl, OP_CMP_NE
        add     esi, 2
        jmp     .if_rhs
.if_lt: mov     bl, OP_CMP_LT
        inc     esi
.if_rhs:
        push    ebx
        call    emit_val_arg            ; rhs
        pop     ebx
        mov     al, bl
        call    emit_b
        mov     al, OP_JZ
        call    emit_b
        mov     eax, [bc_ptr]
        mov     ebx, [blk_sp]
        mov     byte [blk_type + ebx], BLK_IF
        mov     [blk_patch + ebx*4], eax
        inc     dword [blk_sp]
        xor     ax, ax
        call    emit_w
        call    skip_to_eol
        jmp     .scan

.do_repeat:
        add     esi, 7
        call    skip_ws
        call    parse_u32
        mov     ebx, eax
        mov     eax, [var_count]
        cmp     eax, MAX_VARS
        jae     .skip_line
        inc     dword [var_count]
        push    eax
        mov     al, OP_PUSH_U32
        call    emit_b
        mov     eax, ebx
        call    emit_d
        pop     eax
        mov     dl, al
        mov     al, OP_STORE_VAR
        call    emit_b
        mov     al, dl
        call    emit_b

        mov     ebx, [blk_sp]
        mov     byte [blk_type + ebx], BLK_REPEAT
        mov     [blk_var + ebx*4], edx
        mov     eax, [bc_ptr]
        sub     eax, SOL_BC_BUF + 12
        mov     [blk_off + ebx*2], ax
        inc     dword [blk_sp]
        call    skip_to_eol
        jmp     .scan

.do_println:
        call    emit_str_arg_call_1
        mov     al, FN_IO_PRINTLN
        call    emit_call_1
        call    skip_to_eol
        jmp     .scan
.do_print:
        call    emit_str_arg_call_1
        mov     al, FN_IO_PRINT
        call    emit_call_1
        call    skip_to_eol
        jmp     .scan
.do_print_num:
        call    skip_to_lparen
        call    emit_expr
        mov     al, FN_IO_PRINT_NUM
        call    emit_call_1
        call    skip_to_eol
        jmp     .scan
.do_cls:
        mov     al, OP_CALL_RT
        call    emit_b
        mov     al, FN_IO_CLS
        call    emit_b
        xor     al, al
        call    emit_b
        call    skip_to_eol
        jmp     .scan
.do_wait_key:
        mov     al, OP_CALL_RT
        call    emit_b
        mov     al, FN_IO_WAIT_KEY
        call    emit_b
        xor     al, al
        call    emit_b
        call    skip_to_eol
        jmp     .scan
.do_sleep:
        call    skip_to_lparen
        call    emit_val_arg
        mov     al, FN_IO_SLEEP
        call    emit_call_1
        call    skip_to_eol
        jmp     .scan
.do_replace_line:
        call    skip_to_lparen
        call    emit_str_arg
        call    skip_to_comma
        call    emit_val_arg
        call    skip_to_comma
        call    emit_str_arg
        mov     al, OP_CALL_RT
        call    emit_b
        mov     al, FN_FILE_REPLACE_LINE
        call    emit_b
        mov     al, 3
        call    emit_b
        call    skip_to_eol
        jmp     .scan
.do_gui_window:
        call    skip_to_lparen
        call    emit_val_arg
        call    skip_to_comma
        call    emit_val_arg
        call    skip_to_comma
        call    emit_val_arg
        call    skip_to_comma
        call    emit_val_arg
        mov     al, OP_CALL_RT
        call    emit_b
        mov     al, FN_GUI_WINDOW
        call    emit_b
        mov     al, 4
        call    emit_b
        call    skip_to_eol
        jmp     .scan
.do_gui_rect:
        call    skip_to_lparen
        call    emit_val_arg
        call    skip_to_comma
        call    emit_val_arg
        call    skip_to_comma
        call    emit_val_arg
        call    skip_to_comma
        call    emit_val_arg
        call    skip_to_comma
        call    emit_val_arg
        mov     al, OP_CALL_RT
        call    emit_b
        mov     al, FN_GUI_RECT
        call    emit_b
        mov     al, 5
        call    emit_b
        call    skip_to_eol
        jmp     .scan
.do_gui_pixel:
        call    skip_to_lparen
        call    emit_val_arg
        call    skip_to_comma
        call    emit_val_arg
        call    skip_to_comma
        call    emit_val_arg
        mov     al, OP_CALL_RT
        call    emit_b
        mov     al, FN_GUI_PIXEL
        call    emit_b
        mov     al, 3
        call    emit_b
        call    skip_to_eol
        jmp     .scan
.do_gui_video:
        call    skip_to_lparen
        call    emit_val_arg
        mov     al, FN_GUI_VIDEO
        call    emit_call_1
        call    skip_to_eol
        jmp     .scan
.do_file_write:
        call    skip_to_lparen
        call    emit_str_arg
        call    skip_to_comma
        call    emit_str_arg
        mov     al, OP_CALL_RT
        call    emit_b
        mov     al, FN_FILE_WRITE
        call    emit_b
        mov     al, 2
        call    emit_b
        call    skip_to_eol
        jmp     .scan
.do_gui_text_num:
        call    skip_to_lparen
        call    emit_val_arg
        call    skip_to_comma
        call    emit_val_arg
        call    skip_to_comma
        call    emit_val_arg
        call    skip_to_comma
        call    emit_val_arg
        mov     al, OP_CALL_RT
        call    emit_b
        mov     al, FN_GUI_TEXT_NUM
        call    emit_b
        mov     al, 4
        call    emit_b
        call    skip_to_eol
        jmp     .scan
.do_gui_text:
        call    skip_to_lparen
        call    emit_val_arg
        call    skip_to_comma
        call    emit_val_arg
        call    skip_to_comma
        call    emit_str_arg
        call    skip_to_comma
        call    emit_val_arg
        mov     al, OP_CALL_RT
        call    emit_b
        mov     al, FN_GUI_TEXT
        call    emit_b
        mov     al, 4
        call    emit_b
        call    skip_to_eol
        jmp     .scan
.do_gui_wclose:
        mov     al, OP_CALL_RT
        call    emit_b
        mov     al, FN_GUI_WAIT_CLOSE
        call    emit_b
        xor     al, al
        call    emit_b
        call    skip_to_eol
        jmp     .scan
.do_sys_shell:
        call    emit_str_arg_call_1
        mov     al, FN_SYS_SHELL
        call    emit_call_1
        call    skip_to_eol
        jmp     .scan
.do_sys_exit:
        mov     al, OP_CALL_RT
        call    emit_b
        mov     al, FN_SYS_EXIT
        call    emit_b
        xor     al, al
        call    emit_b
        call    skip_to_eol
        jmp     .scan

.emit_halt:
        mov     al, OP_HALT
        call    emit_b
        mov     eax, [bc_ptr]
        sub     eax, SOL_BC_BUF
        mov     [bc_len], eax
        sub     eax, 12
        mov     [SOL_BC_BUF + 4], eax
        mov     eax, [str_len]
        mov     [SOL_BC_BUF + 8], eax
        popad
        ret

; close_block: handles '}' for repeat, if, fn, main
close_block:
        cmp     dword [blk_sp], 0
        je      .done
        dec     dword [blk_sp]
        mov     ebx, [blk_sp]
        movzx   eax, byte [blk_type + ebx]
        cmp     eax, BLK_REPEAT
        je      .cl_repeat
        cmp     eax, BLK_IF
        je      .cl_if
        cmp     eax, BLK_WHILE
        je      .cl_while
        cmp     eax, BLK_FN
        je      .cl_fn
        ret
.cl_repeat:
        mov     edx, [blk_var + ebx*4]
        mov     cx,  [blk_off + ebx*2]
        mov     al, OP_LOAD_VAR
        call    emit_b
        mov     al, dl
        call    emit_b
        mov     al, OP_PUSH_U32
        call    emit_b
        mov     eax, 1
        call    emit_d
        mov     al, OP_SUB
        call    emit_b
        mov     al, OP_STORE_VAR
        call    emit_b
        mov     al, dl
        call    emit_b
        mov     al, OP_LOAD_VAR
        call    emit_b
        mov     al, dl
        call    emit_b
        mov     al, OP_JZ
        call    emit_b
        mov     eax, [bc_ptr]
        sub     eax, SOL_BC_BUF + 12
        add     eax, 5
        call    emit_w
        mov     al, OP_JMP
        call    emit_b
        mov     ax, cx
        call    emit_w
        ret
.cl_while:
        mov     cx, [blk_off + ebx*2]
        mov     al, OP_JMP
        call    emit_b
        mov     ax, cx
        call    emit_w
        mov     edx, [blk_patch + ebx*4]
        mov     eax, [bc_ptr]
        sub     eax, SOL_BC_BUF + 12
        mov     [edx], ax
        ret
.cl_if:
        mov     edi, [blk_patch + ebx*4]
        mov     eax, [bc_ptr]
        sub     eax, SOL_BC_BUF + 12
        mov     [edi], ax
        ret
.cl_fn:
        mov     al, OP_RET
        call    emit_b
        mov     edi, [blk_patch + ebx*4]
        mov     eax, [bc_ptr]
        sub     eax, SOL_BC_BUF + 12
        mov     [edi], ax
.done:  ret

; try_assign_stmt: handles `name = expr`
try_assign_stmt:
        push    esi
        mov     edi, tmp_ident
        call    copy_ident
        cmp     byte [tmp_ident], 0
        je      .no
        call    skip_ws
        cmp     byte [esi], '='
        jne     .no
        inc     esi
        call    var_get_or_add
        push    eax
        call    emit_expr
        pop     eax
        mov     bl, al
        mov     al, OP_STORE_VAR
        call    emit_b
        mov     al, bl
        call    emit_b
        add     esp, 4
        ret
.no:    pop     esi
        ret

; emit_expr: parses `val` or `val (+|-|*|/) val`
emit_expr:
        call    skip_ws
        mov     edi, tok_gui_poll_k
        call    str_starts_with
        je      .e_poll_key
        mov     edi, tok_io_key
        call    str_starts_with
        je      .e_io_key
        call    emit_val_arg
        call    skip_ws
        mov     al, [esi]
        cmp     al, '+'
        je      .e_add
        cmp     al, '-'
        je      .e_sub
        cmp     al, '*'
        je      .e_mul
        cmp     al, '/'
        je      .e_div
        cmp     al, '%'
        je      .e_mod
        cmp     al, '&'
        je      .e_and
        cmp     al, '|'
        je      .e_or
        cmp     al, '^'
        je      .e_xor
        ret
.e_poll_key:
        mov     al, OP_CALL_RT
        call    emit_b
        mov     al, FN_GUI_POLL_KEY
        call    emit_b
        xor     al, al
        call    emit_b
        ret
.e_io_key:
        mov     al, OP_CALL_RT
        call    emit_b
        mov     al, FN_IO_KEY
        call    emit_b
        xor     al, al
        call    emit_b
        ret
.e_add: mov     bl, OP_ADD
        jmp     .e_rhs
.e_sub: mov     bl, OP_SUB
        jmp     .e_rhs
.e_mul: mov     bl, OP_MUL
        jmp     .e_rhs
.e_div: mov     bl, OP_DIV
        jmp     .e_rhs
.e_mod: mov     bl, OP_MOD
        jmp     .e_rhs
.e_and: mov     bl, OP_AND
        jmp     .e_rhs
.e_or:  mov     bl, OP_OR
        jmp     .e_rhs
.e_xor: mov     bl, OP_XOR
.e_rhs: inc     esi
        push    ebx
        call    emit_val_arg
        pop     ebx
        mov     al, bl
        call    emit_b
        ret

fn_register:
        pushad
        mov     ebx, [fn_count]
        cmp     ebx, MAX_FUNCS
        jae     .done
        mov     [fn_offs + ebx*2], ax
        mov     edi, ebx
        shl     edi, 4
        add     edi, SOL_FN_NAMES
        mov     esi, tmp_ident
        mov     ecx, 15
.cp:    lodsb
        stosb
        test    al, al
        jz      .ok
        dec     ecx
        jnz     .cp
        mov     byte [edi], 0
.ok:    inc     dword [fn_count]
.done:  popad
        ret

fn_find:
        push    ebx ecx esi edi
        xor     ebx, ebx
.lp:    cmp     ebx, [fn_count]
        jae     .nf
        mov     esi, tmp_ident
        mov     edi, ebx
        shl     edi, 4
        add     edi, SOL_FN_NAMES
        call    str_eq
        je      .found
        inc     ebx
        jmp     .lp
.found: movzx   eax, word [fn_offs + ebx*2]
        pop     edi esi ecx ebx
        ret
.nf:    mov     eax, -1
        pop     edi esi ecx ebx
        ret

emit_b:
        mov     edi, [bc_ptr]
        stosb
        mov     [bc_ptr], edi
        ret
emit_w:
        mov     edi, [bc_ptr]
        stosw
        mov     [bc_ptr], edi
        ret
emit_d:
        mov     edi, [bc_ptr]
        stosd
        mov     [bc_ptr], edi
        ret
emit_call_1:
        push    eax
        mov     al, OP_CALL_RT
        call    emit_b
        pop     eax
        call    emit_b
        mov     al, 1
        call    emit_b
        ret
emit_str_arg_call_1:
        call    skip_to_lparen
        call    emit_str_arg
        ret
emit_str_arg:
        call    skip_ws_quote
        mov     ebx, [str_len]
        mov     edi, SOL_STR_POOL
        add     edi, ebx
.lp:    lodsb
        test    al, al
        jz      .end
        cmp     al, '"'
        je      .end
        stosb
        inc     dword [str_len]
        jmp     .lp
.end:   mov     byte [edi], 0
        inc     dword [str_len]
        mov     al, OP_PUSH_STR
        call    emit_b
        mov     ax, bx
        call    emit_w
        ret

emit_val_arg:
        call    skip_ws
        mov     al, [esi]
        cmp     al, '0'
        jb      .is_var
        cmp     al, '9'
        ja      .is_var
        call    parse_u32
        push    eax
        mov     al, OP_PUSH_U32
        call    emit_b
        pop     eax
        call    emit_d
        ret
.is_var:
        mov     edi, tmp_ident
        call    copy_ident
        call    var_get_or_add
        push    eax
        mov     al, OP_LOAD_VAR
        call    emit_b
        pop     eax
        call    emit_b
        ret

var_get_or_add:
        push    ebx ecx esi edi
        xor     ebx, ebx
.scan:  cmp     ebx, [var_count]
        jae     .add
        mov     esi, tmp_ident
        mov     edi, ebx
        shl     edi, 4
        add     edi, SOL_VAR_NAMES
        call    str_eq
        je      .found
        inc     ebx
        jmp     .scan
.add:   mov     ebx, [var_count]
        cmp     ebx, MAX_VARS
        jae     .found
        mov     edi, ebx
        shl     edi, 4
        add     edi, SOL_VAR_NAMES
        mov     esi, tmp_ident
        mov     ecx, 15
.cp:    lodsb
        stosb
        test    al, al
        jz      .cp_ok
        dec     ecx
        jnz     .cp
        mov     byte [edi], 0
.cp_ok: inc     dword [var_count]
.found: mov     eax, ebx
        pop     edi esi ecx ebx
        ret

var_count       dd 0
fn_count        dd 0
fn_offs         rw MAX_FUNCS
blk_sp          dd 0
blk_type        rb MAX_BLOCKS
                align 4
blk_var         rd MAX_BLOCKS
blk_off         rw MAX_BLOCKS
blk_patch       rd MAX_BLOCKS
tmp_patch       dd 0
tmp_ident       rb 32
imp_fname       rb 128

kw_main         db 'main', 0
tok_import      db 'import ', 0
tok_fn          db 'fn ', 0
tok_class       db 'class ', 0
tok_var         db 'var ', 0
tok_if          db 'if ', 0
tok_repeat      db 'repeat ', 0
tok_call        db 'call ', 0
tok_println     db 'io.println', 0
tok_print_num   db 'io.print_num', 0
tok_print       db 'io.print', 0
tok_cls         db 'io.cls', 0
tok_sleep       db 'io.sleep', 0
tok_wait_key    db 'io.wait_key', 0
tok_rep_line    db 'file.replace_line', 0
tok_gui_win     db 'gui.window', 0
tok_gui_rect    db 'gui.rect', 0
tok_gui_pix     db 'gui.pixel', 0
tok_gui_vid     db 'gui.video', 0
tok_gui_text    db 'gui.text', 0
tok_gui_wclose  db 'gui.wait_close', 0
tok_gui_poll_k  db 'gui.poll_key', 0
tok_gui_text_num db 'gui.text_num', 0
tok_io_key      db 'io.key', 0
tok_file_write  db 'file.write', 0
tok_while       db 'while ', 0
tok_sys_shell   db 'sys.shell', 0
tok_sys_exit    db 'sys.exit', 0
msg_imp_warn    db '[solc] warning: cannot load library ', 0
