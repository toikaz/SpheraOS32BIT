; =============================================================================
; sollib_rt.inc — Solis v1.0 Release Standard Library Native Runtime (FASM)
; =============================================================================

API_EXIT       equ 0
API_PUTC       equ 1
API_PRINT      equ 2
API_GETC       equ 3
API_GETS       equ 4
API_CLS        equ 5
API_GETC_NB    equ 6
API_SLEEP      equ 7
API_VIDEO      equ 8
API_MOUSE      equ 9
API_MOUSEPOS   equ 10
API_KEY        equ 11
API_TIME       equ 12
API_DATE       equ 13
API_DIR        equ 14
API_READFILE   equ 15
API_WRITEFILE  equ 16
API_CHDIR      equ 17
API_ARGC       equ 18
API_ARGV       equ 19
API_CMDLINE    equ 20
API_SHELL      equ 21

; Native sollib built-in IDs for OP_CALL_RT
FN_IO_PRINT          equ 1
FN_IO_PRINTLN        equ 2
FN_IO_PRINT_NUM      equ 3
FN_IO_CLS            equ 4
FN_IO_KEY            equ 5
FN_IO_SLEEP          equ 6
FN_IO_WAIT_KEY       equ 7
FN_FILE_REPLACE_LINE equ 12
FN_GUI_VIDEO         equ 20
FN_GUI_PIXEL         equ 21
FN_GUI_RECT          equ 22
FN_GUI_WINDOW        equ 23
FN_GUI_MOUSE_X       equ 24
FN_GUI_MOUSE_Y       equ 25
FN_GUI_MOUSE_BTN     equ 26
FN_GUI_TEXT          equ 27
FN_GUI_WAIT_CLOSE    equ 28
FN_GUI_POLL_KEY      equ 29
FN_GUI_TEXT_NUM      equ 34
FN_FILE_WRITE        equ 13
FN_SYS_SHELL         equ 30
FN_SYS_TIME          equ 31
FN_SYS_DATE          equ 32
FN_SYS_EXIT          equ 33
FN_MEM_READ8         equ 40
FN_MEM_WRITE8        equ 41
FN_MEM_READ32        equ 42
FN_MEM_WRITE32       equ 43

; SLB1 Bytecode Opcodes (v1.0)
OP_HALT         equ 00h
OP_PUSH_U32     equ 01h                 ; imm32
OP_PUSH_STR     equ 02h                 ; u16 offset into SOL_STR_POOL
OP_CALL_RT      equ 03h                 ; u8 fn_id, u8 argc
OP_LOAD_VAR     equ 04h                 ; u8 var_idx
OP_STORE_VAR    equ 05h                 ; u8 var_idx
OP_ADD          equ 10h
OP_SUB          equ 11h
OP_MUL          equ 12h
OP_DIV          equ 13h
OP_MOD          equ 14h
OP_AND          equ 15h
OP_OR           equ 16h
OP_XOR          equ 17h
OP_CMP_EQ       equ 18h
OP_CMP_NE       equ 19h
OP_CMP_LT       equ 1Ah
OP_CMP_GT       equ 1Bh
OP_JMP          equ 20h                 ; u16 bc_offset
OP_JZ           equ 21h                 ; u16 bc_offset
OP_CALL_FN      equ 22h                 ; u16 bc_offset (user fn)
OP_RET          equ 23h                 ; return from user fn

rt_puts:
        pushad
        mov     ebx, [spg_ctx]
        test    ebx, ebx
        jz      .fb_puts
        call    dword [ebx + SPG_PUTS]
        popad
        ret
.fb_puts:
        mov     ebx, esi
        mov     eax, API_PRINT
        int     60h
        popad
        ret

rt_nl:
        pushad
        mov     ebx, [spg_ctx]
        test    ebx, ebx
        jz      .fb_nl
        mov     al, 10
        call    dword [ebx + SPG_PUTC]
        popad
        ret
.fb_nl:
        mov     ebx, 10
        mov     eax, API_PUTC
        int     60h
        popad
        ret

rt_println:
        call    rt_puts
        call    rt_nl
        ret

rt_putc:
        pushad
        mov     ebx, [spg_ctx]
        test    ebx, ebx
        jz      .fb_pc
        call    dword [ebx + SPG_PUTC]
        popad
        ret
.fb_pc:
        movzx   ebx, al
        mov     eax, API_PUTC
        int     60h
        popad
        ret

rt_print_u32:
        pushad
        mov     ebx, 10
        xor     ecx, ecx
        test    eax, eax
        jnz     .div
        mov     al, '0'
        call    rt_putc
        popad
        ret
.div:
        xor     edx, edx
        div     ebx
        push    edx
        inc     ecx
        test    eax, eax
        jnz     .div
.out:
        pop     eax
        add     al, '0'
        call    rt_putc
        loop    .out
        popad
        ret

; rt_file_replace_line(EBX=fname, ECX=1-based line, EDX=new_text) -> EAX=0/-1
rt_file_replace_line:
        pushad
        mov     [rl_fname], ebx
        mov     [rl_target], ecx
        mov     [rl_newtxt], edx

        mov     eax, API_READFILE
        mov     ebx, [rl_fname]
        mov     ecx, SOL_FILE_BUF
        mov     edx, 32767
        int     60h
        cmp     eax, -1
        je      .fail
        mov     byte [SOL_FILE_BUF + eax], 0

        mov     esi, SOL_FILE_BUF
        mov     edi, SOL_OUT_BUF
        mov     ecx, 1
        xor     ebp, ebp

.line_loop:
        cmp     byte [esi], 0
        je      .check_append
        cmp     ecx, [rl_target]
        jne     .copy_orig

        push    esi
        mov     esi, [rl_newtxt]
.cp_new:
        lodsb
        test    al, al
        jz      .cp_new_done
        stosb
        jmp     .cp_new
.cp_new_done:
        mov     al, 10
        stosb
        pop     esi
        mov     ebp, 1
.skip_orig:
        lodsb
        test    al, al
        jz      .write_out
        cmp     al, 10
        je      .next_line
        jmp     .skip_orig

.copy_orig:
        lodsb
        test    al, al
        jz      .write_out
        stosb
        cmp     al, 10
        jne     .copy_orig
.next_line:
        inc     ecx
        jmp     .line_loop

.check_append:
        test    ebp, ebp
        jnz     .write_out
        mov     esi, [rl_newtxt]
.cp_app:
        lodsb
        test    al, al
        jz      .cp_app_done
        stosb
        jmp     .cp_app
.cp_app_done:
        mov     al, 10
        stosb

.write_out:
        mov     edx, edi
        sub     edx, SOL_OUT_BUF
        mov     eax, API_WRITEFILE
        mov     ebx, [rl_fname]
        mov     ecx, SOL_OUT_BUF
        int     60h
        cmp     eax, -1
        je      .fail
        popad
        xor     eax, eax
        ret
.fail:
        popad
        mov     eax, -1
        ret

rt_gui_present:
        pushad
        mov     eax, [sol_win_slot]
        cmp     eax, -1
        je      .pr_done
        mov     ebx, [spg_ctx]
        test    ebx, ebx
        jz      .pr_done
        call    dword [ebx + SPG_WIN_PRESENT]
.pr_done:
        popad
        ret

rt_gui_close:
        pushad
        mov     eax, [sol_win_slot]
        cmp     eax, -1
        je      .cl_done
        mov     ebx, [spg_ctx]
        test    ebx, ebx
        jz      .cl_done
        call    dword [ebx + SPG_WIN_CLOSE]
        mov     dword [sol_win_slot], -1
.cl_done:
        popad
        ret

rt_gui_init_fb:
        pushad
        ; Inside SPWM: open a real draggable 320x200 window via spg_ctx
        mov     ebx, [spg_ctx]
        test    ebx, ebx
        jz      .raw_fb
        cmp     dword [sol_win_slot], -1
        jne     .got_win
        mov     esi, sol_win_title
        call    dword [ebx + SPG_WIN_OPEN]
        cmp     eax, -1
        je      .raw_fb
        mov     [sol_win_slot], eax
        mov     [sol_fb], ebx
        mov     dword [sol_scr_w], 320
        mov     dword [sol_scr_h], 200
.got_win:
        popad
        ret
.raw_fb:
        mov     eax, API_VIDEO
        mov     ebx, 2                  ; fallback outside SPWM: 1024x768 LFB
        int     60h
        test    eax, eax
        jnz     .got_lfb
        mov     eax, 0A0000h
.got_lfb:
        mov     [sol_fb], eax
        mov     dword [sol_scr_w], 1024
        mov     dword [sol_scr_h], 768
        popad
        ret

rt_gui_rect:
        pushad
        mov     [gr_x], eax
        mov     [gr_y], ebx
        mov     [gr_w], ecx
        mov     [gr_h], edx
        mov     eax, esi
        mov     [gr_c], al
        mov     ebx, [gr_y]
        mov     ecx, [gr_h]
.row:
        test    ecx, ecx
        jz      .done
        cmp     ebx, [sol_scr_h]
        jae     .done
        mov     esi, [gr_x]
        cmp     esi, [sol_scr_w]
        jae     .next_row
        push    ecx
        mov     eax, ebx
        imul    eax, [sol_scr_w]
        add     eax, esi
        add     eax, [sol_fb]
        mov     edi, eax
        mov     ecx, [gr_w]
        mov     edx, [sol_scr_w]
        sub     edx, esi
        cmp     ecx, edx
        jbe     .w_ok
        mov     ecx, edx
.w_ok:
        mov     al, [gr_c]
        rep     stosb
        pop     ecx
.next_row:
        inc     ebx
        dec     ecx
        jmp     .row
.done:
        call    rt_gui_present
        popad
        ret

rt_gui_window:
        pushad
        push    eax ebx ecx edx
        call    rt_gui_init_fb
        pop     edx ecx ebx eax

        ; Inside SPWM, frame/titlebar are already drawn by SPWM — fill clean dark surface
        cmp     dword [sol_win_slot], -1
        je      .draw_raw_win
        mov     eax, 0
        mov     ebx, 0
        mov     ecx, 320
        mov     edx, 200
        mov     esi, 16
        call    rt_gui_rect
        call    rt_gui_present
        popad
        ret

.draw_raw_win:
        mov     esi, 8
        call    rt_gui_rect             ; border
        push    eax ebx ecx edx
        add     eax, 2
        add     ebx, 18
        sub     ecx, 4
        sub     edx, 20
        mov     esi, 7
        call    rt_gui_rect             ; body
        pop     edx ecx ebx eax
        push    eax ebx ecx edx
        add     eax, 2
        add     ebx, 2
        sub     ecx, 4
        mov     edx, 14
        mov     esi, 1
        call    rt_gui_rect             ; titlebar
        pop     edx ecx ebx eax
        add     eax, ecx
        sub     eax, 14
        add     ebx, 4
        mov     ecx, 10
        mov     edx, 10
        mov     esi, 4
        call    rt_gui_rect             ; close square
        popad
        ret

rl_fname        dd 0
rl_target       dd 0
rl_newtxt       dd 0
gr_x            dd 0
gr_y            dd 0
gr_w            dd 0
gr_h            dd 0
gr_c            db 0
                align 4
sol_fb          dd 0A0000h
sol_scr_w       dd 1024
sol_scr_h       dd 768
sol_win_slot    dd -1
sol_win_title   db 'Solis App', 0

; rt_gui_text(EAX=x, EBX=y, ESI=str, DL=color)
rt_gui_text:
        pushad
        mov     [gt_x], eax
        mov     [gt_y], ebx
        mov     [gt_c], dl
.next_ch:
        lodsb
        test    al, al
        jz      .done
        cmp     al, 'a'
        jb      .not_lo
        cmp     al, 'z'
        ja      .not_lo
        sub     al, 32                  ; fold lowercase -> uppercase
.not_lo:
        cmp     al, 32
        jb      .adv
        cmp     al, 95
        ja      .adv
        sub     al, 32
        movzx   eax, al
        imul    eax, 5
        lea     edi, [sol_font5x7 + eax]
        push    esi
        xor     ecx, ecx                ; col 0..4
.col_lp:
        cmp     ecx, 5
        jae     .col_done
        mov     dh, [edi + ecx]         ; column bitmap
        push    ecx
        mov     ebx, [gt_x]
        add     ebx, ecx
        xor     ecx, ecx                ; row 0..6
.row_lp:
        cmp     ecx, 7
        jae     .row_done
        test    dh, 1
        jz      .skip_px
        push    ebx ecx edx
        mov     eax, [gt_y]
        add     eax, ecx
        cmp     eax, [sol_scr_h]
        jae     .px_o
        cmp     ebx, [sol_scr_w]
        jae     .px_o
        imul    eax, [sol_scr_w]
        add     eax, ebx
        add     eax, [sol_fb]
        mov     dl, [gt_c]
        mov     [eax], dl
.px_o:
        pop     edx ecx ebx
.skip_px:
        shr     dh, 1
        inc     ecx
        jmp     .row_lp
.row_done:
        pop     ecx
        inc     ecx
        jmp     .col_lp
.col_done:
        pop     esi
.adv:
        add     dword [gt_x], 6
        jmp     .next_ch
.done:
        call    rt_gui_present
        popad
        ret

; rt_gui_wait_close: polls SPG_WIN_POLL until Esc or window closed
rt_gui_wait_close:
        pushad
        mov     ebx, [spg_ctx]
        test    ebx, ebx
        jz      .wc_key_fb
        cmp     dword [sol_win_slot], -1
        je      .wc_key_fb
.wc_lp:
        mov     eax, [sol_win_slot]
        mov     ebx, [spg_ctx]
        call    dword [ebx + SPG_WIN_POLL]
        cmp     ebx, -1
        je      .wc_closed
        cmp     eax, 27                 ; Esc closes window
        je      .wc_esc
        jmp     .wc_lp
.wc_esc:
        call    rt_gui_close
        popad
        ret
.wc_closed:
        mov     dword [sol_win_slot], -1
        popad
        ret
.wc_key_fb:
        mov     eax, API_GETC
        int     60h
        popad
        ret

gt_x            dd 0
gt_y            dd 0
gt_c            db 0
                align 4
sol_font5x7:
        db 000h, 000h, 000h, 000h, 000h  ; 32
        db 000h, 000h, 05Fh, 000h, 000h  ; 33
        db 000h, 007h, 000h, 007h, 000h  ; 34
        db 014h, 07Fh, 014h, 07Fh, 014h  ; 35
        db 024h, 02Ah, 07Fh, 02Ah, 012h  ; 36
        db 023h, 013h, 008h, 064h, 062h  ; 37
        db 036h, 049h, 055h, 022h, 050h  ; 38
        db 000h, 005h, 003h, 000h, 000h  ; 39
        db 000h, 01Ch, 022h, 041h, 000h  ; 40
        db 000h, 041h, 022h, 01Ch, 000h  ; 41
        db 014h, 008h, 03Eh, 008h, 014h  ; 42
        db 008h, 008h, 03Eh, 008h, 008h  ; 43
        db 000h, 050h, 030h, 000h, 000h  ; 44
        db 008h, 008h, 008h, 008h, 008h  ; 45
        db 000h, 060h, 060h, 000h, 000h  ; 46
        db 020h, 010h, 008h, 004h, 002h  ; 47
        db 03Eh, 051h, 049h, 045h, 03Eh  ; 48
        db 000h, 042h, 07Fh, 040h, 000h  ; 49
        db 042h, 061h, 051h, 049h, 046h  ; 50
        db 021h, 041h, 045h, 04Bh, 031h  ; 51
        db 018h, 014h, 012h, 07Fh, 010h  ; 52
        db 027h, 045h, 045h, 045h, 039h  ; 53
        db 03Ch, 04Ah, 049h, 049h, 030h  ; 54
        db 001h, 071h, 009h, 005h, 003h  ; 55
        db 036h, 049h, 049h, 049h, 036h  ; 56
        db 006h, 049h, 049h, 029h, 01Eh  ; 57
        db 000h, 036h, 036h, 000h, 000h  ; 58
        db 000h, 056h, 036h, 000h, 000h  ; 59
        db 008h, 014h, 022h, 041h, 000h  ; 60
        db 014h, 014h, 014h, 014h, 014h  ; 61
        db 000h, 041h, 022h, 014h, 008h  ; 62
        db 002h, 001h, 051h, 009h, 006h  ; 63
        db 032h, 049h, 079h, 041h, 03Eh  ; 64
        db 07Eh, 011h, 011h, 011h, 07Eh  ; 65
        db 07Fh, 049h, 049h, 049h, 036h  ; 66
        db 03Eh, 041h, 041h, 041h, 022h  ; 67
        db 07Fh, 041h, 041h, 022h, 01Ch  ; 68
        db 07Fh, 049h, 049h, 049h, 041h  ; 69
        db 07Fh, 009h, 009h, 009h, 001h  ; 70
        db 03Eh, 041h, 049h, 049h, 07Ah  ; 71
        db 07Fh, 008h, 008h, 008h, 07Fh  ; 72
        db 000h, 041h, 07Fh, 041h, 000h  ; 73
        db 020h, 040h, 041h, 03Fh, 001h  ; 74
        db 07Fh, 008h, 014h, 022h, 041h  ; 75
        db 07Fh, 040h, 040h, 040h, 040h  ; 76
        db 07Fh, 002h, 00Ch, 002h, 07Fh  ; 77
        db 07Fh, 004h, 008h, 010h, 07Fh  ; 78
        db 03Eh, 041h, 041h, 041h, 03Eh  ; 79
        db 07Fh, 009h, 009h, 009h, 006h  ; 80
        db 03Eh, 041h, 051h, 021h, 05Eh  ; 81
        db 07Fh, 009h, 019h, 029h, 046h  ; 82
        db 046h, 049h, 049h, 049h, 031h  ; 83
        db 001h, 001h, 07Fh, 001h, 001h  ; 84
        db 03Fh, 040h, 040h, 040h, 03Fh  ; 85
        db 01Fh, 020h, 040h, 020h, 01Fh  ; 86
        db 03Fh, 040h, 038h, 040h, 03Fh  ; 87
        db 063h, 014h, 008h, 014h, 063h  ; 88
        db 007h, 008h, 070h, 008h, 007h  ; 89
        db 061h, 051h, 049h, 045h, 043h  ; 90
        db 000h, 07Fh, 041h, 041h, 000h  ; 91
        db 002h, 004h, 008h, 010h, 020h  ; 92
        db 000h, 041h, 041h, 07Fh, 000h  ; 93
        db 004h, 002h, 001h, 002h, 004h  ; 94
        db 040h, 040h, 040h, 040h, 040h  ; 95

; rt_gui_poll_key -> EAX = key (0 none, -1 window closed, >0 ASCII)
rt_gui_poll_key:
        push    ebx ecx edx esi edi
        mov     ebx, [spg_ctx]
        test    ebx, ebx
        jz      .pk_raw
        mov     eax, [sol_win_slot]
        cmp     eax, -1
        je      .pk_raw
        call    dword [ebx + SPG_WIN_POLL]
        cmp     ebx, -1
        je      .pk_closed
        pop     edi esi edx ecx ebx
        ret
.pk_closed:
        mov     dword [sol_win_slot], -1
        mov     eax, 27                 ; signal exit (same as Esc)
        pop     edi esi edx ecx ebx
        ret
.pk_raw:
        mov     eax, API_GETC_NB
        int     60h
        pop     edi esi edx ecx ebx
        ret

; rt_gui_text_num(EAX=x, EBX=y, ECX=signed/unsigned val, DL=color)
rt_gui_text_num:
        pushad
        mov     [tn_x], eax
        mov     [tn_y], ebx
        mov     [tn_c], dl
        mov     edi, tn_buf + 15
        mov     byte [edi], 0
        mov     eax, ecx
        test    eax, eax
        jns     .tn_pos
        neg     eax
        mov     byte [tn_neg], 1
        jmp     .tn_conv
.tn_pos:
        mov     byte [tn_neg], 0
.tn_conv:
        mov     ebx, 10
        test    eax, eax
        jnz     .tn_lp
        dec     edi
        mov     byte [edi], '0'
        jmp     .tn_sign
.tn_lp:
        test    eax, eax
        jz      .tn_sign
        xor     edx, edx
        div     ebx
        add     dl, '0'
        dec     edi
        mov     [edi], dl
        jmp     .tn_lp
.tn_sign:
        cmp     byte [tn_neg], 0
        je      .tn_draw
        dec     edi
        mov     byte [edi], '-'
.tn_draw:
        mov     eax, [tn_x]
        mov     ebx, [tn_y]
        mov     esi, edi
        mov     dl, [tn_c]
        call    rt_gui_text
        popad
        ret

; rt_file_write(EBX=fname, ESI=text)
rt_file_write:
        pushad
        mov     edi, esi
        xor     edx, edx
.fw_len:
        lodsb
        test    al, al
        jz      .fw_go
        inc     edx
        jmp     .fw_len
.fw_go:
        mov     ecx, edi
        mov     eax, API_WRITEFILE
        int     60h
        popad
        ret

tn_x            dd 0
tn_y            dd 0
tn_c            db 0
tn_neg          db 0
tn_buf          rb 16
                align 4
