; =============================================================================
; sol_vm.inc — Solis v1.0 Release SLB1 Bytecode Virtual Machine
; =============================================================================

sol_vm_run:
        pushad
        mov     esi, SOL_BC_BUF + 12    ; IP
        mov     ebp, SOL_VM_STACK       ; operand SP (grows up)
        mov     dword [vm_csp], 0       ; call stack depth

.dispatch:
        lodsb
        cmp     al, OP_HALT
        je      .done
        cmp     al, OP_PUSH_U32
        je      .op_push_u32
        cmp     al, OP_PUSH_STR
        je      .op_push_str
        cmp     al, OP_LOAD_VAR
        je      .op_load_var
        cmp     al, OP_STORE_VAR
        je      .op_store_var
        cmp     al, OP_ADD
        je      .op_add
        cmp     al, OP_SUB
        je      .op_sub
        cmp     al, OP_MUL
        je      .op_mul
        cmp     al, OP_DIV
        je      .op_div
        cmp     al, OP_MOD
        je      .op_mod
        cmp     al, OP_AND
        je      .op_and
        cmp     al, OP_OR
        je      .op_or
        cmp     al, OP_XOR
        je      .op_xor
        cmp     al, OP_CMP_EQ
        je      .op_cmp_eq
        cmp     al, OP_CMP_NE
        je      .op_cmp_ne
        cmp     al, OP_CMP_LT
        je      .op_cmp_lt
        cmp     al, OP_CMP_GT
        je      .op_cmp_gt
        cmp     al, OP_JMP
        je      .op_jmp
        cmp     al, OP_JZ
        je      .op_jz
        cmp     al, OP_CALL_FN
        je      .op_call_fn
        cmp     al, OP_RET
        je      .op_ret
        cmp     al, OP_CALL_RT
        je      .op_call_rt
        jmp     .done

.op_push_u32:
        mov     eax, [esi]
        add     esi, 4
        mov     [ebp], eax
        add     ebp, 4
        jmp     .dispatch

.op_push_str:
        movzx   eax, word [esi]
        add     esi, 2
        add     eax, SOL_STR_POOL
        mov     [ebp], eax
        add     ebp, 4
        jmp     .dispatch

.op_load_var:
        movzx   eax, byte [esi]
        inc     esi
        mov     eax, [SOL_VARS + eax*4]
        mov     [ebp], eax
        add     ebp, 4
        jmp     .dispatch

.op_store_var:
        movzx   eax, byte [esi]
        inc     esi
        sub     ebp, 4
        mov     edx, [ebp]
        mov     [SOL_VARS + eax*4], edx
        jmp     .dispatch

.op_add:
        sub     ebp, 4
        mov     eax, [ebp]
        add     [ebp - 4], eax
        jmp     .dispatch

.op_sub:
        sub     ebp, 4
        mov     eax, [ebp]
        sub     [ebp - 4], eax
        jmp     .dispatch

.op_mul:
        sub     ebp, 4
        mov     eax, [ebp - 4]
        imul    eax, [ebp]
        mov     [ebp - 4], eax
        jmp     .dispatch

.op_div:
        sub     ebp, 4
        mov     ecx, [ebp]
        test    ecx, ecx
        jz      .div0
        mov     eax, [ebp - 4]
        cdq
        idiv    ecx
        mov     [ebp - 4], eax
        jmp     .dispatch
.op_mod:
        sub     ebp, 4
        mov     ecx, [ebp]
        test    ecx, ecx
        jz      .div0
        mov     eax, [ebp - 4]
        cdq
        idiv    ecx
        mov     [ebp - 4], edx
        jmp     .dispatch
.op_and:
        sub     ebp, 4
        mov     eax, [ebp]
        and     [ebp - 4], eax
        jmp     .dispatch
.op_or:
        sub     ebp, 4
        mov     eax, [ebp]
        or      [ebp - 4], eax
        jmp     .dispatch
.op_xor:
        sub     ebp, 4
        mov     eax, [ebp]
        xor     [ebp - 4], eax
        jmp     .dispatch
.div0:  mov     dword [ebp - 4], 0
        jmp     .dispatch

.op_cmp_eq:
        sub     ebp, 4
        mov     eax, [ebp - 4]
        cmp     eax, [ebp]
        sete    al
        movzx   eax, al
        mov     [ebp - 4], eax
        jmp     .dispatch

.op_cmp_ne:
        sub     ebp, 4
        mov     eax, [ebp - 4]
        cmp     eax, [ebp]
        setne   al
        movzx   eax, al
        mov     [ebp - 4], eax
        jmp     .dispatch

.op_cmp_lt:
        sub     ebp, 4
        mov     eax, [ebp - 4]
        cmp     eax, [ebp]
        setl    al
        movzx   eax, al
        mov     [ebp - 4], eax
        jmp     .dispatch

.op_cmp_gt:
        sub     ebp, 4
        mov     eax, [ebp - 4]
        cmp     eax, [ebp]
        setg    al
        movzx   eax, al
        mov     [ebp - 4], eax
        jmp     .dispatch

.op_jmp:
        movzx   eax, word [esi]
        lea     esi, [SOL_BC_BUF + 12 + eax]
        jmp     .dispatch

.op_jz:
        movzx   eax, word [esi]
        add     esi, 2
        sub     ebp, 4
        cmp     dword [ebp], 0
        jne     .dispatch
        lea     esi, [SOL_BC_BUF + 12 + eax]
        jmp     .dispatch

.op_call_fn:
        movzx   eax, word [esi]
        add     esi, 2
        mov     ebx, [vm_csp]
        cmp     ebx, 64
        jae     .done
        mov     [SOL_CALL_STACK + ebx*4], esi
        inc     dword [vm_csp]
        lea     esi, [SOL_BC_BUF + 12 + eax]
        jmp     .dispatch

.op_ret:
        cmp     dword [vm_csp], 0
        je      .done
        dec     dword [vm_csp]
        mov     ebx, [vm_csp]
        mov     esi, [SOL_CALL_STACK + ebx*4]
        jmp     .dispatch

.op_call_rt:
        lodsb
        movzx   ebx, al
        lodsb
        push    esi

        cmp     ebx, FN_IO_PRINT
        je      .c_print
        cmp     ebx, FN_IO_PRINTLN
        je      .c_println
        cmp     ebx, FN_IO_PRINT_NUM
        je      .c_print_num
        cmp     ebx, FN_IO_CLS
        je      .c_cls
        cmp     ebx, FN_IO_SLEEP
        je      .c_sleep
        cmp     ebx, FN_IO_WAIT_KEY
        je      .c_wait_key
        cmp     ebx, FN_IO_KEY
        je      .c_key
        cmp     ebx, FN_FILE_REPLACE_LINE
        je      .c_replace_line
        cmp     ebx, FN_GUI_VIDEO
        je      .c_video
        cmp     ebx, FN_GUI_RECT
        je      .c_rect
        cmp     ebx, FN_GUI_WINDOW
        je      .c_window
        cmp     ebx, FN_GUI_PIXEL
        je      .c_pixel
        cmp     ebx, FN_GUI_TEXT
        je      .c_text
        cmp     ebx, FN_GUI_WAIT_CLOSE
        je      .c_wait_close
        cmp     ebx, FN_GUI_POLL_KEY
        je      .c_poll_key
        cmp     ebx, FN_GUI_TEXT_NUM
        je      .c_text_num
        cmp     ebx, FN_FILE_WRITE
        je      .c_file_write
        cmp     ebx, FN_GUI_MOUSE_X
        je      .c_mx
        cmp     ebx, FN_GUI_MOUSE_Y
        je      .c_my
        cmp     ebx, FN_GUI_MOUSE_BTN
        je      .c_mb
        cmp     ebx, FN_SYS_SHELL
        je      .c_shell
        cmp     ebx, FN_SYS_TIME
        je      .c_time
        cmp     ebx, FN_SYS_DATE
        je      .c_date
        cmp     ebx, FN_SYS_EXIT
        je      .c_exit
        cmp     ebx, FN_MEM_READ8
        je      .c_mem_r8
        cmp     ebx, FN_MEM_WRITE8
        je      .c_mem_w8
        cmp     ebx, FN_MEM_READ32
        je      .c_mem_r32
        cmp     ebx, FN_MEM_WRITE32
        je      .c_mem_w32
        pop     esi
        jmp     .dispatch

.c_print:
        sub     ebp, 4
        mov     esi, [ebp]
        call    rt_puts
        pop     esi
        jmp     .dispatch
.c_println:
        sub     ebp, 4
        mov     esi, [ebp]
        call    rt_println
        pop     esi
        jmp     .dispatch
.c_print_num:
        sub     ebp, 4
        mov     eax, [ebp]
        call    rt_print_u32
        call    rt_nl
        pop     esi
        jmp     .dispatch
.c_cls:
        mov     eax, API_CLS
        int     60h
        pop     esi
        jmp     .dispatch
.c_sleep:
        sub     ebp, 4
        mov     ebx, [ebp]
        mov     eax, API_SLEEP
        int     60h
        pop     esi
        jmp     .dispatch
.c_wait_key:
        mov     eax, API_GETC
        int     60h
        mov     [ebp], eax
        add     ebp, 4
        pop     esi
        jmp     .dispatch
.c_key:
        mov     eax, API_KEY
        int     60h
        mov     [ebp], eax
        add     ebp, 4
        pop     esi
        jmp     .dispatch
.c_replace_line:
        sub     ebp, 12
        mov     ebx, [ebp + 0]
        mov     ecx, [ebp + 4]
        mov     edx, [ebp + 8]
        call    rt_file_replace_line
        pop     esi
        jmp     .dispatch
.c_video:
        sub     ebp, 4
        mov     ebx, [ebp]
        cmp     dword [sol_win_slot], -1
        je      .c_vid_raw
        test    ebx, ebx
        jnz     .c_vid_done
        call    rt_gui_close
        jmp     .c_vid_done
.c_vid_raw:
        mov     eax, API_VIDEO
        int     60h
.c_vid_done:
        pop     esi
        jmp     .dispatch
.c_rect:
        sub     ebp, 20
        mov     eax, [ebp + 0]
        mov     ebx, [ebp + 4]
        mov     ecx, [ebp + 8]
        mov     edx, [ebp + 12]
        mov     esi, [ebp + 16]
        call    rt_gui_rect
        pop     esi
        jmp     .dispatch
.c_window:
        sub     ebp, 16
        mov     eax, [ebp + 0]
        mov     ebx, [ebp + 4]
        mov     ecx, [ebp + 8]
        mov     edx, [ebp + 12]
        call    rt_gui_window
        pop     esi
        jmp     .dispatch
.c_pixel:
        sub     ebp, 12
        mov     eax, [ebp + 4]
        cmp     eax, [sol_scr_h]
        jae     .c_pix_skip
        mov     ebx, [ebp + 0]
        cmp     ebx, [sol_scr_w]
        jae     .c_pix_skip
        imul    eax, [sol_scr_w]
        add     eax, ebx
        add     eax, [sol_fb]
        mov     dl, [ebp + 8]
        mov     [eax], dl
.c_pix_skip:
        pop     esi
        jmp     .dispatch
.c_text:
        ; Stack: [x, y, str_ptr, color] (.op_push_str already adds SOL_STR_POOL)
        sub     ebp, 16
        mov     eax, [ebp + 0]
        mov     ebx, [ebp + 4]
        mov     esi, [ebp + 8]
        mov     dl, [ebp + 12]
        call    rt_gui_text
        pop     esi
        jmp     .dispatch
.c_wait_close:
        call    rt_gui_wait_close
        pop     esi
        jmp     .dispatch
.c_poll_key:
        call    rt_gui_poll_key
        mov     [ebp], eax
        add     ebp, 4
        pop     esi
        jmp     .dispatch
.c_text_num:
        sub     ebp, 16
        mov     eax, [ebp + 0]
        mov     ebx, [ebp + 4]
        mov     ecx, [ebp + 8]
        mov     dl, [ebp + 12]
        call    rt_gui_text_num
        pop     esi
        jmp     .dispatch
.c_file_write:
        sub     ebp, 8
        mov     ebx, [ebp + 0]
        mov     esi, [ebp + 4]
        call    rt_file_write
        pop     esi
        jmp     .dispatch
.c_mx:
        mov     eax, API_MOUSEPOS
        int     60h
        and     eax, 0FFFFh
        mov     [ebp], eax
        add     ebp, 4
        pop     esi
        jmp     .dispatch
.c_my:
        mov     eax, API_MOUSEPOS
        int     60h
        shr     eax, 16
        mov     [ebp], eax
        add     ebp, 4
        pop     esi
        jmp     .dispatch
.c_mb:
        mov     eax, API_MOUSE
        int     60h
        and     eax, 7
        mov     [ebp], eax
        add     ebp, 4
        pop     esi
        jmp     .dispatch
.c_shell:
        sub     ebp, 4
        mov     ebx, [ebp]
        mov     ecx, SOL_OUT_BUF
        mov     edx, 4096
        mov     eax, API_SHELL
        int     60h
        pop     esi
        jmp     .dispatch
.c_time:
        mov     eax, API_TIME
        int     60h
        mov     [ebp], eax
        add     ebp, 4
        pop     esi
        jmp     .dispatch
.c_date:
        mov     eax, API_DATE
        int     60h
        mov     [ebp], eax
        add     ebp, 4
        pop     esi
        jmp     .dispatch
.c_mem_r8:
        sub     ebp, 4
        mov     edi, [ebp]
        movzx   eax, byte [edi]
        mov     [ebp], eax
        add     ebp, 4
        pop     esi
        jmp     .dispatch
.c_mem_w8:
        sub     ebp, 8
        mov     edi, [ebp + 0]
        mov     al, [ebp + 4]
        mov     [edi], al
        pop     esi
        jmp     .dispatch
.c_mem_r32:
        sub     ebp, 4
        mov     edi, [ebp]
        mov     eax, [edi]
        mov     [ebp], eax
        add     ebp, 4
        pop     esi
        jmp     .dispatch
.c_mem_w32:
        sub     ebp, 8
        mov     edi, [ebp + 0]
        mov     eax, [ebp + 4]
        mov     [edi], eax
        pop     esi
        jmp     .dispatch
.c_exit:
        pop     esi
.done:
        popad
        ret

vm_csp          dd 0
