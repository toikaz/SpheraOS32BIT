; SPDX-License-Identifier: Proprietary
; kernel/console.inc - COM1 serial + VGA text console

; =============================================================================
;  Console: serial (COM1) + VGA text mode
; =============================================================================

serial_present db 0

serial_init:
    push eax
    push edx
    mov byte [serial_present], 0
    mov dx, 0x3F9
    xor al, al
    out dx, al
    mov dx, 0x3FB
    mov al, 0x80
    out dx, al
    mov dx, 0x3F8
    mov al, 1
    out dx, al
    mov dx, 0x3F9
    xor al, al
    out dx, al
    mov dx, 0x3FB
    mov al, 0x03
    out dx, al
    mov dx, 0x3FA
    mov al, 0xC7
    out dx, al
    ; Loopback test to detect real COM1 (avoids 0xFF floating bus on laptops!)
    mov dx, 0x3FC
    mov al, 0x1E
    out dx, al
    mov dx, 0x3F8
    mov al, 0xAE
    out dx, al
    in al, dx
    cmp al, 0xAE
    jne .no_com1
    mov dx, 0x3FC
    mov al, 0x0F
    out dx, al
    mov byte [serial_present], 1
.no_com1:
    pop edx
    pop eax
    ret

serial_putc_raw:
    push eax
    push ecx
    push edx
    cmp byte [serial_present], 0
    je .sp_done
    mov ah, al
    mov ecx, 10000
.wait:
    mov dx, 0x3FD
    in al, dx
    cmp al, 0xFF
    je .sp_done
    test al, 0x20
    jnz .sp_send
    loop .wait
    jmp .sp_done
.sp_send:
    mov dx, 0x3F8
    mov al, ah
    out dx, al
.sp_done:
    pop edx
    pop ecx
    pop eax
    ret

serial_try:
    push edx
    cmp byte [serial_present], 0
    je .none
    mov dx, 0x3FD
    in al, dx
    cmp al, 0xFF
    je .none
    test al, 0x01
    jz .none
    mov dx, 0x3F8
    in al, dx
    cmp al, 0x0D
    jne .not_cr
    mov byte [serial_skip_lf], 1
    mov al, 10
    pop edx
    clc
    ret
.not_cr:
    cmp al, 0x0A
    jne .not_lf
    cmp byte [serial_skip_lf], 0
    je .lf_ok
    mov byte [serial_skip_lf], 0
    jmp .none
.lf_ok:
    mov al, 10
    pop edx
    clc
    ret
.not_lf:
    cmp al, 0x7F
    jne .ok
    mov al, 8
.ok:
    pop edx
    clc
    ret
.none:
    pop edx
    stc
    ret

con_cur_row dd 0
con_cur_col dd 0

; Рисует глиф AL с атрибутом AH в (vga_row, vga_col) в CON_FB_BUF и LFB
con1024_draw_glyph:
    pushad
    movzx esi, al
    shl esi, 4
    add esi, CON_FONT_ADDR
    mov bl, ah
    and bl, 0x0F                     ; fg
    mov bh, ah
    shr bh, 4
    and bh, 0x0F                     ; bg

    mov eax, [vga_row]
    shl eax, 14                      ; row * 16 * 1024
    mov edx, [vga_col]
    shl edx, 3                       ; col * 8
    add eax, edx

    mov edi, CON_FB_BUF
    add edi, eax
    mov ebp, [vga_lfb_addr]
    add ebp, eax

    mov ecx, 16
.row_lp:
    mov dl, [esi]
    inc esi
    push ecx
    mov ecx, 8
.col_lp:
    shl dl, 1
    jc .fg_px
    mov al, bh
    jmp .put_px
.fg_px:
    mov al, bl
.put_px:
    mov [edi], al
    mov [ebp], al
    inc edi
    inc ebp
    loop .col_lp
    add edi, 1024 - 8
    add ebp, 1024 - 8
    pop ecx
    loop .row_lp
    popad
    ret

; Восстанавливает 2 нижние строки старого курсора из CON_FB_BUF в LFB и рисует новый
con1024_erase_cursor:
    pushad
    mov eax, [con_cur_row]
    cmp eax, CON_ROWS
    jae .done
    mov edx, [con_cur_col]
    cmp edx, CON_COLS
    jae .done
    shl eax, 14
    add eax, 14 * 1024
    shl edx, 3
    add eax, edx
    mov esi, CON_FB_BUF
    add esi, eax
    mov edi, [vga_lfb_addr]
    add edi, eax
    mov ecx, 2
.l:
    mov eax, [esi]
    mov [edi], eax
    mov eax, [esi+4]
    mov [edi+4], eax
    add esi, 1024
    add edi, 1024
    loop .l
.done:
    popad
    ret

con1024_draw_cursor:
    pushad
    mov eax, [vga_row]
    mov [con_cur_row], eax
    mov edx, [vga_col]
    mov [con_cur_col], edx
    shl eax, 14
    add eax, 14 * 1024
    shl edx, 3
    add eax, edx
    mov edi, [vga_lfb_addr]
    add edi, eax
    mov eax, 0x0F0F0F0F
    mov [edi], eax
    mov [edi+4], eax
    mov [edi+1024], eax
    mov [edi+1028], eax
    popad
    ret

vga_clear:
    push eax
    push ecx
    push edi
    cmp byte [con_1024_active], 1
    je .clear_1024
    mov edi, 0xB8000
    mov ecx, 2000
    mov ax, 0x0720
    rep stosw
    jmp .reset_pos
.clear_1024:
    cld
    mov edi, CON_FB_BUF
    xor eax, eax
    mov ecx, (1024 * 768) / 4
    rep stosd
    mov edi, [vga_lfb_addr]
    mov ecx, (1024 * 768) / 4
    rep stosd
.reset_pos:
    mov dword [vga_row], 0
    mov dword [vga_col], 0
    mov dword [con_cur_row], 0
    mov dword [con_cur_col], 0
    call vga_update_cursor
    pop edi
    pop ecx
    pop eax
    ret

vga_update_cursor:
    cmp byte [con_1024_active], 1
    jne .text_cur
    cmp byte [vga_graphics_on], 0
    jne .done_cur
    call con1024_erase_cursor
    call con1024_draw_cursor
.done_cur:
    ret
.text_cur:
    push eax
    push edx
    mov eax, [vga_row]
    imul eax, 80
    add eax, [vga_col]
    mov ah, al
    mov dx, 0x3D4
    mov al, 0x0F
    out dx, al
    inc dx
    mov al, ah
    out dx, al
    mov dx, 0x3D4
    mov al, 0x0E
    out dx, al
    inc dx
    mov eax, [vga_row]
    imul eax, 80
    add eax, [vga_col]
    shr eax, 8
    out dx, al
    pop edx
    pop eax
    ret

vga_scroll:
    push eax
    push ecx
    push esi
    push edi
    cmp byte [con_1024_active], 1
    je .scroll_1024
    mov esi, 0xB8000 + 160
    mov edi, 0xB8000
    mov ecx, 960
    rep movsd
    mov edi, 0xB8000 + 24*160
    mov ecx, 80
    mov ax, 0x0720
    rep stosw
    mov dword [vga_row], 24
    pop edi
    pop esi
    pop ecx
    pop eax
    ret
.scroll_1024:
    cld
    mov esi, CON_FB_BUF + 16 * 1024
    mov edi, CON_FB_BUF
    mov ecx, (47 * 16 * 1024) / 4
    rep movsd
    mov edi, CON_FB_BUF + 47 * 16 * 1024
    xor eax, eax
    mov ecx, (16 * 1024) / 4
    rep stosd
    mov esi, CON_FB_BUF
    mov edi, [vga_lfb_addr]
    mov ecx, (1024 * 768) / 4
    rep movsd
    mov dword [vga_row], CON_ROWS - 1
    pop edi
    pop esi
    pop ecx
    pop eax
    ret

vga_putc:
    push eax
    push ecx
    ; --- ANSI Escape Parser (\x1B[...m) ---
    cmp byte [ansi_state], 0
    jne .ansi_proc
    cmp al, 27
    je .ansi_start
    jmp .ansi_normal
.ansi_start:
    mov byte [ansi_state], 1
    mov byte [ansi_val], 0
    mov byte [ansi_has_val], 0
    jmp .ansi_ret
.ansi_proc:
    cmp byte [ansi_state], 1
    jne .ansi_csi
    cmp al, '['
    je .ansi_enter_csi
    mov byte [ansi_state], 0
    jmp .ansi_normal
.ansi_enter_csi:
    mov byte [ansi_state], 2
    mov byte [ansi_val], 0
    mov byte [ansi_has_val], 0
    jmp .ansi_ret
.ansi_csi:
    cmp al, '0'
    jb .ansi_not_digit
    cmp al, '9'
    ja .ansi_not_digit
    sub al, '0'
    movzx ecx, byte [ansi_val]
    imul ecx, 10
    movzx eax, al
    add ecx, eax
    mov [ansi_val], cl
    mov byte [ansi_has_val], 1
    jmp .ansi_ret
.ansi_not_digit:
    cmp al, ';'
    je .ansi_apply_more
    cmp al, 'm'
    je .ansi_apply_end
    ; Unknown CSI terminator -> reset state and ignore
    mov byte [ansi_state], 0
    jmp .ansi_ret
.ansi_apply_more:
    call ansi_apply_sgr
    mov byte [ansi_val], 0
    mov byte [ansi_has_val], 0
    jmp .ansi_ret
.ansi_apply_end:
    call ansi_apply_sgr
    mov byte [ansi_state], 0
    jmp .ansi_ret
.ansi_ret:
    pop ecx
    pop eax
    ret
.ansi_normal:
    cmp byte [con_1024_active], 1
    jne .not_1024_erase
    call con1024_erase_cursor
.not_1024_erase:
    cmp al, 10
    je .newline
    cmp al, 13
    je .carriage
    cmp al, 8
    je .backspace
    cmp al, 9
    je .tab
    call vga_put_raw
    jmp .done
.newline:
    mov dword [vga_col], 0
    inc dword [vga_row]
    mov ecx, 25
    cmp byte [con_1024_active], 1
    jne .nl_chk
    mov ecx, CON_ROWS
.nl_chk:
    cmp dword [vga_row], ecx
    jb .done
    call vga_scroll
    jmp .done
.carriage:
    mov dword [vga_col], 0
    jmp .done
.backspace:
    cmp dword [vga_col], 0
    je .done
    dec dword [vga_col]
    cmp byte [con_1024_active], 1
    je .bs_1024
    mov eax, [vga_row]
    imul eax, 80
    add eax, [vga_col]
    shl eax, 1
    mov [0xB8000+eax], word 0x0720
    jmp .done
.bs_1024:
    mov al, ' '
    mov ah, 0x07
    call con1024_draw_glyph
    jmp .done
.tab:
    mov ecx, 8
    mov eax, [vga_col]
    and eax, 7
    sub ecx, eax
.tab_loop:
    push ecx
    mov al, ' '
    call vga_put_raw
    pop ecx
    loop .tab_loop
.done:
    call vga_update_cursor
    pop ecx
    pop eax
    ret

vga_put_raw:
    push eax
    push ebx
    push ecx
    push edi
    cmp byte [con_1024_active], 1
    je .raw_1024
    mov ebx, [vga_row]
    imul ebx, 80
    add ebx, [vga_col]
    shl ebx, 1
    mov edi, 0xB8000
    add edi, ebx
    mov ah, [vga_attr]
    mov [edi], al
    mov [edi+1], ah
    jmp .adv
.raw_1024:
    mov ah, [vga_attr]
    call con1024_draw_glyph
.adv:
    inc dword [vga_col]
    mov ecx, 80
    cmp byte [con_1024_active], 1
    jne .col_chk
    mov ecx, CON_COLS
.col_chk:
    cmp dword [vga_col], ecx
    jb .check
    mov dword [vga_col], 0
    inc dword [vga_row]
.check:
    mov ecx, 25
    cmp byte [con_1024_active], 1
    jne .row_chk
    mov ecx, CON_ROWS
.row_chk:
    cmp dword [vga_row], ecx
    jb .done
    call vga_scroll
.done:
    pop edi
    pop ecx
    pop ebx
    pop eax
    ret

print_char:
    cmp dword [shell_cap_ptr], 0
    je .normal
    ; Output is being captured for API_SHELL: append to the caller buffer.
    push eax
    push ebx
    push edx
    mov ebx, [shell_cap_len]
    cmp ebx, [shell_cap_max]
    jae .cap_done
    mov edx, [shell_cap_ptr]
    add edx, ebx
    mov [edx], al
    inc ebx
    mov [shell_cap_len], ebx
.cap_done:
    pop edx
    pop ebx
    pop eax
    ret
.normal:
    push eax
    push edx
    cmp al, 10
    jne .ser
    mov al, 13
    call serial_putc_raw
    mov al, 10
    jmp .ser2
.ser:
    cmp al, 13
    jne .ser2
    mov al, 13
.ser2:
    call serial_putc_raw
    pop edx
    pop eax
    call vga_putc
    ret

print_string:
    push eax
    push esi
.loop:
    lodsb
    test al, al
    jz .done
    call print_char
    jmp .loop
.done:
    pop esi
    pop eax
    ret

print_u32:
    pushad
    mov ebx, 10
    mov ecx, 0
    test eax, eax
    jnz .digits
    mov al, '0'
    call print_char
    popad
    ret
.digits:
    xor edx, edx
    div ebx
    add dl, '0'
    push edx
    inc ecx
    test eax, eax
    jnz .digits
.print:
    pop eax
    call print_char
    loop .print
    popad
    ret

print_hex32:
    pushad
    mov esi, hex_prefix
    call print_string
    mov ebx, eax
    mov ecx, 8
.loop:
    rol ebx, 4
    mov al, bl
    and al, 0x0F
    cmp al, 10
    jb .digit
    add al, 'A' - 10
    jmp .out
.digit:
    add al, '0'
.out:
    call print_char
    loop .loop
    popad
    ret

print_hex8:
    pushad
    mov ebx, eax
    mov ecx, 2
.loop:
    rol bl, 4
    mov al, bl
    and al, 0x0F
    cmp al, 10
    jb .digit
    add al, 'A' - 10
    jmp .out
.digit:
    add al, '0'
.out:
    call print_char
    loop .loop
    popad
    ret

print_nl:
    mov al, 10
    jmp print_char


; Map ANSI SGR code in [ansi_val] to VGA attribute in [vga_attr]
ansi_sgr_map:
    db 0, 4, 2, 6, 1, 5, 3, 7      ; ANSI 0..7 (blk,red,grn,yel,blu,mag,cyn,wht) -> VGA

ansi_apply_sgr:
    push eax
    push ebx
    cmp byte [ansi_has_val], 0
    jne .have_v
    mov byte [ansi_val], 0
.have_v:
    movzx eax, byte [ansi_val]
    cmp al, 0
    je .reset
    cmp al, 1
    je .bold_on
    cmp al, 22
    je .bold_off
    cmp al, 39
    je .fg_default
    cmp al, 49
    je .bg_default
    cmp al, 30
    jb .chk_bg
    cmp al, 37
    ja .chk_bg
    sub al, 30
    mov bl, [ansi_sgr_map + eax]
    cmp byte [ansi_bold], 1
    jne .set_fg
    or bl, 0x08
.set_fg:
    mov al, [vga_attr]
    and al, 0xF0
    or al, bl
    mov [vga_attr], al
    jmp .done
.chk_bg:
    cmp al, 40
    jb .chk_hifg
    cmp al, 47
    ja .chk_hifg
    sub al, 40
    mov bl, [ansi_sgr_map + eax]
    shl bl, 4
    mov al, [vga_attr]
    and al, 0x0F
    or al, bl
    mov [vga_attr], al
    jmp .done
.chk_hifg:
    cmp al, 90
    jb .done
    cmp al, 97
    ja .done
    sub al, 90
    mov bl, [ansi_sgr_map + eax]
    or bl, 0x08
    mov al, [vga_attr]
    and al, 0xF0
    or al, bl
    mov [vga_attr], al
    jmp .done
.bold_on:
    mov byte [ansi_bold], 1
    or byte [vga_attr], 0x08
    jmp .done
.bold_off:
    mov byte [ansi_bold], 0
    and byte [vga_attr], 0xF7
    jmp .done
.fg_default:
    mov al, [vga_attr]
    and al, 0xF0
    or al, 0x07
    mov [vga_attr], al
    jmp .done
.bg_default:
    and byte [vga_attr], 0x0F
    jmp .done
.reset:
    mov byte [ansi_bold], 0
    mov byte [vga_attr], 0x07
.done:
    pop ebx
    pop eax
    ret
