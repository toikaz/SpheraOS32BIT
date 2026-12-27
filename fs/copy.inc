; SPDX-License-Identifier: Proprietary
; fs/copy.inc - Cross-drive copy / move

; =============================================================================
;  Cross-drive copy / move
;
;  The FAT32 layer always operates on the currently mounted drive, so these
;  helpers mount the source or destination drive as needed.  Every operation
;  works on directory clusters, which stay valid across a remount.  The
;  original drive and working directory are restored when the command ends.
; =============================================================================
xd_orig_drive       dd 0
xd_orig_part        dd -1
xd_orig_path        times 256 db 0
xd_src_drive        dd 0
xd_src_part         dd -1
xd_dst_drive        dd 0
xd_dst_part         dd -1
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
xdf_cur_clus        dd 0
xdf_rem             dd 0
xdf_chunk           dd 0

xd_set_err:                         ; ESI = message
    mov [xd_errmsg], esi
    stc
    ret

xd_use_drive:                       ; EAX = drive, EDX = part (-1 or 0..3) -> CF on error
    cmp eax, DRIVE_COUNT
    jae .bad
    cmp byte [drv_type + eax], DRV_TYPE_NONE
    je .bad
    cmp eax, [cur_drive]
    jne .mount
    push ecx
    movsx ecx, byte [drv_part_idx + eax]
    cmp ecx, edx
    pop ecx
    jne .mount
    cmp byte [fat_mounted], 1
    je .ok
.mount:
    call fat_mount_drive_part
    jc .bad
.ok:
    clc
    ret
.bad:
    mov esi, msg_drive_missing
    call xd_set_err
    ret

xd_parse_spec:                      ; ESI=input, EDI=out -> EAX=drive/-1, EDX=part/-1
    push ebx
    push ecx
    push ebp
    push esi
    push edi
    mov ebx, -1
    mov ebp, -1                     ; partition index (-1 = auto/whole)
    xor ecx, ecx
    mov al, [esi]
    mov dl, al
    or dl, 0x20
    cmp dl, 'a'
    jb .no_prefix
    cmp dl, 'z'
    ja .no_prefix
    sub dl, 'a'
    movzx eax, dl
    cmp eax, DRIVE_COUNT
    jae .no_prefix
    cmp byte [esi + 1], ':'
    je .pfx_drv_only
    ; Check X0: .. X3:
    mov dl, [esi + 1]
    cmp dl, '0'
    jb .no_prefix
    cmp dl, '3'
    ja .no_prefix
    cmp byte [esi + 2], ':'
    jne .no_prefix
    mov ebx, eax
    sub dl, '0'
    movzx ebp, dl
    add esi, 3
    jmp .pfx_after
.pfx_drv_only:
    mov ebx, eax
    add esi, 2
.pfx_after:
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
    mov edx, ebp
    pop edi
    pop esi
    pop ebp
    pop ecx
    pop ebx
    ret
.finish:
    mov byte [edi], 0
    mov eax, ebx
    mov edx, ebp
    pop edi
    pop esi
    pop ebp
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

xd_copy_file:                       ; EAX=cluster, EDX=size, EBX=parent, ESI=name83 (streaming, no COPY_MAX limit)
    pushad
    mov [xdf_src], eax
    mov [xdf_size], edx
    mov [xdf_parent], ebx
    mov [xdf_name], esi
    mov [xdf_cur_clus], eax
    mov [xdf_rem], edx

    ; Create / truncate destination file first
    mov eax, [xd_dst_drive]
    mov edx, [xd_dst_part]
    call xd_use_drive
    jc .err
    mov eax, [xdf_parent]
    mov esi, [xdf_name]
    xor edx, edx
    call fw_open
    jc .cannot
    call fw_close

    cmp dword [xdf_rem], 0
    je .done_ok

.stream_loop:
    cmp dword [xdf_rem], 0
    je .done_ok

    ; Switch to source drive/partition and fill COPY_BUF up to COPY_MAX
    mov eax, [xd_src_drive]
    mov edx, [xd_src_part]
    call xd_use_drive
    jc .err
    mov dword [xdf_chunk], 0

.fill_loop:
    cmp dword [xdf_rem], 0
    je .fill_done
    mov eax, [xdf_chunk]
    add eax, [cluster_size]
    cmp eax, COPY_MAX
    ja .fill_done

    mov eax, [xdf_cur_clus]
    cmp eax, 2
    jb .io
    cmp eax, [max_cluster]
    ja .io
    cmp eax, 0x0FFFFFF8
    jae .io
    mov edi, CLUSTER_BUF
    call read_cluster
    jc .io

    mov ecx, [cluster_size]
    cmp ecx, [xdf_rem]
    jbe .len_ok
    mov ecx, [xdf_rem]
.len_ok:
    mov esi, CLUSTER_BUF
    mov edi, COPY_BUF
    add edi, [xdf_chunk]
    call memcpy
    add [xdf_chunk], ecx
    sub [xdf_rem], ecx

    cmp dword [xdf_rem], 0
    je .fill_done
    mov eax, [xdf_cur_clus]
    call fat_get
    jc .io
    mov [xdf_cur_clus], eax
    jmp .fill_loop

.fill_done:
    cmp dword [xdf_chunk], 0
    je .io

    ; Switch to destination drive/partition and append chunk
    mov eax, [xd_dst_drive]
    mov edx, [xd_dst_part]
    call xd_use_drive
    jc .err
    mov eax, [xdf_parent]
    mov esi, [xdf_name]
    mov edx, 1                      ; append mode
    call fw_open
    jc .cannot
    mov ecx, [xdf_chunk]
    mov esi, COPY_BUF
    call fw_write
    jc .write_fail
    call fw_close
    jmp .stream_loop

.done_ok:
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
    mov eax, [xd_src_part]
    cmp eax, [xd_dst_part]
    jne .dir_ok
    mov eax, [ebp - 28]
    mov edx, [ebp - 8]
    call xd_is_within
    test eax, eax
    jnz .self_err
.dir_ok:
    mov eax, [xd_dst_drive]
    mov edx, [xd_dst_part]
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
    mov edx, [xd_src_part]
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
    mov edx, [xd_src_part]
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
    mov edx, [xd_src_part]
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
    mov edx, [xd_src_part]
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
    mov eax, [xd_src_part]
    cmp eax, [xd_dst_part]
    jne .dir_go
    mov eax, [xd_src_drive]
    mov edx, [xd_src_part]
    call xd_use_drive
    jc .exit_err
    mov eax, [xd_src_cluster]
    mov edx, [xd_dst_parent]
    call xd_is_within
    test eax, eax
    jnz .self_err
.dir_go:
    mov eax, [xd_dst_drive]
    mov edx, [xd_dst_part]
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
    mov edx, [xd_src_part]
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
    mov edx, [xd_orig_part]
    call fat_mount_drive_part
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
    movsx edx, byte [drv_part_idx + eax]
    mov [xd_orig_part], edx
    mov esi, cur_path
    mov edi, xd_orig_path
    mov ecx, 255
    call str_copy_n

    mov esi, [argv + 4]
    mov edi, xd_src_path
    call xd_parse_spec
    mov [xd_src_drive], eax
    mov [xd_src_part], edx
    mov esi, [argv + 8]
    mov edi, xd_dst_path
    call xd_parse_spec
    mov [xd_dst_drive], eax
    mov [xd_dst_part], edx

    cmp dword [xd_src_drive], -1
    jne .src_drive_ok
    mov eax, [xd_orig_drive]
    mov [xd_src_drive], eax
    mov eax, [xd_orig_part]
    mov [xd_src_part], eax
.src_drive_ok:
    cmp dword [xd_dst_drive], -1
    jne .dst_drive_ok
    mov eax, [xd_orig_drive]
    mov [xd_dst_drive], eax
    mov eax, [xd_orig_part]
    mov [xd_dst_part], eax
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
    mov edx, [xd_src_part]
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
    mov edx, [xd_dst_part]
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
    mov eax, [xd_src_part]
    cmp eax, [xd_dst_part]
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

