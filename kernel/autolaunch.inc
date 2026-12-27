; SPDX-License-Identifier: Proprietary
; kernel/autolaunch.inc - /SPH autolaunch & .sph runner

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
    ; Save active drive & partition across .sph execution
    mov eax, [cur_drive]
    movsx edx, byte [drv_part_idx + eax]
    mov ebx, [drv_part_lba + eax*4]
    push ebx
    push edx
    push eax
    call prog_execute
    call vga_leave_graphics
    ; Restore active drive & partition if changed by the .sph program
    pop eax                         ; saved cur_drive
    pop edx                         ; saved drv_part_idx (-1 or 0..3)
    pop ebx                         ; saved drv_part_lba
    cmp eax, [cur_drive]
    jne .restore_part
    movsx ecx, byte [drv_part_idx + eax]
    cmp ecx, edx
    jne .restore_part
    cmp ebx, [drv_part_lba + eax*4]
    je .part_ok
.restore_part:
    call fat_mount_drive_part
.part_ok:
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

