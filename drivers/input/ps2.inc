; =============================================================================
;  drivers/ps2.inc - PS/2 Keyboard & Mouse driver for SpheraOS/32
; =============================================================================

kbd_try:
    push ebx
    push edx

    mov eax, [kbd_head]
    cmp eax, [kbd_tail]
    je .poll_hw
    mov ebx, eax
    mov eax, [kbd_queue + ebx*4]
    inc ebx
    and ebx, 31
    mov [kbd_head], ebx
    clc
    pop edx
    pop ebx
    ret

.poll_hw:
    in al, 0x64
    test al, 1
    jz .empty
    test al, 0x20
    jz .is_kbd
    in al, 0x60
    cmp byte [mouse_present], 0
    je .poll_hw
    call mouse_push_byte
    jmp .poll_hw

.is_kbd:
    in al, 0x60
    cmp byte [kbd_skip], 0
    je .no_skip
    dec byte [kbd_skip]
    jmp .poll_hw
.no_skip:
    cmp al, 0xE1
    jne .not_e1
    mov byte [kbd_skip], 2
    jmp .poll_hw
.not_e1:
    cmp al, 0xE0
    jne .not_e0
    mov byte [kbd_extended], 1
    jmp .poll_hw
.not_e0:
    test al, 0x80
    jz .make
    ; Break code
    and al, 0x7F
    cmp al, 0x2A
    je .rel_shift
    cmp al, 0x36
    je .rel_shift
    cmp al, 0x1D
    je .rel_ctrl
    cmp al, 0x38
    je .rel_alt
    mov byte [kbd_extended], 0
    jmp .poll_hw
.rel_shift:
    mov byte [kbd_shift], 0
    mov byte [kbd_extended], 0
    jmp .poll_hw
.rel_ctrl:
    mov byte [kbd_ctrl], 0
    mov byte [kbd_extended], 0
    jmp .poll_hw
.rel_alt:
    mov byte [kbd_alt], 0
    mov byte [kbd_extended], 0
    jmp .poll_hw

.make:
    cmp al, 0x2A
    je .set_shift
    cmp al, 0x36
    je .set_shift
    cmp al, 0x1D
    je .set_ctrl
    cmp al, 0x38
    je .set_alt
    cmp al, 0x3A
    je .tog_caps
    jmp .translate
.set_shift:
    mov byte [kbd_shift], 1
    mov byte [kbd_extended], 0
    jmp .poll_hw
.set_ctrl:
    mov byte [kbd_ctrl], 1
    mov byte [kbd_extended], 0
    jmp .poll_hw
.set_alt:
    mov byte [kbd_alt], 1
    mov byte [kbd_extended], 0
    jmp .poll_hw
.tog_caps:
    xor byte [kbd_caps], 1
    mov byte [kbd_extended], 0
    jmp .poll_hw

.translate:
    movzx ebx, al
    cmp byte [kbd_extended], 0
    je .not_ext
    mov byte [kbd_extended], 0
    cmp bl, 0x1C                     ; numpad Enter -> 10
    je .ret_enter
    cmp bl, 0x35                     ; numpad '/' -> '/'
    jne .ret_ext
    mov eax, '/'
    clc
    pop edx
    pop ebx
    ret
.ret_enter:
    mov eax, 10
    clc
    pop edx
    pop ebx
    ret
.ret_ext:
    mov eax, ebx
    or eax, 0x100
    clc
    pop edx
    pop ebx
    ret

.not_ext:
    cmp bl, 0x3B
    jb .ascii
    cmp bl, 0x44
    jbe .ret_ext
.ascii:
    movzx eax, byte [kbd_map + ebx]
    cmp byte [kbd_shift], 0
    je .chk_caps
    movzx eax, byte [kbd_map_shift + ebx]
.chk_caps:
    cmp byte [kbd_caps], 0
    je .chk_ctrl
    cmp al, 'a'
    jb .chk_caps_up
    cmp al, 'z'
    ja .chk_ctrl
    sub al, 32
    jmp .chk_ctrl
.chk_caps_up:
    cmp al, 'A'
    jb .chk_ctrl
    cmp al, 'Z'
    ja .chk_ctrl
    add al, 32
.chk_ctrl:
    cmp byte [kbd_ctrl], 0
    je .chk_zero
    cmp al, 'a'
    jb .chk_ctrl_up
    cmp al, 'z'
    ja .chk_zero
    sub al, 'a' - 1
    jmp .chk_zero
.chk_ctrl_up:
    cmp al, 'A'
    jb .chk_zero
    cmp al, 'Z'
    ja .chk_zero
    sub al, 'A' - 1
.chk_zero:
    test eax, eax
    jz .poll_hw
    clc
    pop edx
    pop ebx
    ret

.empty:
    stc
    pop edx
    pop ebx
    ret

kbd_get:
.wait:
    call kbd_try
    jnc .ok
    pause
    jmp .wait
.ok:
    ret

; --- PS/2 Mouse ---
ps2_drain:
    push ecx
    mov ecx, 64
.l:
    in al, 0x64
    test al, 1
    jz .done
    in al, 0x60
    loop .l
.done:
    pop ecx
    ret

ps2_wait_write:
    push ecx
    mov ecx, 100000
.l:
    in al, 0x64
    test al, 2
    jz .ok
    loop .l
.ok:
    pop ecx
    ret

ps2_wait_read:
    push ecx
    mov ecx, 100000
.l:
    in al, 0x64
    test al, 1
    jnz .ok
    loop .l
    xor eax, eax
    stc
    pop ecx
    ret
.ok:
    clc
    pop ecx
    ret

ps2_mouse_cmd:                       ; AL = command/data byte, returns AL & CF
    push eax
    call ps2_wait_write
    mov al, 0xD4
    out 0x64, al
    call ps2_wait_write
    pop eax
    out 0x60, al
    call ps2_wait_read
    jc .fail
    in al, 0x60
    clc
    ret
.fail:
    xor al, al
    stc
    ret

mouse_init:
    pushad
    mov byte [mouse_present], 0
    mov dword [mouse_type], 0
    mov byte [mouse_pkt_n], 0

    call ps2_drain

    ; Enable keyboard port (clear bit 4 disable-kbd) and keep translation (bit 6)
    call ps2_wait_write
    mov al, 0x20
    out 0x64, al
    call ps2_wait_read
    jc .no_mouse
    in al, 0x60
    and al, 0xCC                     ; clear bit 4 (kbd enable), bit 5 (aux enable), bit 0/1 (polled mode)
    or al, 0x40                      ; bit 6 = 1 (XT scancode translation)
    push eax
    call ps2_wait_write
    mov al, 0x60
    out 0x64, al
    call ps2_wait_write
    pop eax
    out 0x60, al

    ; Explicitly enable PS/2 keyboard port (0xAE) & keyboard scanning (0xF4)
    call ps2_wait_write
    mov al, 0xAE
    out 0x64, al
    call ps2_wait_write
    mov al, 0xF4
    out 0x60, al
    call ps2_wait_read
    jc .kbd_f4_done
    in al, 0x60
.kbd_f4_done:

    ; Enable AUX port & probe mouse ACK (0xFA)
    call ps2_wait_write
    mov al, 0xA8
    out 0x64, al

    mov al, 0xF6                     ; set defaults
    call ps2_mouse_cmd
    jc .no_mouse
    cmp al, 0xFA
    jne .no_mouse

    mov al, 0xF4                     ; enable data reporting
    call ps2_mouse_cmd
    jc .no_mouse
    cmp al, 0xFA
    jne .no_mouse

    mov byte [mouse_present], 1
    mov dword [mouse_type], 1
    call ps2_drain
    mov byte [kbd_skip], 0
    mov byte [kbd_extended], 0
    popad
    ret

.no_mouse:
    call ps2_wait_write
    mov al, 0xA7                     ; disable AUX if no PS/2 mouse
    out 0x64, al
    call ps2_wait_write
    mov al, 0xAE                     ; keep keyboard port enabled
    out 0x64, al
    call ps2_drain
    mov byte [kbd_skip], 0
    mov byte [kbd_extended], 0
    popad
    ret

mouse_poll:
    push eax
    cmp byte [mouse_present], 0
    je .done
.drain:
    in al, 0x64
    test al, 1
    jz .done
    test al, 0x20
    jz .done
    in al, 0x60
    call mouse_push_byte
    jmp .drain
.done:
    pop eax
    ret

mouse_push_byte:                     ; AL = mouse byte
    push eax
    push ebx
    movzx ebx, byte [mouse_pkt_n]
    test ebx, ebx
    jnz .store
    test al, 0x08
    jz .exit
.store:
    mov [mouse_pkt + ebx], al
    inc ebx
    cmp ebx, 3
    jb .save_n

    mov byte [mouse_pkt_n], 0
    inc dword [mouse_pkt_count]

    mov al, [mouse_pkt]
    and al, 0x07
    mov [mouse_buttons], al

    movsx eax, byte [mouse_pkt + 1]
    add eax, [mouse_x]
    cmp eax, 0
    jge .x_lo
    xor eax, eax
.x_lo:
    cmp eax, 1023
    jle .x_hi
    mov eax, 1023
.x_hi:
    mov [mouse_x], eax

    movsx eax, byte [mouse_pkt + 2]
    neg eax
    add eax, [mouse_y]
    cmp eax, 0
    jge .y_lo
    xor eax, eax
.y_lo:
    cmp eax, 767
    jle .y_hi
    mov eax, 767
.y_hi:
    mov [mouse_y], eax
    jmp .exit

.save_n:
    mov [mouse_pkt_n], bl
.exit:
    pop ebx
    pop eax
    ret
