; SPDX-License-Identifier: Proprietary
; shell/editor.inc - PULSAR / EDIT full-screen text editor

; -----------------------------------------------------------------------------
;  PULSAR / EDIT full screen text editor
; -----------------------------------------------------------------------------
edit_total_lines:                   ; -> EAX
    push esi
    push ecx
    mov esi, EDIT_BUF
    mov ecx, [edit_len]
    mov eax, 1
.loop:
    test ecx, ecx
    jz .done
    cmp byte [esi], 10
    jne .next
    inc eax
.next:
    inc esi
    dec ecx
    jmp .loop
.done:
    pop ecx
    pop esi
    ret

edit_find_line:                     ; EAX=line -> EAX=ptr (0 if past), EDX=len
    push ebx
    push ecx
    push esi
    mov esi, EDIT_BUF
    mov ecx, EDIT_BUF
    add ecx, [edit_len]
    mov ebx, eax
.next_line:
    test ebx, ebx
    jz .at_line
    cmp esi, ecx
    jae .past
    cmp byte [esi], 10
    je .consume
    inc esi
    jmp .next_line
.consume:
    inc esi
    dec ebx
    jmp .next_line
.at_line:
    mov ebx, esi
.len:
    cmp esi, ecx
    jae .len_done
    cmp byte [esi], 10
    je .len_done
    inc esi
    jmp .len
.len_done:
    mov eax, ebx
    sub esi, ebx
    mov edx, esi
    pop esi
    pop ecx
    pop ebx
    ret
.past:
    xor eax, eax
    xor edx, edx
    pop esi
    pop ecx
    pop ebx
    ret

edit_cursor_rc:
    push eax
    push ebx
    push ecx
    push esi
    mov esi, EDIT_BUF
    mov ecx, [edit_pos]
    xor eax, eax
    xor edx, edx
.loop:
    test ecx, ecx
    jz .done
    mov bl, [esi]
    inc esi
    dec ecx
    cmp bl, 10
    jne .col
    inc eax
    xor edx, edx
    jmp .loop
.col:
    inc edx
    jmp .loop
.done:
    mov [edit_crow], eax
    mov [edit_ccol], edx
    pop esi
    pop ecx
    pop ebx
    pop eax
    ret

edit_scroll:
    mov eax, [edit_crow]
    cmp eax, [edit_top]
    jae .below
    mov [edit_top], eax
    ret
.below:
    mov ecx, [edit_top]
    add ecx, 24
    cmp eax, ecx
    jb .done
    mov ecx, eax
    sub ecx, 23
    mov [edit_top], ecx
.done:
    ret

edit_goto_line:                     ; EBX=target line
    push ebx
    push ecx
    push edx
    push esi
    cmp ebx, 0
    jl .out
    call edit_total_lines
    cmp ebx, eax
    jae .out
    mov eax, ebx
    call edit_find_line
    test eax, eax
    jz .out
    mov ecx, [edit_ccol]
    cmp ecx, edx
    jbe .len_ok
    mov ecx, edx
.len_ok:
    sub eax, EDIT_BUF
    add eax, ecx
    mov [edit_pos], eax
.out:
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

edit_move_up:
    pushad
    call edit_cursor_rc
    mov ebx, [edit_crow]
    test ebx, ebx
    jz .out
    dec ebx
    call edit_goto_line
.out:
    popad
    ret

edit_move_down:
    pushad
    call edit_cursor_rc
    mov ebx, [edit_crow]
    inc ebx
    call edit_total_lines
    cmp ebx, eax
    jae .out
    call edit_goto_line
.out:
    popad
    ret

edit_insert:                        ; AL=character
    pushad
    mov [edit_char], al
    cmp dword [edit_len], EDIT_MAX - 1
    jae .out
    mov esi, EDIT_BUF
    add esi, [edit_len]
    mov edi, esi
    inc edi
    mov ecx, [edit_len]
    sub ecx, [edit_pos]
    test ecx, ecx
    jz .put
    dec esi
    dec edi
    std
    rep movsb
    cld
.put:
    mov edi, EDIT_BUF
    add edi, [edit_pos]
    mov al, [edit_char]
    mov [edi], al
    inc dword [edit_len]
    inc dword [edit_pos]
    mov byte [edit_dirty], 1
.out:
    popad
    ret

edit_delete:
    pushad
    mov eax, [edit_pos]
    cmp eax, [edit_len]
    jae .out
    mov esi, EDIT_BUF
    add esi, eax
    inc esi
    mov edi, EDIT_BUF
    add edi, eax
    mov ecx, [edit_len]
    sub ecx, eax
    dec ecx
    test ecx, ecx
    jz .dec
    cld
    rep movsb
.dec:
    dec dword [edit_len]
    mov ebx, EDIT_BUF
    add ebx, [edit_len]
    mov byte [ebx], 0
    mov byte [edit_dirty], 1
.out:
    popad
    ret

edit_getkey:
    push ebx
    push ecx
    push edx
.loop:
    call serial_try
    jnc .serial
    call kbd_get
    jnc .got
    pause
    jmp .loop
.serial:
    movzx eax, al
.got:
    pop edx
    pop ecx
    pop ebx
    ret

edit_put_u32:                       ; EAX=value, EDI=VGA ptr
    push eax
    push ebx
    push ecx
    push edx
    push edi
    mov ebx, 10
    xor ecx, ecx
    test eax, eax
    jnz .digits
    mov al, '0'
    mov [edi], al
    mov byte [edi+1], 0x70
    add edi, 2
    jmp .out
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
    mov [edi], al
    mov byte [edi+1], 0x70
    add edi, 2
    loop .print
.out:
    pop edi
    pop edx
    pop ecx
    pop ebx
    pop eax
    ret

edit_cursor_update:
    mov eax, [edit_crow]
    sub eax, [edit_top]
    cmp eax, 23
    jbe .row_ok
    mov eax, 23
.row_ok:
    imul eax, 80
    mov ecx, [edit_ccol]
    cmp ecx, 79
    jbe .col_ok
    mov ecx, 79
.col_ok:
    add eax, ecx
    mov ebx, eax
    mov dx, 0x3D4
    mov al, 0x0F
    out dx, al
    mov dx, 0x3D5
    mov al, bl
    out dx, al
    mov dx, 0x3D4
    mov al, 0x0E
    out dx, al
    mov dx, 0x3D5
    mov eax, ebx
    shr eax, 8
    out dx, al
    ret

edit_redraw:
    pushad
    call edit_cursor_rc
    call edit_scroll
    mov edi, 0xB8000
    mov ecx, 2000
    mov ax, 0x0720
    rep stosw
    xor ebp, ebp
.row_loop:
    cmp ebp, 24
    jae .status
    mov eax, [edit_top]
    add eax, ebp
    call edit_find_line
    test eax, eax
    jz .blank_row
    mov esi, eax
    mov edi, ebp
    imul edi, 160
    add edi, 0xB8000
    xor ebx, ebx
.col_loop:
    cmp ebx, 80
    jae .row_done
    mov al, ' '
    cmp ebx, edx
    jae .put
    mov al, [esi + ebx]
    cmp al, 9
    jne .not_tab
    mov al, ' '
.not_tab:
    cmp al, 32
    jae .put
    mov al, ' '
.put:
    mov [edi], al
    mov byte [edi+1], 0x07
    add edi, 2
    inc ebx
    jmp .col_loop
.blank_row:
    mov edi, ebp
    imul edi, 160
    add edi, 0xB8000
    mov ecx, 80
    mov ax, 0x0720
.fill:
    mov [edi], ax
    add edi, 2
    loop .fill
.row_done:
    inc ebp
    jmp .row_loop
.status:
    mov edi, 0xB8000 + 24*160
    mov ecx, 80
    mov ax, 0x7020
    rep stosw
    mov edi, 0xB8000 + 24*160
    mov esi, edit_name
    mov ecx, 22
.name_loop:
    lodsb
    test al, al
    jz .name_done
    mov [edi], al
    mov byte [edi+1], 0x70
    add edi, 2
    dec ecx
    jnz .name_loop
.name_done:
    mov edi, 0xB8000 + 24*160 + 24*2
    mov eax, [edit_crow]
    inc eax
    call edit_put_u32
    mov al, ':'
    mov [edi], al
    mov byte [edi+1], 0x70
    add edi, 2
    mov eax, [edit_ccol]
    inc eax
    call edit_put_u32
    mov edi, 0xB8000 + 24*160 + 34*2
    cmp byte [edit_dirty], 0
    je .no_dirty
    mov al, '['
    mov [edi], al
    mov byte [edi+1], 0x70
    add edi, 2
    mov al, '+'
    mov [edi], al
    mov byte [edi+1], 0x70
    add edi, 2
    mov al, ']'
    mov [edi], al
    mov byte [edi+1], 0x70
.no_dirty:
    mov edi, 0xB8000 + 24*160 + 42*2
    mov al, [edit_msg]
    cmp al, 1
    jne .msg2
    mov esi, msg_edit_saved
    jmp .msg_put
.msg2:
    cmp al, 2
    jne .msg3
    mov esi, msg_edit_saveerr
    jmp .msg_put
.msg3:
    cmp al, 3
    jne .msg4
    mov esi, msg_edit_nofs
    jmp .msg_put
.msg4:
    cmp al, 4
    jne .keys
    mov esi, msg_edit_unsaved
.msg_put:
    mov ecx, 20
.msg_loop:
    lodsb
    test al, al
    jz .keys
    mov [edi], al
    mov byte [edi+1], 0x70
    add edi, 2
    dec ecx
    jnz .msg_loop
.keys:
    mov edi, 0xB8000 + 24*160 + 64*2
    mov esi, msg_edit_keys
    mov ecx, 16
.key_loop:
    lodsb
    test al, al
    jz .key_done
    mov [edi], al
    mov byte [edi+1], 0x70
    add edi, 2
    dec ecx
    jnz .key_loop
.key_done:
    call edit_cursor_update
    popad
    ret

edit_save:
    pushad
    cmp byte [fat_mounted], 1
    jne .nofs
    mov eax, [edit_parent]
    mov esi, edit_name83
    xor edx, edx
    call fw_open
    jc .fail
    mov esi, EDIT_BUF
    mov ecx, [edit_len]
    call fw_write
    jc .close_fail
    call fw_close
    mov byte [edit_dirty], 0
    mov byte [edit_msg], 1
    popad
    ret
.close_fail:
    call fw_close
.fail:
    mov byte [edit_msg], 2
    popad
    ret
.nofs:
    mov byte [edit_msg], 3
    popad
    ret

cmd_edit:
    pushad
    call require_fat32
    jc .done
    cmp dword [argc], 2
    jb .usage
    mov esi, [argv+4]
    call split_path
    jc .path_err
    mov eax, [sp_parent]
    mov [edit_parent], eax
    mov esi, NAME83
    mov edi, edit_name83
    mov ecx, 11
    call memcpy
    mov byte [edit_name83 + 11], 0
    mov esi, [argv+4]
    mov edi, edit_name
    mov ecx, 63
    call str_copy_n
    mov dword [edit_len], 0
    mov dword [edit_pos], 0
    mov dword [edit_top], 0
    mov byte [edit_dirty], 0
    mov byte [edit_msg], 0
    mov eax, [edit_parent]
    mov esi, edit_name83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .run
    test byte [ENTRY_OUT + E_ATTR], 0x10
    jnz .is_dir
    mov eax, [ENTRY_OUT + E_SIZE]
    cmp eax, EDIT_MAX - 1
    jbe .size_ok
    mov eax, EDIT_MAX - 1
.size_ok:
    mov [edit_len], eax
    mov eax, [ENTRY_OUT + E_CLUSTER]
    mov edx, [edit_len]
    mov edi, EDIT_BUF
    call read_file_to_buf
    mov edi, EDIT_BUF
    add edi, [edit_len]
    mov byte [edi], 0
.run:
    mov al, [con_1024_active]
    mov [edit_was_1024], al
    cmp byte [vga_mode_1024], 1
    jne .edit_text_ok
    mov dx, 0x01CE
    mov ax, 4
    out dx, ax
    mov dx, 0x01CF
    xor ax, ax
    out dx, ax
.edit_text_ok:
    call vbe_real_set_text
    mov byte [vga_mode_1024], 0
    mov byte [con_1024_active], 0
    mov byte [vga_graphics_on], 0
    call vga_clear
.edit_loop:
    call edit_redraw
    mov byte [edit_msg], 0
    call edit_getkey
    cmp eax, 27
    je .quit
    cmp eax, 0x11
    je .quit
    cmp eax, 0x13
    je .save
    cmp eax, 0x13C
    je .save
    cmp eax, 13
    je .enter
    cmp eax, 10
    je .enter
    cmp eax, 8
    je .backspace
    cmp eax, 9
    je .tab
    cmp eax, 0x14B
    je .left
    cmp eax, 0x14D
    je .right
    cmp eax, 0x148
    je .up
    cmp eax, 0x150
    je .down
    cmp eax, 0x147
    je .home
    cmp eax, 0x14F
    je .end
    cmp eax, 0x149
    je .pgup
    cmp eax, 0x151
    je .pgdn
    cmp eax, 0x153
    je .delete
    cmp eax, 32
    jb .edit_loop
    cmp eax, 126
    ja .edit_loop
    call edit_insert
    jmp .edit_loop
.enter:
    mov al, 10
    call edit_insert
    jmp .edit_loop
.tab:
    mov al, 9
    call edit_insert
    jmp .edit_loop
.backspace:
    cmp dword [edit_pos], 0
    je .edit_loop
    dec dword [edit_pos]
    call edit_delete
    jmp .edit_loop
.delete:
    call edit_delete
    jmp .edit_loop
.left:
    cmp dword [edit_pos], 0
    je .edit_loop
    dec dword [edit_pos]
    jmp .edit_loop
.right:
    mov eax, [edit_pos]
    cmp eax, [edit_len]
    jae .edit_loop
    inc dword [edit_pos]
    jmp .edit_loop
.up:
    call edit_move_up
    jmp .edit_loop
.down:
    call edit_move_down
    jmp .edit_loop
.home:
    call edit_cursor_rc
    mov eax, [edit_crow]
    call edit_find_line
    sub eax, EDIT_BUF
    mov [edit_pos], eax
    jmp .edit_loop
.end:
    call edit_cursor_rc
    mov eax, [edit_crow]
    call edit_find_line
    add eax, edx
    sub eax, EDIT_BUF
    mov [edit_pos], eax
    jmp .edit_loop
.pgup:
    call edit_cursor_rc
    mov ebx, [edit_crow]
    sub ebx, 23
    jns .pgup_ok
    xor ebx, ebx
.pgup_ok:
    call edit_goto_line
    jmp .edit_loop
.pgdn:
    call edit_cursor_rc
    mov ebx, [edit_crow]
    add ebx, 23
    call edit_total_lines
    dec eax
    cmp ebx, eax
    jbe .pgdn_ok
    mov ebx, eax
.pgdn_ok:
    call edit_goto_line
    jmp .edit_loop
.save:
    call edit_save
    jmp .edit_loop
.quit:
    cmp byte [edit_dirty], 0
    je .exit
    mov byte [edit_msg], 4
    call edit_redraw
    call edit_getkey
    cmp eax, 'y'
    je .save_exit
    cmp eax, 'Y'
    je .save_exit
    cmp eax, 'n'
    je .exit
    cmp eax, 'N'
    je .exit
    jmp .edit_loop
.save_exit:
    call edit_save
    cmp byte [edit_dirty], 0
    jne .edit_loop
.exit:
    cmp byte [edit_was_1024], 1
    jne .exit_clr
    mov byte [vga_graphics_on], 0
    mov byte [con_1024_active], 0
    call vga_enter_1024
    cmp byte [vga_mode_1024], 0
    je .exit_clr
    mov byte [con_1024_active], 1
    mov byte [vga_graphics_on], 0
.exit_clr:
    call vga_clear
    mov esi, tag_kern
    mov edi, msg_edit_exit
    call dlog_msg
    mov esi, msg_edit_done
    call print_string
    popad
    ret
.is_dir:
    mov esi, msg_is_dir
    call print_string
    jmp .done
.usage:
    mov esi, msg_usage_edit
    call print_string
    jmp .done
.path_err:
    mov esi, msg_path_error
    call print_string
.done:
    popad
    ret

