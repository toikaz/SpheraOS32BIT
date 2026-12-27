; =============================================================================
; solc.asm — Solis v1.0 Release Compiler & SLB1 Bytecode VM (FASM, i386, SPG1)
; Build: run fasm.spg solc.asm solc.spg
; =============================================================================

        format  binary
        use32
        org     700000h

        db      'SPG1'
        pushad
        mov     [spg_ctx], esi
        call    solc_main
        popad
        ret

SPG_PUTS        equ 0
SPG_PUTC        equ 4
SPG_GET_ARGS    equ 12
SPG_WIN_OPEN    equ 24
SPG_WIN_PRESENT equ 28
SPG_WIN_CLOSE   equ 32
SPG_WIN_POLL    equ 36

SOL_SRC_BUF     equ 740000h             ; 64 KB raw source
SOL_EXP_BUF     equ 750000h             ; 64 KB expanded source (after imports)
SOL_BC_BUF      equ 760000h             ; 64 KB SLB1 bytecode
SOL_STR_POOL    equ 770000h             ; 64 KB string constant pool
SOL_FILE_BUF    equ 780000h             ; 32 KB file I/O read buf
SOL_OUT_BUF     equ 788000h             ; 32 KB file I/O write buf
SOL_VM_STACK    equ 790000h             ; 16 KB operand stack
SOL_CALL_STACK  equ 794000h             ; 256 B user-fn return IP stack
SOL_VARS        equ 794200h             ; 256 B variable values
SOL_VAR_NAMES   equ 794400h             ; 1 KB variable names
SOL_FN_NAMES    equ 794800h             ; 512 B user-fn names
SOL_CMD_BUF     equ 794C00h             ; 1 KB cmdline copy

include 'SOLRT.INC'
include 'SOLVM.INC'
include 'SOLCMP.INC'

solc_main:
        mov     esi, msg_banner
        call    rt_puts

        ; Get command line args via SPG_GET_ARGS (fallback to int 60h API_CMDLINE)
        mov     ebx, [spg_ctx]
        test    ebx, ebx
        jz      .get_args_api
        call    dword [ebx + SPG_GET_ARGS]
        jmp     .got_args
.get_args_api:
        mov     eax, API_CMDLINE
        int     60h
.got_args:
        test    eax, eax
        jz      .show_usage
        mov     esi, eax
        mov     edi, SOL_CMD_BUF
        mov     ecx, 1020
.cp_cmd:
        lodsb
        stosb
        test    al, al
        jz      .cp_done
        dec     ecx
        jnz     .cp_cmd
        mov     byte [edi], 0
.cp_done:
        ; Tokenize SOL_CMD_BUF in place into arg_ptrs[0..7], count in arg_cnt
        mov     esi, SOL_CMD_BUF
        mov     dword [arg_cnt], 0
.tok_skip:
        lodsb
        cmp     al, ' '
        je      .tok_skip
        cmp     al, 9
        je      .tok_skip
        test    al, al
        jz      .tok_done
        dec     esi
        mov     edx, [arg_cnt]
        cmp     edx, 8
        jae     .tok_done
        mov     [arg_ptrs + edx*4], esi
        inc     dword [arg_cnt]
.tok_scan:
        lodsb
        test    al, al
        jz      .tok_done
        cmp     al, ' '
        je      .tok_end
        cmp     al, 9
        je      .tok_end
        jmp     .tok_scan
.tok_end:
        mov     byte [esi - 1], 0
        jmp     .tok_skip
.tok_done:
        cmp     dword [arg_cnt], 1
        jb      .show_usage

        mov     esi, [arg_ptrs + 0]
        mov     edi, tok_rep_line
        call    str_starts_with
        je      .direct_replace_line
        mov     edi, kw_run
        call    str_eq
        je      .mode_run
        mov     edi, kw_build
        call    str_eq
        je      .mode_build
        jmp     .mode_run_arg1

.show_usage:
        mov     esi, msg_usage
        call    rt_puts
        ret
.direct_replace_line:
        call    exec_cli_replace_line
        ret
.mode_run:
        cmp     dword [arg_cnt], 2
        jb      .show_usage
        mov     eax, [arg_ptrs + 4]
        jmp     .load_and_exec
.mode_run_arg1:
        mov     eax, [arg_ptrs + 0]
.load_and_exec:
        mov     [src_fname], eax
        call    sol_load_source
        test    eax, eax
        js      .err_read
        ; If input already starts with 'SLB1', copy to SOL_BC_BUF and run directly
        cmp     dword [SOL_SRC_BUF], 'SLB1'
        jne     .compile_src
        mov     [bc_len], eax
        mov     esi, SOL_SRC_BUF
        mov     edi, SOL_BC_BUF
        mov     ecx, eax
        rep     movsb
        jmp     .run_bc
.compile_src:
        call    sol_compile_slb1
.run_bc:
        mov     esi, msg_bc_ok
        call    rt_puts
        mov     eax, [bc_len]
        call    rt_print_u32
        mov     esi, msg_bytes
        call    rt_puts
        call    sol_vm_run
        ret

.mode_build:
        cmp     dword [arg_cnt], 3
        jb      .show_usage
        mov     eax, [arg_ptrs + 4]
        mov     [src_fname], eax
        mov     eax, [arg_ptrs + 8]
        mov     [out_fname], eax
        call    sol_load_source
        test    eax, eax
        js      .err_read
        call    sol_compile_slb1
        mov     eax, API_WRITEFILE
        mov     ebx, [out_fname]
        mov     ecx, SOL_BC_BUF
        mov     edx, [bc_len]
        int     60h
        mov     esi, msg_build_ok
        call    rt_puts
        mov     esi, [out_fname]
        call    rt_println
        ret

.err_read:
        mov     esi, msg_err_file
        call    rt_puts
        ret

exec_cli_replace_line:
        pushad
        mov     esi, SOL_CMD_BUF
        call    skip_to_lparen
        call    skip_ws_quote
        mov     edi, cli_arg_file
        call    copy_until_quote_or_comma
        call    skip_to_comma
        call    skip_ws
        call    parse_u32
        mov     [cli_arg_line], eax
        call    skip_to_comma
        call    skip_ws_quote
        mov     edi, cli_arg_text
        call    copy_until_quote_or_rparen

        mov     ebx, cli_arg_file
        mov     ecx, [cli_arg_line]
        mov     edx, cli_arg_text
        call    rt_file_replace_line
        test    eax, eax
        jnz     .fail
        mov     esi, msg_rep_ok
        call    rt_puts
        mov     esi, cli_arg_file
        call    rt_println
        popad
        ret
.fail:
        mov     esi, msg_err_file
        call    rt_puts
        popad
        ret

sol_load_source:
        mov     eax, API_READFILE
        mov     ebx, [src_fname]
        mov     ecx, SOL_SRC_BUF
        mov     edx, 65535
        int     60h
        test    eax, eax
        js      .err
        mov     byte [SOL_SRC_BUF + eax], 0
        mov     [src_len], eax
.err:   ret

str_eq:
        push    esi edi eax
.lp:    mov     al, [esi]
        cmp     al, [edi]
        jne     .ne
        test    al, al
        jz      .eq
        inc     esi
        inc     edi
        jmp     .lp
.eq:    xor     eax, eax
        pop     eax edi esi
        ret
.ne:    mov     eax, 1
        test    eax, eax
        pop     eax edi esi
        ret

str_starts_with:
        push    esi edi eax
.lp:    mov     al, [edi]
        test    al, al
        jz      .yes
        cmp     al, [esi]
        jne     .no
        inc     esi
        inc     edi
        jmp     .lp
.yes:   xor     eax, eax
        pop     eax edi esi
        ret
.no:    mov     eax, 1
        test    eax, eax
        pop     eax edi esi
        ret

skip_ws:
.lp:    mov     al, [esi]
        cmp     al, ' '
        je      .adv
        cmp     al, 9
        je      .adv
        ret
.adv:   inc     esi
        jmp     .lp

skip_ws_nl:
.lp:    mov     al, [esi]
        cmp     al, ' '
        je      .adv
        cmp     al, 9
        je      .adv
        cmp     al, 10
        je      .adv
        cmp     al, 13
        je      .adv
        ret
.adv:   inc     esi
        jmp     .lp

skip_ws_quote:
        call    skip_ws
        cmp     byte [esi], '"'
        jne     .d
        inc     esi
.d:     ret

skip_to_eol:
.lp:    mov     al, [esi]
        test    al, al
        jz      .d
        inc     esi
        cmp     al, 10
        jne     .lp
.d:     ret

skip_to_comma:
.lp:    lodsb
        test    al, al
        jz      .d
        cmp     al, ','
        jne     .lp
.d:     ret

skip_to_lparen:
.lp:    lodsb
        test    al, al
        jz      .d
        cmp     al, '('
        jne     .lp
.d:     ret

skip_to_eq:
.lp:    lodsb
        test    al, al
        jz      .d
        cmp     al, '='
        jne     .lp
.d:     ret

copy_ident:
        push    ecx
        mov     ecx, 15
.lp:    mov     al, [esi]
        cmp     al, 'a'
        jb      .cu
        cmp     al, 'z'
        jbe     .ok
.cu:    cmp     al, 'A'
        jb      .cd
        cmp     al, 'Z'
        jbe     .ok
.cd:    cmp     al, '0'
        jb      .cs
        cmp     al, '9'
        jbe     .ok
.cs:    cmp     al, '_'
        jne     .end
.ok:    test    ecx, ecx
        jz      .end
        stosb
        inc     esi
        dec     ecx
        jmp     .lp
.end:   mov     byte [edi], 0
        pop     ecx
        ret

copy_until_quote_or_comma:
.lp:    mov     al, [esi]
        test    al, al
        jz      .end
        cmp     al, '"'
        je      .end
        cmp     al, ','
        je      .end
        stosb
        inc     esi
        jmp     .lp
.end:   mov     byte [edi], 0
        ret

copy_until_quote_or_rparen:
.lp:    mov     al, [esi]
        test    al, al
        jz      .end
        cmp     al, '"'
        je      .end
        cmp     al, ')'
        je      .end
        stosb
        inc     esi
        jmp     .lp
.end:   mov     byte [edi], 0
        ret

copy_until_quote_or_eol:
.lp:    mov     al, [esi]
        test    al, al
        jz      .end
        cmp     al, '"'
        je      .end
        cmp     al, 10
        je      .end
        cmp     al, 13
        je      .end
        stosb
        inc     esi
        jmp     .lp
.end:   mov     byte [edi], 0
        ret

parse_u32:
        xor     eax, eax
.lp:    movzx   edx, byte [esi]
        cmp     dl, '0'
        jb      .d
        cmp     dl, '9'
        ja      .d
        imul    eax, 10
        sub     dl, '0'
        add     eax, edx
        inc     esi
        jmp     .lp
.d:     ret

msg_banner      db 'Solis v1.0 Release (solc + SLB1 VM + sollib)', 10, 0
msg_usage       db 'Usage:', 10
                db '  solc.spg run <file.sol>', 10
                db '  solc.spg build <file.sol> <out.slb|.spg|.sph|.app>', 10
                db '  solc.spg file.replace_line("SPWM.CFG", 3, "bar=top")', 10, 0
msg_bc_ok       db '[solc] SLB1 size: ', 0
msg_bytes       db ' bytes', 10, 0
msg_build_ok    db '[solc] built: ', 0
msg_err_file    db '[solc] error: file I/O failed', 10, 0
msg_rep_ok      db '[sollib] updated ', 0
kw_run          db 'run', 0
kw_build        db 'build', 0

src_fname       dd 0
out_fname       dd 0
src_len         dd 0
bc_ptr          dd 0
bc_len          dd 0
str_len         dd 0

cli_arg_file    rb 128
cli_arg_line    dd 0
cli_arg_text    rb 256

spg_ctx         dd 0
arg_cnt         dd 0
arg_ptrs        rd 8
