; =============================================================================
;  kernel_ext.inc - users/permissions, kernel log, /SPH autolaunch,
;                   PULSAR/EDIT text editor and diagnostic commands.
;
;  Included by kernel.asm just before the final padding.
; =============================================================================

; -----------------------------------------------------------------------------
;  Kernel log
; -----------------------------------------------------------------------------
dlog_putc:                          ; AL = character
    push eax
    push edi
    mov edi, [klog_len]
    cmp edi, KLOG_SIZE - 2
    jae .full
    mov [KLOG_BUF + edi], al
    inc edi
    mov [klog_len], edi
    mov byte [KLOG_BUF + edi], 0
.full:
    pop edi
    pop eax
    ret

dlog_puts:                          ; ESI = zero terminated string
    push eax
    push esi
.loop:
    lodsb
    test al, al
    jz .done
    call dlog_putc
    jmp .loop
.done:
    pop esi
    pop eax
    ret

dlog_u32:                           ; EAX = value
    pushad
    mov ebx, 10
    xor ecx, ecx
    test eax, eax
    jnz .digits
    mov al, '0'
    call dlog_putc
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
    call dlog_putc
    loop .print
    popad
    ret

dlog_msg:                           ; ESI = tag, EDI = message
    push eax
    mov [dm_tag], esi
    mov [dm_msg], edi
    mov al, '['
    call dlog_putc
    mov esi, [dm_tag]
    call dlog_puts
    mov al, ']'
    call dlog_putc
    mov al, ' '
    call dlog_putc
    mov esi, [dm_msg]
    call dlog_puts
    mov al, 10
    call dlog_putc
    pop eax
    ret

log_drives:
    pushad
    xor ebx, ebx
.loop:
    cmp ebx, DRIVE_COUNT
    jae .done
    cmp byte [drv_type + ebx], DRV_TYPE_NONE
    je .next
    mov al, '['
    call dlog_putc
    mov esi, tag_disk
    call dlog_puts
    mov al, ']'
    call dlog_putc
    mov al, ' '
    call dlog_putc
    mov al, 'A'
    add al, bl
    call dlog_putc
    mov al, ':'
    call dlog_putc
    mov al, ' '
    call dlog_putc
    movzx eax, byte [drv_type + ebx]
    cmp eax, DRV_TYPE_AHCI
    je .ahci
    cmp eax, DRV_TYPE_USB
    je .usb
    mov esi, str_ata_short
    jmp .type
.ahci:
    mov esi, str_ahci_short
    jmp .type
.usb:
    mov esi, str_usb_short
.type:
    call dlog_puts
    mov al, ' '
    call dlog_putc
    mov esi, msg_log_sectors
    call dlog_puts
    mov eax, [drv_sectors + ebx*4]
    call dlog_u32
    mov al, 10
    call dlog_putc
.next:
    inc ebx
    jmp .loop
.done:
    popad
    ret

; -----------------------------------------------------------------------------
;  Small string helpers
; -----------------------------------------------------------------------------
str_copy_n:                         ; ESI=src, EDI=dst, ECX=max chars
    pushad
    xor ebx, ebx
.loop:
    cmp ebx, ecx
    jae .done
    mov al, [esi]
    test al, al
    jz .done
    mov [edi + ebx], al
    inc ebx
    inc esi
    jmp .loop
.done:
    mov byte [edi + ebx], 0
    popad
    ret

toupper_al:
    cmp al, 'a'
    jb .done
    cmp al, 'z'
    ja .done
    sub al, 32
.done:
    ret

toupper_dl:
    cmp dl, 'a'
    jb .done
    cmp dl, 'z'
    ja .done
    sub dl, 32
.done:
    ret

parse_u32:                          ; ESI=string -> EAX, CF=1 on error
    push ebx
    push ecx
    push edx
    push esi
    xor eax, eax
    cmp byte [esi], '0'
    jne .dec
    mov bl, [esi+1]
    cmp bl, 'x'
    je .hex
    cmp bl, 'X'
    je .hex
.dec:
    xor ecx, ecx
.dec_loop:
    mov bl, [esi]
    test bl, bl
    jz .ok
    cmp bl, '0'
    jb .bad
    cmp bl, '9'
    ja .bad
    imul eax, eax, 10
    sub bl, '0'
    movzx ebx, bl
    add eax, ebx
    inc esi
    inc ecx
    cmp ecx, 9
    ja .bad
    jmp .dec_loop
.hex:
    add esi, 2
    xor ecx, ecx
.hex_loop:
    mov bl, [esi]
    test bl, bl
    jz .ok
    cmp bl, '0'
    jb .hex_alpha
    cmp bl, '9'
    jbe .hex_digit
.hex_alpha:
    mov bl, [esi]
    or bl, 32
    cmp bl, 'a'
    jb .bad
    cmp bl, 'f'
    ja .bad
    movzx ebx, bl
    sub ebx, 'a' - 10
    jmp .hex_acc
.hex_digit:
    movzx ebx, bl
    sub ebx, '0'
.hex_acc:
    shl eax, 4
    add eax, ebx
    inc esi
    inc ecx
    cmp ecx, 8
    ja .bad
    jmp .hex_loop
.ok:
    clc
    jmp .out
.bad:
    stc
.out:
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

; -----------------------------------------------------------------------------
;  Glob matching ('*', '?', case insensitive)
; -----------------------------------------------------------------------------
glob_match:                         ; ESI=pattern, EDI=text -> EAX=1/0
    push ebx
    push ecx
    push edx
    push esi
    push edi
    xor ebx, ebx
    xor ecx, ecx
.loop:
    mov al, [edi]
    test al, al
    jz .end_text
    mov al, [esi]
    test al, al
    jz .back
    cmp al, '*'
    je .star
    cmp al, '?'
    je .advance
    mov dl, [edi]
    call toupper_al
    call toupper_dl
    cmp al, dl
    je .advance
.back:
    test ebx, ebx
    jz .no
    inc ecx
    mov esi, ebx
    inc esi
    mov edi, ecx
    jmp .loop
.advance:
    inc esi
    inc edi
    jmp .loop
.star:
    mov ebx, esi
    inc esi
    mov ecx, edi
    jmp .loop
.end_text:
.skip_star:
    cmp byte [esi], '*'
    jne .check_end
    inc esi
    jmp .skip_star
.check_end:
    cmp byte [esi], 0
    jne .no
    mov eax, 1
    jmp .out
.no:
    xor eax, eax
.out:
    pop edi
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

glob_list_match:                    ; ESI=name, EDI=list -> EAX=1/0
    pushad
    mov [gl_name], esi
    mov [gl_list], edi
.next:
    mov edi, [gl_list]
    mov al, [edi]
    test al, al
    jz .no
    cmp al, ','
    je .skip
    cmp al, ';'
    je .skip
    cmp al, ' '
    je .skip
    mov esi, edi
    mov edi, glob_buf
    xor ecx, ecx
.copy:
    lodsb
    test al, al
    jz .copied
    cmp al, ','
    je .sep
    cmp al, ';'
    je .sep
    cmp al, ' '
    je .sep
    cmp ecx, 63
    jae .copy
    stosb
    inc ecx
    jmp .copy
.sep:
    mov byte [edi], 0
    mov [gl_list], esi
    jmp .test
.copied:
    mov byte [edi], 0
    mov [gl_list], esi
.test:
    mov esi, glob_buf
    mov edi, [gl_name]
    call glob_match
    test eax, eax
    jnz .yes
    jmp .next
.skip:
    inc edi
    mov [gl_list], edi
    jmp .next
.yes:
    popad
    mov eax, 1
    ret
.no:
    popad
    xor eax, eax
    ret

; -----------------------------------------------------------------------------
;  Permissions
; -----------------------------------------------------------------------------
perm_path_denied:                   ; ESI=path -> CF=1 denied
    pushad
    cmp dword [cur_is_admin], 0
    jne .allow
    mov edi, esi
.scan:
    mov al, [edi]
    test al, al
    jz .globs
    cmp edi, esi
    je .component
    mov al, [edi-1]
    cmp al, '/'
    je .component
    cmp al, 92
    je .component
    inc edi
    jmp .scan
.component:
    mov al, [edi]
    or al, 32
    cmp al, 's'
    jne .advance
    mov al, [edi+1]
    or al, 32
    cmp al, 'y'
    jne .advance
    mov al, [edi+2]
    or al, 32
    cmp al, 's'
    jne .advance
    mov al, [edi+3]
    test al, al
    jz .deny
    cmp al, '/'
    je .deny
    cmp al, 92
    je .deny
.advance:
    inc edi
    jmp .scan
.globs:
    mov edi, cur_hide_globs
    cmp byte [edi], 0
    je .allow
    call glob_list_match
    test eax, eax
    jnz .deny
.allow:
    popad
    clc
    ret
.deny:
    popad
    stc
    ret

perm_name_denied:                   ; ESI=name -> CF=1 denied
    pushad
    cmp dword [cur_is_admin], 0
    jne .allow
    mov edi, sys_name_str
    call stricmp
    test eax, eax
    jz .globs
    jmp .deny
.globs:
    mov edi, cur_hide_globs
    cmp byte [edi], 0
    je .allow
    call glob_list_match
    test eax, eax
    jnz .deny
.allow:
    popad
    clc
    ret
.deny:
    popad
    stc
    ret

perm_build_name83:                  ; ESI=11-byte entry, EDI=output
    push eax
    push ecx
    push edx
    push esi
    push edi
    mov edx, 8
.trim:
    test edx, edx
    jz .base
    cmp byte [esi + edx - 1], ' '
    jne .base
    dec edx
    jmp .trim
.base:
    xor ecx, ecx
.base_loop:
    cmp ecx, edx
    jae .ext
    mov al, [esi + ecx]
    mov [edi], al
    inc edi
    inc ecx
    jmp .base_loop
.ext:
    cmp byte [esi+8], ' '
    je .done
    mov byte [edi], '.'
    inc edi
    xor ecx, ecx
.ext_loop:
    cmp ecx, 3
    jae .done
    mov al, [esi + 8 + ecx]
    cmp al, ' '
    je .done
    mov [edi], al
    inc edi
    inc ecx
    jmp .ext_loop
.done:
    mov byte [edi], 0
    pop edi
    pop esi
    pop edx
    pop ecx
    pop eax
    ret

perm_entry_hidden:                  ; EAX=dir cluster, ESI=entry -> EAX=1 hidden
    push ebx
    push esi
    push edi
    cmp dword [cur_is_admin], 0
    jne .visible
    cmp eax, [sys_dir_cluster]
    je .hidden
    mov edi, perm_name_buf
    call perm_build_name83
    mov esi, perm_name_buf
    mov edi, sys_name_str
    call stricmp
    test eax, eax
    jz .globs
    jmp .hidden
.globs:
    mov edi, cur_hide_globs
    cmp byte [edi], 0
    je .visible
    mov esi, perm_name_buf
    call glob_list_match
    test eax, eax
    jnz .hidden
.visible:
    xor eax, eax
    jmp .out
.hidden:
    mov eax, 1
.out:
    pop edi
    pop esi
    pop ebx
    ret

; -----------------------------------------------------------------------------
;  Users / authentication
; -----------------------------------------------------------------------------
auth_read_file:                     ; ESI=path, EDI=dest, EDX=max -> EAX=size/-1
    pushad
    mov [arf_dest], edi
    mov [arf_max], edx
    call split_path
    jc .fail
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .fail
    test byte [ENTRY_OUT + E_ATTR], 0x10
    jnz .fail
    mov edx, [ENTRY_OUT + E_SIZE]
    cmp edx, [arf_max]
    jbe .size_ok
    mov edx, [arf_max]
.size_ok:
    mov eax, [ENTRY_OUT + E_CLUSTER]
    mov edi, [arf_dest]
    call read_file_to_buf
    mov [arf_result], eax
    popad
    mov eax, [arf_result]
    ret
.fail:
    popad
    mov eax, -1
    ret

ensure_dir:                         ; ESI=path -> CF=0 ok
    pushad
    call split_path
    jc .fail
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jnz .exists
    call fat_alloc
    jc .fail
    mov [new_dir_cluster], eax
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edx, 0x10
    mov ebx, [new_dir_cluster]
    xor ecx, ecx
    call dir_add_entry
    jc .fail
    mov eax, [new_dir_cluster]
    call cluster_to_lba
    mov [dot_lba], eax
    mov esi, dot_name83
    mov edx, 0x10
    mov ebx, [new_dir_cluster]
    xor ecx, ecx
    call fill_entry
    mov eax, [dot_lba]
    xor edx, edx
    mov esi, new_entry
    call dir_update_entry
    jc .fail
    mov esi, dotdot_name83
    mov edx, 0x10
    mov ebx, [sp_parent]
    cmp ebx, [bs_root_cluster]
    jne .dotdot_ok
    xor ebx, ebx
.dotdot_ok:
    xor ecx, ecx
    call fill_entry
    mov eax, [dot_lba]
    mov edx, 32
    mov esi, new_entry
    call dir_update_entry
    jc .fail
.exists:
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

auth_log:                           ; ESI=prefix, EDX=name
    pushad
    mov [al_prefix], esi
    mov [al_name], edx
    mov edi, auth_msg
    mov esi, [al_prefix]
.prefix:
    lodsb
    test al, al
    jz .name
    stosb
    jmp .prefix
.name:
    mov esi, [al_name]
.name_loop:
    lodsb
    test al, al
    jz .done
    stosb
    jmp .name_loop
.done:
    mov byte [edi], 0
    mov esi, tag_auth
    mov edi, auth_msg
    call dlog_msg
    popad
    ret

auth_parse_line:
    push eax
    push ebx
    push ecx
    push edi
    mov edi, auth_line
    xor ebx, ebx
    mov ecx, 5
.init:
    mov dword [auth_fields + ebx*4], empty_str
    inc ebx
    loop .init
    xor ebx, ebx
    mov [auth_fields], edi
.scan:
    mov al, [edi]
    test al, al
    jz .out
    cmp al, ':'
    je .sep
    inc edi
    jmp .scan
.sep:
    mov byte [edi], 0
    inc edi
    inc ebx
    cmp ebx, 5
    jae .out
    mov [auth_fields + ebx*4], edi
    jmp .scan
.out:
    pop edi
    pop ecx
    pop ebx
    pop eax
    ret

auth_check:                         ; ESI=user, EDX=pass -> EAX=1 ok
    pushad
    mov [au_user], esi
    mov [au_pass], edx
    cmp dword [users_present], 0
    je .fallback
    mov esi, AUTH_BUF
    mov ecx, [users_size]
    mov ebp, esi
    test ecx, ecx
    jz .fail
.next_line:
    mov esi, ebp
    test ecx, ecx
    jz .fail
    mov edi, auth_line
    xor ebx, ebx
.copy_line:
    test ecx, ecx
    jz .line_done
    mov al, [esi]
    inc esi
    dec ecx
    cmp al, 13
    je .line_done
    cmp al, 10
    je .line_done
    cmp ebx, 255
    jae .copy_line
    mov [edi + ebx], al
    inc ebx
    jmp .copy_line
.line_done:
    mov byte [edi + ebx], 0
.consume_lf:
    test ecx, ecx
    jz .parsed
    cmp byte [esi], 10
    jne .parsed
    inc esi
    dec ecx
    jmp .consume_lf
.parsed:
    mov ebp, esi
    test ebx, ebx
    jz .next_line
    call auth_parse_line
    mov esi, [auth_fields]
    mov edi, [au_user]
    call stricmp
    test eax, eax
    jz .next_line
    mov esi, [auth_fields + 4]
    mov edi, [au_pass]
    call stricmp
    test eax, eax
    jz .next_line
    mov esi, [auth_fields]
    mov edi, cur_user
    mov ecx, 31
    call str_copy_n
    mov esi, [auth_fields + 8]
    mov edi, role_admin_str
    call stricmp
    mov [cur_is_admin], eax
    mov esi, [auth_fields + 12]
    mov edi, cur_run_globs
    mov ecx, 255
    call str_copy_n
    mov esi, [auth_fields + 16]
    mov edi, cur_hide_globs
    mov ecx, 255
    call str_copy_n
    popad
    mov eax, 1
    ret
.fallback:
    mov esi, [au_user]
    mov edi, default_user
    call stricmp
    test eax, eax
    jz .fail
    mov esi, [au_pass]
    mov edi, default_pass
    call stricmp
    test eax, eax
    jz .fail
    mov esi, default_user
    mov edi, cur_user
    mov ecx, 31
    call str_copy_n
    mov dword [cur_is_admin], 1
    mov byte [cur_run_globs], 0
    mov byte [cur_hide_globs], 0
    popad
    mov eax, 1
    ret
.fail:
    popad
    xor eax, eax
    ret

auth_getline_mask:                  ; EDI=buffer, no echo
    push eax
    push ebx
    push esi
    mov esi, edi
    xor ebx, ebx
.loop:
    call getchar
    cmp al, 10
    je .enter
    cmp al, 8
    je .back
    cmp al, 0x20
    jb .loop
    cmp al, 0x7E
    ja .loop
    cmp ebx, 62
    jae .loop
    mov [esi + ebx], al
    inc ebx
    jmp .loop
.back:
    test ebx, ebx
    jz .loop
    dec ebx
    jmp .loop
.enter:
    mov byte [esi + ebx], 0
    call print_nl
    pop esi
    pop ebx
    pop eax
    ret

auth_login:
    pushad
    cmp dword [users_present], 0
    je .no_users
.retry:
    mov esi, msg_login_prompt
    call print_string
    mov edi, auth_user_in
    call getline
    cmp byte [auth_user_in], 0
    jne .have_user
    mov esi, default_user
    mov edi, auth_user_in
    mov ecx, 63
    call str_copy_n
.have_user:
    mov esi, msg_password_prompt
    call print_string
    mov edi, auth_pass_in
    call auth_getline_mask
    mov esi, auth_user_in
    mov edx, auth_pass_in
    call auth_check
    test eax, eax
    jnz .ok
    mov esi, msg_login_incorrect
    call print_string
    jmp .retry
.ok:
    mov esi, msg_login_ok
    call print_string
    mov esi, msg_log_login
    mov edx, cur_user
    call auth_log
    popad
    ret
.no_users:
    mov dword [cur_is_admin], 1
    mov esi, default_user
    mov edi, cur_user
    mov ecx, 31
    call str_copy_n
    mov byte [cur_run_globs], 0
    mov byte [cur_hide_globs], 0
    mov esi, msg_default_root
    call print_string
    mov esi, msg_log_login
    mov edx, cur_user
    call auth_log
    popad
    ret

auth_load_host:
    pushad
    mov esi, sys_cfg_path
    mov edi, FILE_BUF
    mov edx, FILE_MAX
    call auth_read_file
    cmp eax, -1
    je .out
    mov ecx, eax
    mov esi, FILE_BUF
.line:
    cmp ecx, 0
    je .out
    mov edi, host_key
    mov ebx, 9
    push esi
    push ecx
.cmp:
    cmp ebx, 0
    je .matched
    cmp ecx, 0
    je .nomatch
    mov al, [esi]
    mov dl, [edi]
    call toupper_al
    call toupper_dl
    cmp al, dl
    jne .nomatch
    inc esi
    inc edi
    dec ecx
    dec ebx
    jmp .cmp
.matched:
    pop ecx
    pop esi
    add esi, 9
    sub ecx, 9
    mov edi, host_name
    xor ebx, ebx
.copy_value:
    cmp ecx, 0
    je .value_done
    mov al, [esi]
    cmp al, 13
    je .value_done
    cmp al, 10
    je .value_done
    test al, al
    jz .value_done
    cmp ebx, 63
    jae .value_done
    mov [edi + ebx], al
    inc ebx
    inc esi
    dec ecx
    jmp .copy_value
.value_done:
    test ebx, ebx
    jz .value_empty
    cmp byte [edi + ebx - 1], ' '
    jne .value_empty
    dec ebx
    jmp .value_done
.value_empty:
    mov byte [edi + ebx], 0
    jmp .out
.nomatch:
    pop ecx
    pop esi
.skip:
    cmp ecx, 0
    je .out
    mov al, [esi]
    inc esi
    dec ecx
    cmp al, 10
    jne .skip
    jmp .line
.out:
    popad
    ret

create_default_users:
    pushad
    mov eax, [sys_dir_cluster]
    mov esi, users_name83
    xor edx, edx
    call fw_open
    jc .out
    mov esi, default_users_cfg
    call strlen
    mov ecx, eax
    mov esi, default_users_cfg
    call fw_write
    call fw_close
.out:
    popad
    ret

bootlog_write:
    pushad
    cmp dword [tmp_dir_cluster], 0
    je .out
    mov eax, [tmp_dir_cluster]
    mov esi, boot_name83
    xor edx, edx
    call fw_open
    jc .out
    mov esi, msg_bootlog_hdr
    call strlen
    mov ecx, eax
    mov esi, msg_bootlog_hdr
    call fw_write
    jc .close
    mov ecx, [klog_len]
    test ecx, ecx
    jz .close
    mov esi, KLOG_BUF
    call fw_write
.close:
    call fw_close
.out:
    popad
    ret

auth_init:
    pushad
    mov dword [cur_is_admin], 1
    mov dword [users_present], 0
    mov dword [users_size], 0
    mov dword [sys_dir_cluster], 0
    mov dword [tmp_dir_cluster], 0
    mov byte [cur_run_globs], 0
    mov byte [cur_hide_globs], 0
    mov esi, default_user
    mov edi, cur_user
    mov ecx, 31
    call str_copy_n
    mov esi, default_host
    mov edi, host_name
    mov ecx, 63
    call str_copy_n
    cmp byte [fat_mounted], 1
    jne .done
    mov esi, sys_path
    call ensure_dir
    jc .done
    mov esi, sys_path
    xor edi, edi
    xor edx, edx
    call path_resolve
    jc .done
    mov [sys_dir_cluster], eax
    mov esi, tmp_path
    call ensure_dir
    jc .no_tmp
    mov esi, tmp_path
    xor edi, edi
    xor edx, edx
    call path_resolve
    jc .no_tmp
    mov [tmp_dir_cluster], eax
.no_tmp:
    mov esi, users_path
    mov edi, AUTH_BUF
    mov edx, AUTH_MAX - 1
    call auth_read_file
    cmp eax, -1
    jne .users_ok
    call create_default_users
    mov esi, users_path
    mov edi, AUTH_BUF
    mov edx, AUTH_MAX - 1
    call auth_read_file
    cmp eax, -1
    je .no_users
.users_ok:
    mov [users_size], eax
    mov dword [users_present], 1
    jmp .host
.no_users:
    mov dword [users_present], 0
.host:
    call auth_load_host
    call bootlog_write
.done:
    popad
    ret

; -----------------------------------------------------------------------------
;  /SPH autolaunch and .sph execution
; -----------------------------------------------------------------------------
sph_build_args:
    pushad
    mov ecx, [argc]
    sub ecx, [sph_arg_base]
    jnc .count_ok
    xor ecx, ecx
.count_ok:
    cmp ecx, 10
    jbe .count_ok2
    mov ecx, 10
.count_ok2:
    mov [prog_argc], ecx
    mov edi, prog_argbuf
    mov ebp, prog_cmdline
    mov ebx, [sph_arg_base]
    xor edx, edx                   ; output argument index
.loop:
    cmp edx, ecx
    jae .done
    mov [prog_argv + edx*4], edi
    mov esi, [argv + ebx*4]
.copy_arg:
    lodsb
    test al, al
    jz .arg_end
    mov [edi], al
    inc edi
    jmp .copy_arg
.arg_end:
    mov byte [edi], 0
    inc edi
    test edx, edx
    jz .no_space
    mov byte [ebp], ' '
    inc ebp
.no_space:
    mov esi, [argv + ebx*4]
.copy_line:
    lodsb
    test al, al
    jz .line_end
    mov [ebp], al
    inc ebp
    jmp .copy_line
.line_end:
    inc ebx
    inc edx
    jmp .loop
.done:
    mov byte [ebp], 0
    mov dword [prog_argv + edx*4], 0
    mov [prog_argc], edx
    popad
    ret

exec_sph_common:                    ; ESI=path
    pushad
    mov [esp_path], esi
    call require_fat32
    jc .exit
    cmp dword [cur_is_admin], 0
    jne .perm_ok
    mov esi, [esp_path]
    cmp byte [esi], '/'
    je .perm_skip_slash
    cmp byte [esi], 92
    jne .perm_no_slash
.perm_skip_slash:
    inc esi
.perm_no_slash:
    mov edi, cur_run_globs
    call glob_list_match
    test eax, eax
    jz .denied
.perm_ok:
    mov esi, [esp_path]
    call split_path
    jc .path_err
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .not_found
    test byte [ENTRY_OUT + E_ATTR], 0x10
    jnz .is_dir
    mov eax, [ENTRY_OUT + E_SIZE]
    cmp eax, PH_SIZE
    jb .bad_format
    cmp eax, PROG_MAX
    ja .too_large
    mov [prog_file_size], eax
    mov eax, [ENTRY_OUT + E_CLUSTER]
    mov edx, [prog_file_size]
    mov edi, PROG_LOAD
    call read_file_to_buf
    cmp eax, [prog_file_size]
    jb .io_err
    call sph_validate
    jc .bad_format
    call sph_build_args
    mov esi, msg_run
    call print_string
    mov esi, [esp_path]
    call print_string
    mov esi, msg_run_size
    call print_string
    mov eax, [prog_file_size]
    call print_u32
    mov esi, msg_bytes_nl
    call print_string
    mov esi, tag_kern
    mov edi, msg_sph_start
    call dlog_msg
    call prog_execute
    call vga_leave_graphics
    mov esi, tag_kern
    mov edi, msg_sph_exit
    call dlog_msg
    mov esi, msg_run_exit
    call print_string
    jmp .exit
.denied:
    mov esi, msg_permission_denied
    call print_string
    jmp .exit
.path_err:
    mov esi, msg_path_error
    call print_string
    jmp .exit
.not_found:
    mov esi, msg_file_not_found
    call print_string
    jmp .exit
.is_dir:
    mov esi, msg_is_dir
    call print_string
    jmp .exit
.too_large:
    mov esi, msg_prog_too_large
    call print_string
    jmp .exit
.bad_format:
    mov esi, msg_bad_sph
    call print_string
    jmp .exit
.io_err:
    mov esi, msg_io_error
    call print_string
.exit:
    popad
    ret

try_sph_autolaunch:                 ; -> EAX=1 handled / 0 not found
    pushad
    cmp byte [fat_mounted], 1
    jne .no
    mov esi, [argv]
    test esi, esi
    jz .no
    mov al, [esi]
    test al, al
    jz .no
    mov edi, auto_name
    xor ecx, ecx
.copy_base:
    mov al, [esi]
    test al, al
    jz .base_done
    cmp al, '.'
    je .skip_ext
    cmp al, '/'
    je .no
    cmp al, 92
    je .no
    cmp ecx, 8
    jae .no
    cmp al, 'a'
    jb .store
    cmp al, 'z'
    ja .store
    sub al, 32
.store:
    mov [edi + ecx], al
    inc ecx
    inc esi
    jmp .copy_base
.skip_ext:
    mov al, [esi]
    test al, al
    jz .base_done
    inc esi
    jmp .skip_ext
.base_done:
    test ecx, ecx
    jz .no
    mov byte [edi + ecx], 0
    mov edi, auto_path
    mov esi, sph_dir_prefix
.copy_prefix:
    lodsb
    test al, al
    jz .prefix_done
    stosb
    jmp .copy_prefix
.prefix_done:
    mov esi, auto_name
.copy_name:
    lodsb
    test al, al
    jz .name_done
    stosb
    jmp .copy_name
.name_done:
    mov esi, sph_suffix
.copy_suffix:
    lodsb
    test al, al
    jz .path_done
    stosb
    jmp .copy_suffix
.path_done:
    mov byte [edi], 0
    mov esi, auto_path
    call split_path
    jc .no
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .no
    test byte [ENTRY_OUT + E_ATTR], 0x10
    jnz .no
    mov esi, auto_path
    call exec_sph_common
    popad
    mov eax, 1
    ret
.no:
    popad
    xor eax, eax
    ret

; -----------------------------------------------------------------------------
;  File loading / hex dump / text helpers used by the commands
; -----------------------------------------------------------------------------
load_file_buf:                      ; ESI=path -> CF, file_size
    pushad
    call split_path
    jc .fail
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .fail
    test byte [ENTRY_OUT + E_ATTR], 0x10
    jnz .fail
    mov eax, [ENTRY_OUT + E_SIZE]
    mov [file_real_size], eax
    cmp eax, FILE_MAX
    jbe .size_ok
    mov eax, FILE_MAX
.size_ok:
    mov [file_size], eax
    mov eax, [ENTRY_OUT + E_CLUSTER]
    mov edx, [file_size]
    mov edi, FILE_BUF
    call read_file_to_buf
    cmp eax, [file_size]
    jb .fail
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

hex_dump_buf:                       ; ESI=buffer, ECX=length
    pushad
    mov [hd_ptr], esi
    mov [hd_len], ecx
    xor ebp, ebp
.line:
    cmp ebp, [hd_len]
    jae .done
    mov eax, ebp
    call print_hex32
    mov al, ':'
    call print_char
    mov al, ' '
    call print_char
    xor ebx, ebx
.hex:
    cmp ebx, 16
    jae .ascii
    mov eax, ebp
    add eax, ebx
    cmp eax, [hd_len]
    jae .pad
    mov edx, [hd_ptr]
    add edx, eax
    movzx eax, byte [edx]
    call print_hex8
    mov al, ' '
    call print_char
    jmp .hex_next
.pad:
    mov esi, msg_hex_pad
    call print_string
.hex_next:
    inc ebx
    jmp .hex
.ascii:
    mov al, ' '
    call print_char
    mov al, '|'
    call print_char
    xor ebx, ebx
.ascii_loop:
    cmp ebx, 16
    jae .ascii_end
    mov eax, ebp
    add eax, ebx
    cmp eax, [hd_len]
    jae .ascii_end
    mov edx, [hd_ptr]
    add edx, eax
    movzx eax, byte [edx]
    cmp al, 32
    jb .dot
    cmp al, 126
    ja .dot
    jmp .put
.dot:
    mov al, '.'
.put:
    call print_char
    inc ebx
    jmp .ascii_loop
.ascii_end:
    mov al, '|'
    call print_char
    call print_nl
    add ebp, 16
    jmp .line
.done:
    popad
    ret

; -----------------------------------------------------------------------------
;  New shell commands
; -----------------------------------------------------------------------------
cmd_dmesg:
    mov esi, KLOG_BUF
    mov al, [esi]
    test al, al
    jnz .print
    mov esi, msg_log_empty
    call print_string
    ret
.print:
    call print_string
    ret

cmd_bootlog:
    mov esi, msg_bootlog_title
    call print_string
    mov esi, KLOG_BUF
    call print_string
    ret

cmd_mem:
    pushad
    mov esi, msg_mem_hdr
    call print_string
    mov esi, msg_mem_kernel
    call print_string
    mov eax, 0x10000
    call print_hex32
    call print_nl
    mov esi, msg_mem_prog
    call print_string
    mov eax, PROG_LOAD
    call print_hex32
    call print_nl
    mov esi, msg_mem_pstack
    call print_string
    mov eax, PROG_STACK_TOP
    call print_hex32
    call print_nl
    mov esi, msg_mem_klog
    call print_string
    mov eax, KLOG_BUF
    call print_hex32
    call print_nl
    mov esi, msg_mem_file
    call print_string
    mov eax, FILE_BUF
    call print_hex32
    call print_nl
    mov esi, msg_mem_edit
    call print_string
    mov eax, EDIT_BUF
    call print_hex32
    call print_nl
    mov esi, msg_mem_ahci
    call print_string
    mov eax, AHCI_MEM_BASE
    call print_hex32
    call print_nl
    popad
    ret

cmd_uname:
    cmp dword [argc], 2
    jb .short
    mov esi, [argv+4]
    mov edi, opt_dash_a
    call stricmp
    test eax, eax
    jz .short
    mov esi, msg_uname_a
    call print_string
    ret
.short:
    mov esi, msg_uname
    call print_string
    ret

cmd_hostname:
    mov esi, host_name
    call print_string
    call print_nl
    ret

cmd_uptime:
    pushad
    call rtc_read
    movzx eax, byte [rtc_hour]
    imul eax, eax, 3600
    movzx ecx, byte [rtc_min]
    imul ecx, ecx, 60
    add eax, ecx
    movzx ecx, byte [rtc_sec]
    add eax, ecx
    sub eax, [boot_sec]
    jnc .ok
    add eax, 86400
.ok:
    mov [up_sec], eax
    xor edx, edx
    mov ebx, 86400
    div ebx
    mov [up_days], eax
    mov eax, edx
    xor edx, edx
    mov ebx, 3600
    div ebx
    mov [up_hours], eax
    mov eax, edx
    xor edx, edx
    mov ebx, 60
    div ebx
    mov [up_mins], eax
    mov [up_secs], edx
    mov esi, msg_uptime
    call print_string
    mov eax, [up_days]
    call print_u32
    mov esi, msg_d
    call print_string
    mov eax, [up_hours]
    call print_u32
    mov esi, msg_h
    call print_string
    mov eax, [up_mins]
    call print_u32
    mov esi, msg_m
    call print_string
    mov eax, [up_secs]
    call print_u32
    mov esi, msg_s
    call print_string
    popad
    ret

cmd_lsdev:
    pushad
    mov esi, msg_lsdev_hdr
    call print_string
    xor ebx, ebx
.loop:
    cmp ebx, DRIVE_COUNT
    jae .inputs
    cmp byte [drv_type + ebx], DRV_TYPE_NONE
    je .next
    mov esi, msg_two_sp
    call print_string
    mov al, 'A'
    add al, bl
    call print_char
    mov al, ':'
    call print_char
    mov al, ' '
    call print_char
    cmp byte [drv_type + ebx], DRV_TYPE_AHCI
    je .ahci
    cmp byte [drv_type + ebx], DRV_TYPE_USB
    je .usb
    mov esi, str_ata_short
    jmp .type
.ahci:
    mov esi, str_ahci_short
    jmp .type
.usb:
    mov esi, str_usb_short
.type:
    call print_string
    mov esi, msg_lsdev_sec
    call print_string
    mov eax, [drv_sectors + ebx*4]
    call print_u32
    call print_nl
.next:
    inc ebx
    jmp .loop
.inputs:
    mov esi, msg_lsdev_kbd
    call print_string
    movzx eax, byte [mouse_present]
    test eax, eax
    jz .nomouse
    movzx eax, byte [mouse_type]
    cmp eax, 2
    je .usbmouse
    mov esi, msg_mouse_ps2
    jmp .mprint
.usbmouse:
    mov esi, msg_mouse_usb
.mprint:
    call print_string
    jmp .done
.nomouse:
    mov esi, msg_mouse_none
    call print_string
.done:
    popad
    ret

cmd_stat:
    call require_fat32
    jc .ret
    cmp dword [argc], 2
    jb .usage
    mov esi, [argv+4]
    call split_path
    jc .notfound
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .notfound
    mov esi, msg_stat_name
    call print_string
    mov esi, [argv+4]
    call print_string
    call print_nl
    mov esi, msg_stat_size
    call print_string
    mov eax, [ENTRY_OUT + E_SIZE]
    call print_u32
    mov esi, msg_bytes_nl
    call print_string
    mov esi, msg_stat_cluster
    call print_string
    mov eax, [ENTRY_OUT + E_CLUSTER]
    call print_u32
    call print_nl
    mov esi, msg_stat_attr
    call print_string
    movzx eax, byte [ENTRY_OUT + E_ATTR]
    call print_hex8
    call print_nl
    test byte [ENTRY_OUT + E_ATTR], 0x10
    jz .ret
    mov esi, msg_stat_dir
    call print_string
.ret:
    ret
.usage:
    mov esi, msg_usage_stat
    call print_string
    ret
.notfound:
    mov esi, msg_file_not_found
    call print_string
    ret

cmd_head:
    pushad
    call require_fat32
    jc .out
    cmp dword [argc], 2
    jb .usage
    mov dword [line_n], 10
    cmp dword [argc], 3
    jb .n_ok
    mov esi, [argv+8]
    call parse_u32
    jc .usage
    mov [line_n], eax
.n_ok:
    mov esi, [argv+4]
    call load_file_buf
    jc .notfound
    mov esi, FILE_BUF
    mov ecx, [file_size]
    mov ebx, [line_n]
    mov byte [head_last], 10
    test ebx, ebx
    jz .done
.loop:
    test ecx, ecx
    jz .done
    mov al, [esi]
    inc esi
    dec ecx
    mov [head_last], al
    call print_char
    cmp al, 10
    jne .loop
    dec ebx
    jnz .loop
.done:
    cmp byte [head_last], 10
    je .out
    call print_nl
    jmp .out
.usage:
    mov esi, msg_usage_head
    call print_string
    jmp .out
.notfound:
    mov esi, msg_file_not_found
    call print_string
.out:
    popad
    ret

cmd_tail:
    pushad
    call require_fat32
    jc .out
    cmp dword [argc], 2
    jb .usage
    mov dword [line_n], 10
    cmp dword [argc], 3
    jb .n_ok
    mov esi, [argv+8]
    call parse_u32
    jc .usage
    mov [line_n], eax
.n_ok:
    mov esi, [argv+4]
    call load_file_buf
    jc .notfound
    mov esi, FILE_BUF
    mov ecx, [file_size]
    mov eax, 1
.count:
    test ecx, ecx
    jz .counted
    cmp byte [esi], 10
    jne .count_next
    inc eax
.count_next:
    inc esi
    dec ecx
    jmp .count
.counted:
    mov ebx, [line_n]
    cmp eax, ebx
    jbe .start_zero
    sub eax, ebx
    mov ebx, eax
    jmp .skip
.start_zero:
    xor ebx, ebx
.skip:
    mov esi, FILE_BUF
    mov ecx, [file_size]
    test ebx, ebx
    jz .print
.skip_line:
    test ecx, ecx
    jz .print
    mov al, [esi]
    inc esi
    dec ecx
    cmp al, 10
    jne .skip_line
    dec ebx
    jnz .skip_line
.print:
    test ecx, ecx
    jz .print_done
    mov al, [esi]
    inc esi
    dec ecx
    call print_char
    jmp .print
.print_done:
    call print_nl
    jmp .out
.usage:
    mov esi, msg_usage_tail
    call print_string
    jmp .out
.notfound:
    mov esi, msg_file_not_found
    call print_string
.out:
    popad
    ret

cmd_wc:
    pushad
    call require_fat32
    jc .out
    cmp dword [argc], 2
    jb .usage
    mov esi, [argv+4]
    call load_file_buf
    jc .notfound
    xor ebx, ebx
    xor edx, edx
    xor ebp, ebp
    mov esi, FILE_BUF
    mov ecx, [file_size]
.loop:
    test ecx, ecx
    jz .done
    lodsb
    dec ecx
    cmp al, 10
    jne .not_nl
    inc ebx
.not_nl:
    cmp al, ' '
    je .sep
    cmp al, 9
    je .sep
    cmp al, 10
    je .sep
    cmp al, 13
    je .sep
    test ebp, ebp
    jnz .loop
    inc edx
    mov ebp, 1
    jmp .loop
.sep:
    xor ebp, ebp
    jmp .loop
.done:
    mov esi, msg_wc_lines
    call print_string
    mov eax, ebx
    call print_u32
    mov al, ' '
    call print_char
    mov eax, edx
    call print_u32
    mov al, ' '
    call print_char
    mov eax, [file_size]
    call print_u32
    mov al, ' '
    call print_char
    mov esi, [argv+4]
    call print_string
    call print_nl
    jmp .out
.usage:
    mov esi, msg_usage_wc
    call print_string
    jmp .out
.notfound:
    mov esi, msg_file_not_found
    call print_string
.out:
    popad
    ret

cmd_hexdump:
    pushad
    call require_fat32
    jc .out
    cmp dword [argc], 2
    jb .usage
    mov esi, [argv+4]
    call load_file_buf
    jc .notfound
    mov esi, FILE_BUF
    mov ecx, [file_size]
    call hex_dump_buf
    jmp .out
.usage:
    mov esi, msg_usage_hexdump
    call print_string
    jmp .out
.notfound:
    mov esi, msg_file_not_found
    call print_string
.out:
    popad
    ret

cmd_sec:
    pushad
    call require_fat32
    jc .out
    cmp dword [argc], 2
    jb .usage
    mov esi, [argv+4]
    call parse_u32
    jc .usage
    mov [sec_lba], eax
    mov edi, SECTOR_BUF
    call ata_read_sector
    jc .io
    mov esi, msg_sec_hdr
    call print_string
    mov eax, [sec_lba]
    call print_u32
    mov esi, msg_sec_drive
    call print_string
    mov al, 'A'
    add al, [cur_drive]
    call print_char
    call print_nl
    mov esi, SECTOR_BUF
    mov ecx, 512
    call hex_dump_buf
    jmp .out
.usage:
    mov esi, msg_usage_sec
    call print_string
    jmp .out
.io:
    mov esi, msg_io_error
    call print_string
.out:
    popad
    ret

cmd_fsck:
    pushad
    call require_fat32
    jc .out
    xor eax, eax
    mov edi, SECTOR_BUF
    call ata_read_sector
    jc .io
    cmp word [SECTOR_BUF + 510], 0xAA55
    jne .bad
    mov eax, [fat_start]
    mov edi, SECTOR_BUF
    call ata_read_sector
    jc .io
    mov eax, [SECTOR_BUF]
    and eax, 0x0FFFFFFF
    cmp eax, 0x0FFFFFF8
    jb .badfat
    mov eax, [SECTOR_BUF + 4]
    and eax, 0x0FFFFFFF
    cmp eax, 0x0FFFFFF8
    jb .badfat
    mov eax, [bs_root_cluster]
    cmp eax, 2
    jb .bad
    cmp eax, [max_cluster]
    ja .bad
    mov esi, msg_fsck_ok
    call print_string
    jmp .out
.badfat:
    mov esi, msg_fsck_badfat
    call print_string
    jmp .out
.bad:
    mov esi, msg_fsck_bad
    call print_string
    jmp .out
.io:
    mov esi, msg_io_error
    call print_string
.out:
    popad
    ret

cmd_poweroff:
    mov dx, 0x604
    mov ax, 0x2000
    out dx, ax
    mov dx, 0xB004
    mov ax, 0x2000
    out dx, ax
    mov dx, 0x5307
    mov ax, 0x0003
    out dx, ax
.halt:
    cli
    hlt
    jmp .halt

cmd_whoami:
    mov esi, cur_user
    call print_string
    call print_nl
    ret

cmd_id:
    mov esi, msg_id_user
    call print_string
    mov esi, cur_user
    call print_string
    mov esi, msg_id_role
    call print_string
    cmp dword [cur_is_admin], 0
    je .user
    mov esi, msg_role_admin
    jmp .role
.user:
    mov esi, msg_role_user
.role:
    call print_string
    mov esi, msg_id_run
    call print_string
    mov esi, cur_run_globs
    call print_string
    mov esi, msg_id_hide
    call print_string
    mov esi, cur_hide_globs
    call print_string
    call print_nl
    ret

cmd_su:
    pushad
    cmp dword [argc], 2
    jb .full
    mov esi, [argv+4]
    mov edi, auth_user_in
    mov ecx, 63
    call str_copy_n
    mov esi, msg_password_prompt
    call print_string
    mov edi, auth_pass_in
    call auth_getline_mask
    mov esi, auth_user_in
    mov edx, auth_pass_in
    call auth_check
    test eax, eax
    jz .fail
    mov esi, msg_login_ok
    call print_string
    mov esi, msg_log_login
    mov edx, cur_user
    call auth_log
    popad
    ret
.full:
    call auth_login
    popad
    ret
.fail:
    mov esi, msg_login_incorrect
    call print_string
    popad
    ret

cmd_logout:
    pushad
    mov esi, msg_log_logout
    mov edx, cur_user
    call auth_log
    mov dword [cur_is_admin], 0
    mov byte [cur_user], 0
    cmp byte [fat_mounted], 1
    jne .no_fs
    mov eax, [bs_root_cluster]
    mov [cur_dir_cluster], eax
.no_fs:
    mov dword [path_depth], 0
    mov byte [cur_path], '/'
    mov byte [cur_path + 1], 0
    call auth_login
    popad
    ret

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
    call vga_leave_graphics
    mov esi, tag_kern
    mov edi, msg_edit_start
    call dlog_msg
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

; =============================================================================
;  Data for the extension module
; =============================================================================
empty_str       db 0

tag_info        db 'INFO', 0
tag_warn        db 'WARN', 0
tag_err         db 'ERR', 0
tag_kern        db 'KERN', 0
tag_pci         db 'PCI', 0
tag_disk        db 'DISK', 0
tag_fat32       db 'FAT32', 0
tag_auth        db 'AUTH', 0

msg_log_boot        db 'SpheraOS/32 kernel boot', 0
msg_log_ctrl        db 'storage controllers=', 0
msg_log_sectors     db 'sectors=', 0
msg_log_fat_mount   db 'FAT32 volume mounted', 0
msg_log_empty       db '(kernel log is empty)', 10, 0
msg_bootlog_title   db 'Kernel boot log (/TMP/BOOT.LOG):', 10, 0
msg_bootlog_hdr     db 'SpheraOS/32 boot log', 10, 0
msg_log_login       db 'login: ', 0
msg_log_logout      db 'logout: ', 0
msg_sph_start       db '.sph program start', 0
msg_sph_exit        db '.sph program exit', 0
msg_edit_start      db '.sph editor start', 0
msg_edit_exit       db '.sph editor exit', 0

str_ata_short       db 'ATA', 0
str_ahci_short      db 'AHCI', 0
str_usb_short       db 'USB', 0

default_user        db 'root', 0
default_pass        db 'root', 0
default_host        db 'sphera32', 0
role_admin_str      db 'admin', 0
sys_name_str        db 'SYS', 0
host_key            db 'HOSTNAME=', 0
opt_dash_a          db '-a', 0

sys_path            db '/SYS', 0
tmp_path            db '/TMP', 0
users_path          db '/SYS/USERS.CFG', 0
sys_cfg_path        db '/SYS/SYSTEM.CFG', 0
users_name83        db 'USERS   CFG', 0
boot_name83         db 'BOOT    LOG', 0
default_users_cfg   db 'root:root:admin::', 13, 10, 0
sph_dir_prefix      db '/SPH/', 0
sph_suffix          db '.SPH', 0

msg_login_prompt    db 'Login: ', 0
msg_password_prompt db 'Password: ', 0
msg_login_incorrect db 'Login incorrect.', 10, 0
msg_login_ok        db 'Logged in.', 10, 0
msg_default_root    db 'No USERS.CFG, defaulting to root.', 10, 0
msg_permission_denied db 'Permission denied.', 10, 0

msg_mem_hdr         db 'Memory map:', 10, 0
msg_mem_kernel      db '  kernel image : ', 0
msg_mem_prog        db '  program load : ', 0
msg_mem_pstack      db '  program stack: ', 0
msg_mem_klog        db '  kernel log   : ', 0
msg_mem_file        db '  file buffer  : ', 0
msg_mem_edit        db '  edit buffer  : ', 0
msg_mem_ahci        db '  AHCI/USB pool: ', 0

msg_uname           db 'SpheraOS/32', 10, 0
msg_uname_a         db 'SpheraOS/32 sphera32 0.3 i386', 10, 0

msg_uptime          db 'up ', 0
msg_d               db 'd ', 0
msg_h               db 'h ', 0
msg_m               db 'm ', 0
msg_s               db 's', 10, 0

msg_lsdev_hdr       db 'Devices:', 10, 0
msg_lsdev_sec       db ' sectors=', 0
msg_lsdev_kbd       db '  input: PS/2 keyboard', 10, 0
msg_mouse_ps2       db '  mouse: PS/2', 10, 0
msg_mouse_usb       db '  mouse: USB HID', 10, 0
msg_mouse_none      db '  mouse: none', 10, 0

msg_stat_name       db 'Name      : ', 0
msg_stat_size       db 'Size      : ', 0
msg_stat_cluster    db 'Cluster   : ', 0
msg_stat_attr       db 'Attribute : 0x', 0
msg_stat_dir        db '(directory)', 10, 0

msg_hex_pad         db '   ', 0
msg_wc_lines        db '', 0

msg_usage_stat      db 'Usage: STAT file', 10, 0
msg_usage_head      db 'Usage: HEAD file [lines]', 10, 0
msg_usage_tail      db 'Usage: TAIL file [lines]', 10, 0
msg_usage_wc        db 'Usage: WC file', 10, 0
msg_usage_hexdump   db 'Usage: HEXDUMP file', 10, 0
msg_usage_sec       db 'Usage: SEC lba', 10, 0
msg_usage_edit      db 'Usage: EDIT file', 10, 0

msg_sec_hdr         db 'Sector ', 0
msg_sec_drive       db ' drive ', 0

msg_fsck_ok         db 'FSCK: basic FAT32 checks passed.', 10, 0
msg_fsck_badfat     db 'FSCK: FAT boot entries look invalid.', 10, 0
msg_fsck_bad        db 'FSCK: boot sector or root cluster is invalid.', 10, 0

msg_id_user         db 'user=', 0
msg_id_role         db ' role=', 0
msg_role_admin      db 'admin', 10, 0
msg_role_user       db 'user', 10, 0
msg_id_run          db '  run=', 0
msg_id_hide         db '  hide=', 0

msg_edit_keys       db '^S Save  ^Q Quit', 0
msg_edit_saved      db 'SAVED', 0
msg_edit_saveerr    db 'SAVE ERROR', 0
msg_edit_nofs       db 'NO FILESYSTEM', 0
msg_edit_unsaved    db 'UNSAVED Y=save N=quit', 0
msg_edit_done       db 'Editor closed.', 10, 0

; ---- runtime state ----
klog_len            dd 0
boot_sec            dd 0
cur_is_admin        dd 1
cur_user            times 32 db 0
cur_run_globs       times 256 db 0
cur_hide_globs      times 256 db 0
sys_dir_cluster     dd 0
tmp_dir_cluster     dd 0
users_present       dd 0
users_size          dd 0
host_name           times 64 db 0

dm_tag              dd 0
dm_msg              dd 0
au_user             dd 0
au_pass             dd 0
auth_fields         times 5 dd 0
auth_line           times 256 db 0
auth_user_in        times 64 db 0
auth_pass_in        times 64 db 0
auth_msg            times 128 db 0
al_prefix           dd 0
al_name             dd 0
arf_dest            dd 0
arf_max             dd 0
arf_result          dd 0

gl_name             dd 0
gl_list             dd 0
glob_buf            times 64 db 0
perm_name_buf       times 16 db 0

file_size           dd 0
file_real_size      dd 0
line_n              dd 0
head_last           db 0
hd_ptr              dd 0
hd_len              dd 0
sec_lba             dd 0

up_sec              dd 0
up_days             dd 0
up_hours            dd 0
up_mins             dd 0
up_secs             dd 0

prog_argc           dd 0
sph_arg_base        dd 0
prog_argv           times 10 dd 0
prog_argbuf         times 256 db 0
prog_cmdline        times 256 db 0

esp_path            dd 0
auto_path           times 64 db 0
auto_name           times 16 db 0

edit_len            dd 0
edit_pos            dd 0
edit_top            dd 0
edit_dirty          db 0
edit_msg            db 0
edit_crow           dd 0
edit_ccol           dd 0
edit_parent         dd 0
edit_name83         times 12 db 0
edit_name           times 64 db 0
edit_char           db 0

; =============================================================================
;  Cross-drive copy / move
;
;  The FAT32 layer always operates on the currently mounted drive, so these
;  helpers mount the source or destination drive as needed.  Every operation
;  works on directory clusters, which stay valid across a remount.  The
;  original drive and working directory are restored when the command ends.
; =============================================================================
xd_orig_drive       dd 0
xd_orig_path        times 256 db 0
xd_src_drive        dd 0
xd_dst_drive        dd 0
xd_src_path         times 256 db 0
xd_dst_path         times 256 db 0
xd_abs_tmp          times 256 db 0
xd_abs_dst          dd 0
xd_src_parent       dd 0
xd_src_name83       times 12 db 0
xd_dst_parent       dd 0
xd_dst_name83       times 12 db 0
xd_tmp_parent       dd 0
xd_tmp_name83       times 12 db 0
xd_src_cluster      dd 0
xd_src_lba          dd 0
xd_src_off          dd 0
xd_dst_cluster      dd 0
xd_move_flag        dd 0
xd_errmsg           dd 0
xd_depth            dd 0
xd_iw_anc           dd 0

xd_mk_parent        dd 0
xd_mk_name          dd 0
xd_mk_new           dd 0
xd_mk_result        dd 0

xdf_src             dd 0
xdf_size            dd 0
xdf_parent          dd 0
xdf_name            dd 0

xd_set_err:                         ; ESI = message
    mov [xd_errmsg], esi
    stc
    ret

xd_use_drive:                       ; EAX = drive -> CF on error
    cmp eax, DRIVE_COUNT
    jae .bad
    cmp byte [drv_type + eax], DRV_TYPE_NONE
    je .bad
    cmp eax, [cur_drive]
    jne .mount
    cmp byte [fat_mounted], 1
    je .ok
.mount:
    call fat_mount_drive
    jc .bad
.ok:
    clc
    ret
.bad:
    mov esi, msg_drive_missing
    call xd_set_err
    ret

xd_parse_spec:                      ; ESI=input, EDI=out -> EAX=drive or -1
    push ebx
    push ecx
    push edx
    push esi
    push edi
    mov ebx, -1
    xor ecx, ecx
    mov al, [esi]
    mov dl, al
    or dl, 0x20
    cmp dl, 'a'
    jb .no_prefix
    cmp dl, 'z'
    ja .no_prefix
    cmp byte [esi + 1], ':'
    jne .no_prefix
    sub dl, 'a'
    movzx eax, dl
    cmp eax, DRIVE_COUNT
    jae .no_prefix
    mov ebx, eax
    add esi, 2
    cmp byte [esi], 0
    je .root
    cmp byte [esi], '/'
    je .copy
    cmp byte [esi], 92
    je .copy
    mov byte [edi], '/'
    inc edi
    inc ecx
    jmp .copy
.root:
    mov byte [edi], '/'
    inc edi
    inc ecx
    jmp .finish
.no_prefix:
.copy:
    cmp ecx, 254
    jae .finish
    lodsb
    mov [edi], al
    inc edi
    inc ecx
    test al, al
    jz .done_copy
    jmp .copy
.done_copy:
    mov eax, ebx
    pop edi
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret
.finish:
    mov byte [edi], 0
    mov eax, ebx
    pop edi
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

xd_trim_slash:                      ; EDI=string, remove trailing separators
    push eax
    push esi
    mov esi, edi
    xor eax, eax
.len:
    cmp byte [esi + eax], 0
    je .got
    inc eax
    jmp .len
.got:
    cmp eax, 1
    jbe .done
    cmp byte [edi + eax - 1], '/'
    je .cut
    cmp byte [edi + eax - 1], 92
    jne .done
.cut:
    dec eax
    mov byte [edi + eax], 0
    jmp .got
.done:
    pop esi
    pop eax
    ret

xd_ends_slash:                      ; ESI=string -> EAX=1 if ends with separator
    push ecx
    push esi
    mov eax, 1
    cmp byte [esi], 0
    je .done
    xor ecx, ecx
.len:
    cmp byte [esi + ecx], 0
    je .at_end
    inc ecx
    jmp .len
.at_end:
    cmp byte [esi + ecx - 1], '/'
    je .done
    cmp byte [esi + ecx - 1], 92
    je .done
    xor eax, eax
.done:
    pop esi
    pop ecx
    ret

xd_abs_make:                        ; EDI=path, make relative paths absolute
    pushad
    mov [xd_abs_dst], edi
    mov esi, edi
    cmp byte [esi], '/'
    je .done
    cmp byte [esi], 92
    je .done
    mov edi, xd_abs_tmp
    mov esi, cur_path
    mov ecx, 255
.copy_cur:
    lodsb
    test al, al
    jz .cur_done
    stosb
    loop .copy_cur
.cur_done:
    mov eax, edi
    sub eax, xd_abs_tmp
    cmp eax, 1
    jbe .no_sep
    cmp byte [edi - 1], '/'
    je .no_sep
    mov al, '/'
    stosb
.no_sep:
    mov esi, [xd_abs_dst]
.copy_path:
    lodsb
    test al, al
    jz .copied
    stosb
    jmp .copy_path
.copied:
    mov byte [edi], 0
    mov esi, xd_abs_tmp
    mov edi, [xd_abs_dst]
.copy_back:
    lodsb
    stosb
    test al, al
    jnz .copy_back
.done:
    popad
    ret

xd_is_within:                       ; EAX=ancestor, EDX=descendant -> EAX=1
    push ebx
    push ebp
    push esi
    push edi
    mov [xd_iw_anc], eax
    mov ebx, edx
    xor ebp, ebp
.loop:
    inc ebp
    cmp ebp, 4096
    ja .no
    cmp ebx, [xd_iw_anc]
    je .yes
    cmp ebx, [bs_root_cluster]
    je .no
    mov eax, ebx
    mov esi, dotdot_name83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .no
    mov ebx, [ENTRY_OUT + E_CLUSTER]
    test ebx, ebx
    jnz .loop
    mov ebx, [bs_root_cluster]
    jmp .loop
.yes:
    mov eax, 1
    jmp .out
.no:
    xor eax, eax
.out:
    pop edi
    pop esi
    pop ebp
    pop ebx
    ret

xd_mkdir_open:                      ; EAX=parent, ESI=name83 -> EAX=cluster
    pushad
    mov [xd_mk_parent], eax
    mov [xd_mk_name], esi
    mov eax, [xd_mk_parent]
    mov esi, [xd_mk_name]
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .create
    test byte [ENTRY_OUT + E_ATTR], 0x10
    jz .not_dir
    mov eax, [ENTRY_OUT + E_CLUSTER]
    test eax, eax
    jnz .have
    mov eax, [bs_root_cluster]
.have:
    mov [xd_mk_result], eax
    popad
    mov eax, [xd_mk_result]
    clc
    ret
.create:
    call fat_alloc
    jc .no_space
    mov [xd_mk_new], eax
    mov eax, [xd_mk_parent]
    mov esi, [xd_mk_name]
    mov edx, 0x10
    mov ebx, [xd_mk_new]
    xor ecx, ecx
    call dir_add_entry
    jc .io

    mov eax, [xd_mk_new]
    call cluster_to_lba
    mov [dot_lba], eax

    mov esi, dot_name83
    mov edx, 0x10
    mov ebx, [xd_mk_new]
    xor ecx, ecx
    call fill_entry
    mov eax, [dot_lba]
    xor edx, edx
    mov esi, new_entry
    call dir_update_entry
    jc .io

    mov esi, dotdot_name83
    mov edx, 0x10
    mov ebx, [xd_mk_parent]
    cmp ebx, [bs_root_cluster]
    jne .dotdot_ok
    xor ebx, ebx
.dotdot_ok:
    xor ecx, ecx
    call fill_entry
    mov eax, [dot_lba]
    mov edx, 32
    mov esi, new_entry
    call dir_update_entry
    jc .io

    mov eax, [xd_mk_new]
    mov [xd_mk_result], eax
    popad
    mov eax, [xd_mk_result]
    clc
    ret
.not_dir:
    mov esi, msg_not_dir
    call xd_set_err
    popad
    stc
    ret
.no_space:
    mov esi, msg_no_space
    call xd_set_err
    popad
    stc
    ret
.io:
    mov esi, msg_io_error
    call xd_set_err
    popad
    stc
    ret

xd_copy_file:                       ; EAX=cluster, EDX=size, EBX=parent, ESI=name83
    pushad
    mov [xdf_src], eax
    mov [xdf_size], edx
    mov [xdf_parent], ebx
    mov [xdf_name], esi
    cmp edx, COPY_MAX
    ja .too_large
    mov eax, [xd_src_drive]
    call xd_use_drive
    jc .err
    mov eax, [xdf_src]
    mov edx, [xdf_size]
    mov edi, COPY_BUF
    call read_file_to_buf
    cmp eax, [xdf_size]
    jb .io
    mov eax, [xd_dst_drive]
    call xd_use_drive
    jc .err
    mov eax, [xdf_parent]
    mov esi, [xdf_name]
    xor edx, edx
    call fw_open
    jc .cannot
    mov ecx, [xdf_size]
    test ecx, ecx
    jz .close
    mov esi, COPY_BUF
    call fw_write
    jc .write_fail
.close:
    call fw_close
    popad
    clc
    ret
.write_fail:
    call fw_close
.io:
    mov esi, msg_io_error
    call xd_set_err
    popad
    stc
    ret
.cannot:
    mov esi, msg_cannot_create
    call xd_set_err
    popad
    stc
    ret
.too_large:
    mov esi, msg_too_large
    call xd_set_err
    popad
    stc
    ret
.err:
    popad
    stc
    ret

xd_copy_dir:                        ; EAX=source dir cluster, EDX=dest dir cluster
    push ebp
    mov ebp, esp
    sub esp, 64
    mov [ebp - 4], eax
    mov [ebp - 8], edx
    mov [ebp - 12], eax
    mov dword [ebp - 16], 0
    inc dword [xd_depth]
    cmp dword [xd_depth], 32
    ja .depth_err
.loop:
    mov eax, [xd_src_drive]
    call xd_use_drive
    jc .err
    mov eax, [ebp - 12]
    cmp eax, 2
    jb .done
    cmp eax, [max_cluster]
    ja .done
    cmp eax, 0x0FFFFFF8
    jae .done
    mov edi, CLUSTER_BUF
    call read_cluster
    jc .io

    mov esi, CLUSTER_BUF
    add esi, [ebp - 16]
    cmp byte [esi], 0
    je .done
    cmp byte [esi], 0xE5
    je .skip
    cmp byte [esi + 11], 0x0F
    je .skip
    test byte [esi + 11], 0x08
    jnz .skip
    cmp byte [esi], '.'
    jne .not_dot
    cmp byte [esi + 1], ' '
    je .skip
    cmp byte [esi + 1], '.'
    jne .not_dot
    cmp byte [esi + 2], ' '
    je .skip
.not_dot:
    mov eax, [ebp - 12]
    call cluster_to_lba
    mov edx, [ebp - 16]
    shr edx, 9
    add eax, edx
    mov [ebp - 20], eax
    mov eax, [ebp - 16]
    and eax, 511
    mov [ebp - 24], eax

    mov esi, CLUSTER_BUF
    add esi, [ebp - 16]
    lea edi, [ebp - 48]
    mov ecx, 11
    rep movsb
    mov esi, CLUSTER_BUF
    add esi, [ebp - 16]
    movzx eax, byte [esi + 11]
    mov [ebp - 36], eax
    movzx eax, word [esi + 20]
    shl eax, 16
    movzx edx, word [esi + 26]
    or eax, edx
    mov [ebp - 28], eax
    mov eax, [esi + 28]
    mov [ebp - 32], eax

    add dword [ebp - 16], 32
    mov eax, [ebp - 16]
    cmp eax, [cluster_size]
    jb .scan_ok
    mov eax, [ebp - 12]
    call fat_get
    jc .io
    mov [ebp - 12], eax
    mov dword [ebp - 16], 0
.scan_ok:
    test dword [ebp - 36], 0x10
    jz .file
    cmp dword [ebp - 28], 0
    jz .advance
    mov eax, [xd_src_drive]
    cmp eax, [xd_dst_drive]
    jne .dir_ok
    mov eax, [ebp - 28]
    mov edx, [ebp - 8]
    call xd_is_within
    test eax, eax
    jnz .self_err
.dir_ok:
    mov eax, [xd_dst_drive]
    call xd_use_drive
    jc .err
    mov eax, [ebp - 8]
    lea esi, [ebp - 48]
    call xd_mkdir_open
    jc .err
    mov [ebp - 52], eax
    mov eax, [ebp - 28]
    mov edx, [ebp - 52]
    call xd_copy_dir
    jc .err
    cmp dword [xd_move_flag], 0
    je .advance
    mov eax, [xd_src_drive]
    call xd_use_drive
    jc .err
    mov eax, [ebp - 28]
    call fat_free_chain
    mov eax, [ebp - 20]
    mov edx, [ebp - 24]
    call dir_set_deleted
    jc .io
    jmp .advance
.file:
    mov eax, [xd_src_drive]
    call xd_use_drive
    jc .err
    mov eax, [ebp - 28]
    mov edx, [ebp - 32]
    mov ebx, [ebp - 8]
    lea esi, [ebp - 48]
    call xd_copy_file
    jc .err
    cmp dword [xd_move_flag], 0
    je .advance
    mov eax, [xd_src_drive]
    call xd_use_drive
    jc .err
    mov eax, [ebp - 28]
    call fat_free_chain
    mov eax, [ebp - 20]
    mov edx, [ebp - 24]
    call dir_set_deleted
    jc .io
.advance:
    jmp .loop
.skip:
    add dword [ebp - 16], 32
    mov eax, [ebp - 16]
    cmp eax, [cluster_size]
    jb .loop
    mov eax, [ebp - 12]
    call fat_get
    jc .io
    mov [ebp - 12], eax
    mov dword [ebp - 16], 0
    jmp .loop
.done:
    dec dword [xd_depth]
    add esp, 64
    pop ebp
    clc
    ret
.self_err:
    mov esi, msg_copy_self
    call xd_set_err
    jmp .err
.depth_err:
    mov esi, msg_copy_depth
    call xd_set_err
    dec dword [xd_depth]
    add esp, 64
    pop ebp
    stc
    ret
.io:
    mov esi, msg_io_error
    call xd_set_err
.err:
    dec dword [xd_depth]
    add esp, 64
    pop ebp
    stc
    ret

xd_copy_item:                       ; copy xd_src_* to xd_dst_*
    pushad
    mov eax, [xd_src_drive]
    call xd_use_drive
    jc .exit_err
    mov eax, [xd_src_parent]
    mov esi, xd_src_name83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .not_found
    test byte [ENTRY_OUT + E_ATTR], 0x10
    jnz .is_dir

    mov eax, [ENTRY_OUT + E_CLUSTER]
    mov [xd_src_cluster], eax
    mov eax, [ENTRY_OUT + E_LBA]
    mov [xd_src_lba], eax
    mov eax, [ENTRY_OUT + E_OFF]
    mov [xd_src_off], eax
    mov eax, [xd_src_cluster]
    mov edx, [ENTRY_OUT + E_SIZE]
    mov ebx, [xd_dst_parent]
    mov esi, xd_dst_name83
    call xd_copy_file
    jc .exit_err
    jmp .maybe_move

.is_dir:
    mov eax, [ENTRY_OUT + E_CLUSTER]
    test eax, eax
    jz .root_op
    mov [xd_src_cluster], eax
    mov eax, [ENTRY_OUT + E_LBA]
    mov [xd_src_lba], eax
    mov eax, [ENTRY_OUT + E_OFF]
    mov [xd_src_off], eax

    mov eax, [xd_src_drive]
    cmp eax, [xd_dst_drive]
    jne .dir_go
    mov eax, [xd_src_drive]
    call xd_use_drive
    jc .exit_err
    mov eax, [xd_src_cluster]
    mov edx, [xd_dst_parent]
    call xd_is_within
    test eax, eax
    jnz .self_err
.dir_go:
    mov eax, [xd_dst_drive]
    call xd_use_drive
    jc .exit_err
    mov eax, [xd_dst_parent]
    mov esi, xd_dst_name83
    call xd_mkdir_open
    jc .exit_err
    mov [xd_dst_cluster], eax
    mov eax, [xd_src_cluster]
    mov edx, [xd_dst_cluster]
    call xd_copy_dir
    jc .exit_err

.maybe_move:
    cmp dword [xd_move_flag], 0
    je .ok
    mov eax, [xd_src_drive]
    call xd_use_drive
    jc .exit_err
    mov eax, [xd_src_cluster]
    call fat_free_chain
    mov eax, [xd_src_lba]
    mov edx, [xd_src_off]
    call dir_set_deleted
    jc .io_err
.ok:
    popad
    clc
    ret
.not_found:
    mov esi, msg_file_not_found
    call xd_set_err
    jmp .exit_err
.root_op:
    mov esi, msg_root_op
    call xd_set_err
    jmp .exit_err
.self_err:
    mov esi, msg_copy_self
    call xd_set_err
    jmp .exit_err
.io_err:
    mov esi, msg_io_error
    call xd_set_err
.exit_err:
    popad
    stc
    ret

xd_restore_ctx:
    pushad
    mov eax, [xd_orig_drive]
    call fat_mount_drive
    jc .out
    mov esi, xd_orig_path
    cmp byte [esi], 0
    jne .resolve
    mov byte [esi], '/'
    mov byte [esi + 1], 0
.resolve:
    mov edi, path_stack
    xor edx, edx
    call path_resolve
    jc .out
    mov [cur_dir_cluster], eax
    mov [path_depth], edx
    call rebuild_path
.out:
    popad
    ret

cmd_copy_path:
    mov dword [xd_move_flag], 0
    jmp cmd_xfer_common
cmd_move_path:
    mov dword [xd_move_flag], 1
cmd_xfer_common:
    pushad
    call require_fat32
    jc .done
    cmp dword [argc], 3
    jb .usage
    mov dword [xd_errmsg], 0
    mov dword [xd_depth], 0

    mov eax, [cur_drive]
    mov [xd_orig_drive], eax
    mov esi, cur_path
    mov edi, xd_orig_path
    mov ecx, 255
    call str_copy_n

    mov esi, [argv + 4]
    mov edi, xd_src_path
    call xd_parse_spec
    mov [xd_src_drive], eax
    mov esi, [argv + 8]
    mov edi, xd_dst_path
    call xd_parse_spec
    mov [xd_dst_drive], eax

    cmp dword [xd_src_drive], -1
    jne .src_drive_ok
    mov eax, [xd_orig_drive]
    mov [xd_src_drive], eax
.src_drive_ok:
    cmp dword [xd_dst_drive], -1
    jne .dst_drive_ok
    mov eax, [xd_orig_drive]
    mov [xd_dst_drive], eax
.dst_drive_ok:
    mov edi, xd_src_path
    call xd_abs_make
    mov edi, xd_dst_path
    call xd_abs_make

    mov eax, [xd_src_drive]
    cmp eax, DRIVE_COUNT
    jae .bad_drive
    cmp byte [drv_type + eax], DRV_TYPE_NONE
    je .bad_drive
    mov eax, [xd_dst_drive]
    cmp eax, DRIVE_COUNT
    jae .bad_drive
    cmp byte [drv_type + eax], DRV_TYPE_NONE
    je .bad_drive

    mov eax, [xd_src_drive]
    call xd_use_drive
    jc .finish_err
    mov edi, xd_src_path
    call xd_trim_slash
    mov esi, xd_src_path
    call split_path
    jc .src_path_err
    mov eax, [sp_parent]
    mov [xd_src_parent], eax
    mov esi, NAME83
    mov edi, xd_src_name83
    mov ecx, 11
    call memcpy
    mov eax, [xd_src_parent]
    mov esi, xd_src_name83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .not_found

    mov eax, [xd_dst_drive]
    call xd_use_drive
    jc .finish_err
    mov esi, xd_dst_path
    call xd_ends_slash
    test eax, eax
    jnz .dst_is_dir
    mov esi, xd_dst_path
    call split_path
    jc .dst_path_err
    mov eax, [sp_parent]
    mov [xd_tmp_parent], eax
    mov esi, NAME83
    mov edi, xd_tmp_name83
    mov ecx, 11
    call memcpy
    mov eax, [xd_tmp_parent]
    mov esi, xd_tmp_name83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .dst_new
    test byte [ENTRY_OUT + E_ATTR], 0x10
    jz .dst_new
    mov eax, [ENTRY_OUT + E_CLUSTER]
    test eax, eax
    jnz .dst_existing
    mov eax, [bs_root_cluster]
.dst_existing:
    mov [xd_dst_parent], eax
    mov esi, xd_src_name83
    mov edi, xd_dst_name83
    mov ecx, 11
    call memcpy
    jmp .dst_ready
.dst_new:
    mov eax, [xd_tmp_parent]
    mov [xd_dst_parent], eax
    mov esi, xd_tmp_name83
    mov edi, xd_dst_name83
    mov ecx, 11
    call memcpy
    jmp .dst_ready
.dst_is_dir:
    mov esi, xd_dst_path
    xor edi, edi
    xor edx, edx
    call path_resolve
    jc .dst_path_err
    mov [xd_dst_parent], eax
    mov esi, xd_src_name83
    mov edi, xd_dst_name83
    mov ecx, 11
    call memcpy
.dst_ready:
    mov eax, [xd_src_drive]
    cmp eax, [xd_dst_drive]
    jne .not_same
    mov eax, [xd_src_parent]
    cmp eax, [xd_dst_parent]
    jne .not_same
    mov esi, xd_src_name83
    mov edi, xd_dst_name83
    call name_eq
    test eax, eax
    jnz .same_err
.not_same:
    call xd_copy_item
    jc .finish_err
    jmp .finish

.finish_err:
.finish:
    call xd_restore_ctx
    mov esi, [xd_errmsg]
    test esi, esi
    jz .print_ok
    call print_string
    jmp .done
.print_ok:
    mov esi, msg_ok
    call print_string
.done:
    popad
    ret
.usage:
    cmp dword [xd_move_flag], 0
    jne .usage_move
    mov esi, msg_usage_cp
    jmp .usage_print
.usage_move:
    mov esi, msg_usage_move
.usage_print:
    call print_string
    popad
    ret
.bad_drive:
    mov esi, msg_drive_missing
    call xd_set_err
    jmp .finish
.src_path_err:
.dst_path_err:
    mov esi, msg_path_error
    call xd_set_err
    jmp .finish
.not_found:
    mov esi, msg_file_not_found
    call xd_set_err
    jmp .finish
.same_err:
    mov esi, msg_copy_same
    call xd_set_err
    jmp .finish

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

; -----------------------------------------------------------------------------
;  Small helpers
; -----------------------------------------------------------------------------

; DL=debug marker character; preserves every register and flag.
sp_dbg:
    pushfd
    pushad
    mov al, dl
    call print_char
    popad
    popfd
    ret

; ESI=start, EDX=end, EDI=dest (or 0), ECX=max chars
; -> ESI=next line, EAX=raw line length
sp_line_read:
    push ebx
    xor eax, eax
.copy:
    cmp esi, edx
    jae .eof
    mov bl, [esi]
    cmp bl, 13
    je .cr
    cmp bl, 10
    je .lf
    test edi, edi
    jz .nostore
    cmp eax, ecx
    jae .nostore
    mov [edi + eax], bl
.nostore:
    inc eax
    inc esi
    jmp .copy
.cr:
    inc esi
    cmp esi, edx
    jae .term
    cmp byte [esi], 10
    jne .term
    inc esi
    jmp .term
.lf:
    inc esi
.term:
.eof:
    test edi, edi
    jz .out
    mov ebx, eax
    cmp ebx, ecx
    jbe .nul
    mov ebx, ecx
.nul:
    mov byte [edi + ebx], 0
.out:
    pop ebx
    ret

; ESI=string -> CF=1 at end, else ESI at first non-space
sp_skip_ws:
.loop:
    mov al, [esi]
    cmp al, ' '
    je .next
    cmp al, 9
    je .next
    test al, al
    jz .end
    clc
    ret
.next:
    inc esi
    jmp .loop
.end:
    stc
    ret

; ESI=src, EDI=dst, ECX=max -> EAX=rest, EDX=length
sp_take_word:
    push ebx
    push esi
    xor edx, edx
.skip:
    mov al, [esi]
    cmp al, ' '
    je .skip1
    cmp al, 9
    je .skip1
    jmp .copy
.skip1:
    inc esi
    jmp .skip
.copy:
    mov al, [esi]
    test al, al
    jz .end
    cmp al, ' '
    je .end
    cmp al, 9
    je .end
    cmp edx, ecx
    jae .skipstore
    mov [edi + edx], al
.skipstore:
    inc edx
    inc esi
    jmp .copy
.end:
    mov ebx, edx
    cmp ebx, ecx
    jbe .nul
    mov ebx, ecx
.nul:
    mov byte [edi + ebx], 0
    mov edx, ebx
    mov eax, esi
    pop esi
    pop ebx
    ret

; ESI=src, EDI=dst, ECX=max; supports "quoted words"
; -> EAX=rest, EDX=length
sp_take_arg:
    push ebx
    push esi
    xor edx, edx
.skip:
    mov al, [esi]
    cmp al, ' '
    je .skip1
    cmp al, 9
    je .skip1
    jmp .start
.skip1:
    inc esi
    jmp .skip
.start:
    cmp al, '"'
    jne .plain
    inc esi
.quoted:
    mov al, [esi]
    test al, al
    jz .end
    cmp al, '"'
    je .close
    cmp edx, ecx
    jae .qskip
    mov [edi + edx], al
.qskip:
    inc edx
    inc esi
    jmp .quoted
.close:
    inc esi
    jmp .end
.plain:
.loop:
    mov al, [esi]
    test al, al
    jz .end
    cmp al, ' '
    je .end
    cmp al, 9
    je .end
    cmp edx, ecx
    jae .pskip
    mov [edi + edx], al
.pskip:
    inc edx
    inc esi
    jmp .loop
.end:
    mov ebx, edx
    cmp ebx, ecx
    jbe .nul
    mov ebx, ecx
.nul:
    mov byte [edi + ebx], 0
    mov edx, ebx
    mov eax, esi
    pop esi
    pop ebx
    ret

; EDI=string, strip trailing spaces/tabs
sp_trim_tail:
    push eax
    push edx
    push esi
    mov esi, edi
    xor eax, eax
.find:
    cmp byte [esi + eax], 0
    je .got
    inc eax
    jmp .find
.got:
.trim:
    test eax, eax
    jz .done
    mov dl, [esi + eax - 1]
    cmp dl, ' '
    je .cut
    cmp dl, 9
    je .cut
    jmp .done
.cut:
    dec eax
    mov byte [esi + eax], 0
    jmp .trim
.done:
    pop esi
    pop edx
    pop eax
    ret

; ESI=name -> EAX=value pointer or 0
sp_var_find:
    push ebx
    push ecx
    push edx
    push esi
    push edi
    mov ebx, [sp_state]
    test ebx, ebx
    jz .no
    mov ecx, [ebx + SPO_VARN]
    xor edx, edx
.loop:
    cmp edx, ecx
    jae .no
    mov eax, edx
    imul eax, SP_VAR_SIZE
    lea edi, [ebx + eax + SPO_VARS]
    call stricmp
    test eax, eax
    jnz .found
    inc edx
    jmp .loop
.found:
    mov eax, edx
    imul eax, SP_VAR_SIZE
    lea eax, [ebx + eax + SPO_VARS + SP_VAR_NAMELEN]
    jmp .out
.no:
    xor eax, eax
.out:
    pop edi
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

; ESI=name, EDI=value -> EAX=value pointer or 0
sp_var_set:
    push ebx
    push ecx
    push edx
    push esi
    push edi
    mov [sp_vs_name], esi
    mov [sp_vs_val], edi
    call sp_var_find
    test eax, eax
    jnz .have
    mov ebx, [sp_state]
    mov ecx, [ebx + SPO_VARN]
    cmp ecx, SP_VAR_MAX
    jae .full
    mov eax, ecx
    imul eax, SP_VAR_SIZE
    lea edi, [ebx + eax + SPO_VARS]
    mov esi, [sp_vs_name]
    mov ecx, SP_VAR_NAMELEN - 1
    call str_copy_n
    mov ebx, [sp_state]
    inc dword [ebx + SPO_VARN]
    mov eax, [ebx + SPO_VARN]
    dec eax
    imul eax, SP_VAR_SIZE
    lea eax, [ebx + eax + SPO_VARS + SP_VAR_NAMELEN]
.have:
    mov edi, eax
    mov esi, [sp_vs_val]
    mov ecx, SP_VAR_VALLEN - 1
    call str_copy_n
    mov eax, edi
    jmp .out
.full:
    xor eax, eax
.out:
    pop edi
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

; ESI=name, remove a variable if present
sp_var_unset:
    push eax
    push ebx
    push ecx
    push esi
    push edi
    call sp_var_find
    test eax, eax
    jz .done
    sub eax, SP_VAR_NAMELEN
    mov edi, eax
    mov ebx, [sp_state]
    mov ecx, [ebx + SPO_VARN]
    dec ecx
    mov eax, ecx
    imul eax, SP_VAR_SIZE
    lea esi, [ebx + eax + SPO_VARS]
    cmp esi, edi
    je .drop
    mov ecx, SP_VAR_SIZE
    call memcpy
.drop:
    mov ecx, [ebx + SPO_VARN]
    dec ecx
    mov [ebx + SPO_VARN], ecx
.done:
    pop edi
    pop esi
    pop ecx
    pop ebx
    pop eax
    ret

; ESI=name -> EAX=function body pointer or 0
sp_func_find:
    push ebx
    push ecx
    push edx
    push esi
    push edi
    mov ebx, [sp_state]
    mov ecx, [ebx + SPO_FUNCN]
    xor edx, edx
.loop:
    cmp edx, ecx
    jae .no
    mov eax, edx
    imul eax, SP_FUNC_ENTRY
    lea edi, [ebx + eax + SPO_FUNCS]
    call stricmp
    test eax, eax
    jnz .found
    inc edx
    jmp .loop
.found:
    mov eax, edx
    imul eax, SP_FUNC_ENTRY
    lea eax, [ebx + eax + SPO_FUNCS + 16]
    mov eax, [eax]
    jmp .out
.no:
    xor eax, eax
.out:
    pop edi
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

; ESI=string -> EAX=value, EDX=1 ok / 0 not a number
sp_parse_int:
    push ebx
    push ecx
    push edx
    push esi
    xor eax, eax
    xor ebx, ebx
    cmp byte [esi], '-'
    jne .plus
    mov ebx, 1
    inc esi
    jmp .digits
.plus:
    cmp byte [esi], '+'
    jne .digits
    inc esi
.digits:
    xor ecx, ecx
.loop:
    mov dl, [esi]
    cmp dl, '0'
    jb .end
    cmp dl, '9'
    ja .end
    imul eax, 10
    sub dl, '0'
    movzx edx, dl
    add eax, edx
    inc ecx
    inc esi
    jmp .loop
.end:
    test ecx, ecx
    jz .bad
    test ebx, ebx
    jz .ok
    neg eax
.ok:
    mov edx, 1
    jmp .out
.bad:
    xor edx, edx
.out:
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

; EAX=value, EDI=dest
sp_itoa:
    pushad
    mov ebx, edi
    test eax, eax
    jns .positive
    mov byte [ebx], '-'
    inc ebx
    neg eax
.positive:
    mov edi, sp_itoabuf + 15
    mov byte [edi], 0
    mov ebp, 10
.divide:
    xor edx, edx
    div ebp
    add dl, '0'
    dec edi
    mov [edi], dl
    test eax, eax
    jnz .divide
    mov esi, edi
    mov edi, ebx
.copy:
    mov al, [esi]
    test al, al
    jz .done
    mov [edi], al
    inc esi
    inc edi
    jmp .copy
.done:
    mov byte [edi], 0
    popad
    ret

; ESI=a, EDI=b -> EAX=-1/0/1
sp_str_cmp:
.loop:
    mov al, [esi]
    mov dl, [edi]
    cmp al, dl
    jb .less
    ja .greater
    test al, al
    jz .equal
    inc esi
    inc edi
    jmp .loop
.less:
    mov eax, -1
    ret
.greater:
    mov eax, 1
    ret
.equal:
    xor eax, eax
    ret

; ESI=string -> EAX=1 true / 0 false
sp_truth:
    push esi
    push edi
    cmp byte [esi], 0
    je .false
    mov edi, str_sp_zero
    call stricmp
    test eax, eax
    jnz .false
    mov edi, str_sp_false
    call stricmp
    test eax, eax
    jnz .false
    mov edi, str_sp_no
    call stricmp
    test eax, eax
    jnz .false
    mov eax, 1
    jmp .out
.false:
    xor eax, eax
.out:
    pop edi
    pop esi
    ret

; -----------------------------------------------------------------------------
;  Variable expansion ($name, ${name}, $1..$9, $$)
; -----------------------------------------------------------------------------
; ESI=src, EDI=dst, ECX=max chars
sp_expand:
    pushad
    xor ebx, ebx
.loop:
    mov al, [esi]
    test al, al
    jz .done
    cmp al, '$'
    je .dollar
.store:
    cmp ebx, ecx
    jae .store_skip
    mov [edi + ebx], al
.store_skip:
    inc ebx
    inc esi
    jmp .loop
.dollar:
    inc esi
    mov al, [esi]
    test al, al
    jz .literal_dollar
    cmp al, '$'
    je .escape_dollar
    cmp al, '{'
    je .braced
    mov ebp, sp_expname
    xor edx, edx
.name_loop:
    mov al, [esi]
    test al, al
    jz .name_done
    cmp al, 'A'
    jb .name_digit
    cmp al, 'Z'
    jbe .name_ok
    cmp al, 'a'
    jb .name_done
    cmp al, 'z'
    jbe .name_ok
    jmp .name_done
.name_digit:
    cmp al, '0'
    jb .name_us
    cmp al, '9'
    jbe .name_ok
.name_us:
    cmp al, '_'
    jne .name_done
.name_ok:
    cmp edx, 15
    jae .name_skip
    mov [ebp + edx], al
.name_skip:
    inc edx
    inc esi
    jmp .name_loop
.name_done:
    test edx, edx
    jz .literal_dollar
    mov eax, edx
    cmp eax, 15
    jbe .name_nul
    mov eax, 15
.name_nul:
    mov byte [ebp + eax], 0
    jmp .lookup
.literal_dollar:
    mov al, '$'
    jmp .store
.escape_dollar:
    inc esi
    mov al, '$'
    jmp .store
.braced:
    mov [sp_brace_src], esi
    inc esi
    mov ebp, sp_expname
    xor edx, edx
.brace_loop:
    mov al, [esi]
    test al, al
    jz .brace_unclosed
    cmp al, '}'
    je .brace_close
    cmp edx, 15
    jae .brace_skip
    mov [ebp + edx], al
.brace_skip:
    inc edx
    inc esi
    jmp .brace_loop
.brace_close:
    inc esi
    mov eax, edx
    cmp eax, 15
    jbe .brace_nul
    mov eax, 15
.brace_nul:
    mov byte [ebp + eax], 0
    jmp .lookup
.brace_unclosed:
    mov al, '$'
    cmp ebx, ecx
    jae .brace_skip_dollar
    mov [edi + ebx], al
.brace_skip_dollar:
    inc ebx
    mov esi, [sp_brace_src]
    jmp .loop
.lookup:
    mov [sp_exp_src], esi
    mov esi, sp_expname
    call sp_var_find
    test eax, eax
    jz .unknown
    mov esi, eax
.value_copy:
    mov al, [esi]
    test al, al
    jz .value_done
    cmp ebx, ecx
    jae .value_skip
    mov [edi + ebx], al
.value_skip:
    inc ebx
    inc esi
    jmp .value_copy
.value_done:
    mov esi, [sp_exp_src]
    jmp .loop
.unknown:
    mov al, '$'
    cmp ebx, ecx
    jae .unknown_1
    mov [edi + ebx], al
.unknown_1:
    inc ebx
    mov esi, sp_expname
.unknown_loop:
    mov al, [esi]
    test al, al
    jz .unknown_done
    cmp ebx, ecx
    jae .unknown_skip
    mov [edi + ebx], al
.unknown_skip:
    inc ebx
    inc esi
    jmp .unknown_loop
.unknown_done:
    mov esi, [sp_exp_src]
    jmp .loop
.done:
    mov eax, ebx
    cmp eax, ecx
    jbe .done_nul
    mov eax, ecx
.done_nul:
    mov byte [edi + eax], 0
    popad
    ret

; -----------------------------------------------------------------------------
;  Filesystem tests for conditions
; -----------------------------------------------------------------------------
; EAX = 0 EXISTS, 1 ISFILE, 2 ISDIR, 3 EMPTY ; ESI=path -> EAX=1/0
sp_fs_test:
    pushad
    mov [sp_fs_mode], eax
    mov [sp_fs_path], esi

    mov eax, [cur_drive]
    mov [xd_orig_drive], eax
    mov esi, cur_path
    mov edi, xd_orig_path
    mov ecx, 255
    call str_copy_n

    mov esi, [sp_fs_path]
    mov edi, xd_src_path
    call xd_parse_spec
    cmp eax, -1
    jne .drive_ok
    mov eax, [xd_orig_drive]
.drive_ok:
    mov [xd_src_drive], eax

    mov edi, xd_src_path
    call xd_abs_make

    mov eax, [xd_src_drive]
    call xd_use_drive
    jc .failed

    mov edi, xd_src_path
    call xd_trim_slash
    mov esi, xd_src_path
    cmp byte [esi], '/'
    jne .not_root
    cmp byte [esi + 1], 0
    jne .not_root

    mov eax, [sp_fs_mode]
    cmp eax, 1
    je .failed
    cmp eax, 3
    jne .success
    mov eax, [bs_root_cluster]
    call dir_is_empty
    test eax, eax
    jz .failed
    jmp .success

.not_root:
    mov esi, xd_src_path
    call split_path
    jc .failed
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .failed

    mov eax, [sp_fs_mode]
    test eax, eax
    jz .success
    cmp eax, 1
    je .want_file
    cmp eax, 2
    je .want_dir
    test byte [ENTRY_OUT + E_ATTR], 0x10
    jz .failed
    mov eax, [ENTRY_OUT + E_CLUSTER]
    test eax, eax
    jnz .empty_cluster
    mov eax, [bs_root_cluster]
.empty_cluster:
    call dir_is_empty
    test eax, eax
    jz .failed
    jmp .success
.want_file:
    test byte [ENTRY_OUT + E_ATTR], 0x10
    jnz .failed
    jmp .success
.want_dir:
    test byte [ENTRY_OUT + E_ATTR], 0x10
    jz .failed
    jmp .success
.success:
    mov dword [sp_fs_res], 1
    jmp .restore
.failed:
    mov dword [sp_fs_res], 0
.restore:
    call xd_restore_ctx
    popad
    mov eax, [sp_fs_res]
    ret

; -----------------------------------------------------------------------------
;  Condition evaluator
; -----------------------------------------------------------------------------
; ESI=condition -> EAX=1 true / 0 false
sp_eval_cond:
    push ebx
    push ecx
    push edx
    push esi
    push edi
.lead:
    mov al, [esi]
    cmp al, ' '
    je .lead_one
    cmp al, 9
    je .lead_one
    jmp .check_not
.lead_one:
    inc esi
    jmp .lead
.check_not:
    cmp byte [esi], '!'
    jne .parse
    cmp byte [esi + 1], '='
    je .parse
    inc esi
    call sp_eval_cond
    xor eax, 1
    jmp .out

.parse:
    mov edi, sp_cw1
    mov ecx, 255
    call sp_take_arg
    cmp byte [sp_cw1], 0
    je .false
    mov esi, eax
    call sp_skip_ws
    jc .one_word

    mov edi, sp_cw2
    mov ecx, 255
    call sp_take_arg
    mov esi, eax
    call sp_skip_ws
    jc .two_words

    mov edi, sp_cw3
    mov ecx, 255
    call sp_take_arg
    jmp .compare

.one_word:
    mov esi, sp_cw1
    mov edi, str_sp_exists
    call stricmp
    test eax, eax
    jnz .false
    mov esi, sp_cw1
    mov edi, str_sp_isdir
    call stricmp
    test eax, eax
    jnz .false
    mov esi, sp_cw1
    mov edi, str_sp_isfile
    call stricmp
    test eax, eax
    jnz .false
    mov esi, sp_cw1
    mov edi, str_sp_empty
    call stricmp
    test eax, eax
    jnz .false
    mov esi, sp_cw1
    mov edi, str_sp_not
    call stricmp
    test eax, eax
    jnz .false
    jmp .truth

.two_words:
    mov esi, sp_cw1
    mov edi, str_sp_not
    call stricmp
    test eax, eax
    jnz .two_not
    mov esi, sp_cw1
    mov edi, str_sp_exists
    call stricmp
    test eax, eax
    jnz .two_exists
    mov esi, sp_cw1
    mov edi, str_sp_isdir
    call stricmp
    test eax, eax
    jnz .two_isdir
    mov esi, sp_cw1
    mov edi, str_sp_isfile
    call stricmp
    test eax, eax
    jnz .two_isfile
    mov esi, sp_cw1
    mov edi, str_sp_empty
    call stricmp
    test eax, eax
    jnz .two_empty
    jmp .false

.two_not:
    mov esi, sp_cw2
    call sp_truth
    xor eax, 1
    jmp .out

.two_exists:
    xor eax, eax
    jmp .fs_two
.two_isdir:
    mov eax, 2
    jmp .fs_two
.two_isfile:
    mov eax, 1
    jmp .fs_two
.two_empty:
    mov eax, 3
.fs_two:
    mov esi, sp_cw2
    call sp_fs_test
    jmp .out

.compare:
    ; identify operator in sp_cw2 -> sp_cmpres 0..5
    mov esi, sp_cw2
    mov edi, str_sp_eq
    call stricmp
    test eax, eax
    jnz .op_eq
    mov esi, sp_cw2
    mov edi, str_sp_assign
    call stricmp
    test eax, eax
    jnz .op_eq
    mov esi, sp_cw2
    mov edi, str_sp_ne
    call stricmp
    test eax, eax
    jnz .op_ne
    mov esi, sp_cw2
    mov edi, str_sp_lt
    call stricmp
    test eax, eax
    jnz .op_lt
    mov esi, sp_cw2
    mov edi, str_sp_gt
    call stricmp
    test eax, eax
    jnz .op_gt
    mov esi, sp_cw2
    mov edi, str_sp_le
    call stricmp
    test eax, eax
    jnz .op_le
    mov esi, sp_cw2
    mov edi, str_sp_ge
    call stricmp
    test eax, eax
    jnz .op_ge
    jmp .false
.op_eq:
    mov eax, 0
    jmp .have_op
.op_ne:
    mov eax, 1
    jmp .have_op
.op_lt:
    mov eax, 2
    jmp .have_op
.op_gt:
    mov eax, 3
    jmp .have_op
.op_le:
    mov eax, 4
    jmp .have_op
.op_ge:
    mov eax, 5
.have_op:
    mov [sp_cmpres], eax

    mov esi, sp_cw1
    call sp_parse_int
    test edx, edx
    jz .str_cmp
    mov [sp_num1], eax
    mov esi, sp_cw3
    call sp_parse_int
    test edx, edx
    jz .str_cmp
    mov ecx, [sp_num1]
    cmp ecx, eax
    jl .num_less
    jg .num_greater
    xor eax, eax
    jmp .have_cmp
.num_less:
    mov eax, -1
    jmp .have_cmp
.num_greater:
    mov eax, 1
    jmp .have_cmp
.str_cmp:
    mov esi, sp_cw1
    mov edi, sp_cw3
    call sp_str_cmp
.have_cmp:
    mov edx, [sp_cmpres]
    test edx, edx
    jz .want_eq
    cmp edx, 1
    je .want_ne
    cmp edx, 2
    je .want_lt
    cmp edx, 3
    je .want_gt
    cmp edx, 4
    je .want_le
    cmp eax, 0
    jl .false
    jmp .true
.want_eq:
    test eax, eax
    jz .true
    jmp .false
.want_ne:
    test eax, eax
    jnz .true
    jmp .false
.want_lt:
    cmp eax, -1
    je .true
    jmp .false
.want_gt:
    cmp eax, 1
    je .true
    jmp .false
.want_le:
    cmp eax, 1
    jne .true
    jmp .false

.truth:
    mov esi, sp_cw1
    call sp_truth
    test eax, eax
    jz .false
.true:
    mov eax, 1
    jmp .out
.false:
    xor eax, eax
.out:
    pop edi
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

; -----------------------------------------------------------------------------
;  Line/token scanning for blocks, labels and function bodies
; -----------------------------------------------------------------------------

; ESI=cursor, EDX=end -> ESI=next line, EAX=1 if first token non-empty
sp_next_token:
    push ebx
    push ecx
    push edx
    push edi
    mov edi, sp_scanbuf
    mov ecx, 255
    call sp_line_read
    mov ebx, esi
    mov esi, sp_scanbuf
    mov edi, sp_tok_buf
    mov ecx, 23
    call sp_take_word
    mov esi, ebx
    xor eax, eax
    cmp byte [sp_tok_buf], 0
    je .out
    mov eax, 1
.out:
    pop edi
    pop edx
    pop ecx
    pop ebx
    ret

; ESI=cursor -> ESI after matching ELSE/ENDIF (or EOF)
sp_scan_else:
    push ebx
    xor ebx, ebx
.loop:
    cmp esi, edx
    jae .done
    call sp_next_token
    test eax, eax
    jz .loop
    mov [sp_scan_cursor], esi
    mov esi, sp_tok_buf
    mov edi, str_sp_if
    call stricmp
    test eax, eax
    jnz .is_if
    mov esi, sp_tok_buf
    mov edi, str_sp_endif
    call stricmp
    test eax, eax
    jnz .is_endif
    mov esi, sp_tok_buf
    mov edi, str_sp_fi
    call stricmp
    test eax, eax
    jnz .is_endif
    mov esi, sp_tok_buf
    mov edi, str_sp_else
    call stricmp
    test eax, eax
    jnz .is_else
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_if:
    inc ebx
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_endif:
    test ebx, ebx
    jz .found
    dec ebx
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_else:
    test ebx, ebx
    jz .found
    mov esi, [sp_scan_cursor]
    jmp .loop
.found:
    mov esi, [sp_scan_cursor]
.done:
    pop ebx
    ret

; ESI=cursor -> ESI after matching ENDIF (or EOF)
sp_scan_endif:
    push ebx
    xor ebx, ebx
.loop:
    cmp esi, edx
    jae .done
    call sp_next_token
    test eax, eax
    jz .loop
    mov [sp_scan_cursor], esi
    mov esi, sp_tok_buf
    mov edi, str_sp_if
    call stricmp
    test eax, eax
    jnz .is_if
    mov esi, sp_tok_buf
    mov edi, str_sp_endif
    call stricmp
    test eax, eax
    jnz .is_endif
    mov esi, sp_tok_buf
    mov edi, str_sp_fi
    call stricmp
    test eax, eax
    jnz .is_endif
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_if:
    inc ebx
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_endif:
    test ebx, ebx
    jz .found
    dec ebx
    mov esi, [sp_scan_cursor]
    jmp .loop
.found:
    mov esi, [sp_scan_cursor]
.done:
    pop ebx
    ret

; ESI=cursor -> ESI after matching ENDWHILE (or EOF)
sp_scan_endwhile:
    push ebx
    xor ebx, ebx
.loop:
    cmp esi, edx
    jae .done
    call sp_next_token
    test eax, eax
    jz .loop
    mov [sp_scan_cursor], esi
    mov esi, sp_tok_buf
    mov edi, str_sp_while
    call stricmp
    test eax, eax
    jnz .is_while
    mov esi, sp_tok_buf
    mov edi, str_sp_endwhile
    call stricmp
    test eax, eax
    jnz .is_end
    mov esi, sp_tok_buf
    mov edi, str_sp_endw
    call stricmp
    test eax, eax
    jnz .is_end
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_while:
    inc ebx
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_end:
    test ebx, ebx
    jz .found
    dec ebx
    mov esi, [sp_scan_cursor]
    jmp .loop
.found:
    mov esi, [sp_scan_cursor]
.done:
    pop ebx
    ret

; ESI=cursor -> ESI after matching ENDFUNC (or EOF); assumes depth 1
sp_skip_endfunc:
    push ebx
    mov ebx, 1
.loop:
    cmp esi, edx
    jae .done
    call sp_next_token
    test eax, eax
    jz .loop
    mov [sp_scan_cursor], esi
    mov esi, sp_tok_buf
    mov edi, str_sp_func
    call stricmp
    test eax, eax
    jnz .is_func
    mov esi, sp_tok_buf
    mov edi, str_sp_endfunc
    call stricmp
    test eax, eax
    jnz .is_end
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_func:
    inc ebx
    mov esi, [sp_scan_cursor]
    jmp .loop
.is_end:
    dec ebx
    jz .found
    mov esi, [sp_scan_cursor]
    jmp .loop
.found:
    mov esi, [sp_scan_cursor]
.done:
    pop ebx
    ret

; EDI=label name -> EAX=1 and ESI after label line, or EAX=0
sp_find_label:
    push ebx
    push ecx
    push edx
    push esi
    push edi
    mov [sp_label_target], edi
    mov esi, [sp_buf_start]
    mov edx, [sp_buf_end]
.loop:
    mov edx, [sp_buf_end]
    cmp esi, edx
    jae .not_found
    mov edi, sp_scanbuf
    mov ecx, 255
    call sp_line_read
    mov ebx, esi
    mov esi, sp_scanbuf
    call sp_skip_ws
    jc .next
    cmp byte [esi], ':'
    jne .next
    inc esi
    call sp_skip_ws
    mov edi, sp_tok_buf
    mov ecx, 31
    call sp_take_word
    test edx, edx
    jz .next
    mov esi, sp_tok_buf
    mov edi, [sp_label_target]
    call stricmp
    test eax, eax
    jz .next
    mov esi, ebx
    mov eax, 1
    jmp .out
.next:
    mov esi, ebx
    jmp .loop
.not_found:
    xor eax, eax
.out:
    pop edi
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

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

; ---- strings for the cross-drive commands ---------------------------------
init_sp_path        db '/INIT.SP', 0
msg_usage_move      db 'Usage: MOVE source destination', 10, 0
msg_copy_same       db 'Source and destination are the same.', 10, 0
msg_copy_self       db 'Cannot copy a directory into itself.', 10, 0
msg_copy_depth      db 'Directory nesting is too deep.', 10, 0
autoexec_sp_path    db '/AUTOEXEC.SP', 0
msg_log_autoexec    db 'autoexec.sp start', 0
msg_log_autoexec_skip db 'autoexec.sp skipped (init disabled)', 0