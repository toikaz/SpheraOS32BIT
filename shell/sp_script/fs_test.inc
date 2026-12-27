; SPDX-License-Identifier: Proprietary
; shell/sp_script/fs_test.inc - SP filesystem condition tests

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

