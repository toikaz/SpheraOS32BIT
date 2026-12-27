; SPDX-License-Identifier: Proprietary
; security/auth.inc - Users & authentication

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

