; SPDX-License-Identifier: Proprietary
; fs/fat32/write.inc - FAT32 write support

; =============================================================================
;  FAT32 write support
; =============================================================================
dir_alloc_slot:
    pushad
    mov [da_cluster], eax
    xor ebp, ebp
.cluster:
    inc ebp
    cmp ebp, 100000
    ja .fail
    mov eax, [da_cluster]
    cmp eax, 2
    jb .fail
    cmp eax, [max_cluster]
    ja .fail
    cmp eax, 0x0FFFFFF8
    jae .fail
    mov edi, CLUSTER_BUF
    call read_cluster
    jc .fail
    xor ebx, ebx
.scan:
    cmp ebx, [cluster_size]
    jae .next
    mov al, [CLUSTER_BUF+ebx]
    cmp al, 0x00
    je .found
    cmp al, 0xE5
    je .found
    add ebx, 32
    jmp .scan
.next:
    mov eax, [da_cluster]
    call fat_get
    jc .fail
    mov edx, eax
    cmp edx, 2
    jb .extend
    cmp edx, [max_cluster]
    ja .extend
    cmp edx, 0x0FFFFFF8
    jae .extend
    mov [da_cluster], edx
    jmp .cluster
.extend:
    call fat_alloc
    jc .fail
    mov [da_new], eax
    mov eax, [da_cluster]
    mov edx, [da_new]
    call fat_set
    jc .fail
    mov eax, [da_new]
    call cluster_to_lba
    mov [slot_lba], eax
    mov dword [slot_off], 0
    jmp .ok
.found:
    mov eax, [da_cluster]
    call cluster_to_lba
    mov edx, ebx
    shr edx, 9
    add eax, edx
    mov [slot_lba], eax
    mov eax, ebx
    and eax, 511
    mov [slot_off], eax
.ok:
    popad
    mov eax, [slot_lba]
    mov edx, [slot_off]
    clc
    ret
.fail:
    popad
    stc
    ret

dos_datetime:
    pushad
    call rtc_read
    movzx eax, word [rtc_year]
    sub eax, 1980
    shl eax, 9
    movzx edx, byte [rtc_month]
    shl edx, 5
    or eax, edx
    movzx edx, byte [rtc_day]
    or eax, edx
    mov [dos_date], ax
    movzx eax, byte [rtc_hour]
    shl eax, 11
    movzx edx, byte [rtc_min]
    shl edx, 5
    or eax, edx
    movzx edx, byte [rtc_sec]
    shr edx, 1
    or eax, edx
    mov [dos_time], ax
    popad
    ret

fill_entry:
    pushad
    mov [fe_name], esi
    mov [fe_attr], edx
    mov [fe_cluster], ebx
    mov [fe_size], ecx
    mov edi, new_entry
    xor eax, eax
    mov ecx, 32
    rep stosb
    mov esi, [fe_name]
    mov edi, new_entry
    mov ecx, 11
    rep movsb
    mov eax, [fe_attr]
    mov [new_entry+11], al
    call dos_datetime
    mov ax, [dos_time]
    mov [new_entry+22], ax
    mov [new_entry+14], ax
    mov ax, [dos_date]
    mov [new_entry+24], ax
    mov [new_entry+16], ax
    mov [new_entry+18], ax
    mov eax, [fe_cluster]
    mov edx, eax
    shr edx, 16
    mov [new_entry+20], dx
    mov [new_entry+26], ax
    mov eax, [fe_size]
    mov [new_entry+28], eax
    popad
    ret

dir_update_entry:
    pushad
    mov [ue_lba], eax
    mov [ue_off], edx
    mov [ue_src], esi
    mov edi, SECTOR_BUF
    call ata_read_sector
    jc .fail
    mov edi, SECTOR_BUF
    add edi, [ue_off]
    mov esi, [ue_src]
    mov ecx, 32
    call memcpy
    mov eax, [ue_lba]
    mov edi, SECTOR_BUF
    call ata_write_sector
    jc .fail
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

dir_set_deleted:
    pushad
    mov [ue_lba], eax
    mov [ue_off], edx
    mov edi, SECTOR_BUF
    call ata_read_sector
    jc .fail
    mov edi, SECTOR_BUF
    add edi, [ue_off]
    mov byte [edi], 0xE5
    mov eax, [ue_lba]
    mov edi, SECTOR_BUF
    call ata_write_sector
    jc .fail
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

dir_rename:
    pushad
    mov [ue_lba], eax
    mov [ue_off], edx
    mov [ue_src], esi
    mov edi, SECTOR_BUF
    call ata_read_sector
    jc .fail
    mov edi, SECTOR_BUF
    add edi, [ue_off]
    mov esi, [ue_src]
    mov ecx, 11
    call memcpy
    mov eax, [ue_lba]
    mov edi, SECTOR_BUF
    call ata_write_sector
    jc .fail
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

dir_update_cluster_size:
    pushad
    mov [ucs_lba], eax
    mov [ucs_off], edx
    mov [ucs_cluster], ebx
    mov [ucs_size], ecx
    mov edi, SECTOR_BUF
    call ata_read_sector
    jc .fail
    mov edi, SECTOR_BUF
    add edi, [ucs_off]
    mov eax, [ucs_cluster]
    mov edx, eax
    shr edx, 16
    mov [edi+20], dx
    mov [edi+26], ax
    mov eax, [ucs_size]
    mov [edi+28], eax
    mov eax, [ucs_lba]
    mov edi, SECTOR_BUF
    call ata_write_sector
    jc .fail
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

dir_add_entry:
    pushad
    mov [ae_parent], eax
    mov [ae_name], esi
    mov [ae_attr], edx
    mov [ae_cluster], ebx
    mov [ae_size], ecx
    mov eax, [ae_parent]
    call dir_alloc_slot
    jc .fail
    mov [ae_lba], eax
    mov [ae_off], edx
    mov esi, [ae_name]
    mov edx, [ae_attr]
    mov ebx, [ae_cluster]
    mov ecx, [ae_size]
    call fill_entry
    mov eax, [ae_lba]
    mov edx, [ae_off]
    mov esi, new_entry
    call dir_update_entry
    jc .fail
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

fw_open:
    pushad
    mov [fo_parent], eax
    mov [fo_name], esi
    mov [fo_append], edx
    mov eax, [fo_parent]
    mov esi, [fo_name]
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .create

    test byte [ENTRY_OUT+E_ATTR], 0x10
    jnz .fail
    mov eax, [ENTRY_OUT+E_LBA]
    mov [fw_dir_lba], eax
    mov eax, [ENTRY_OUT+E_OFF]
    mov [fw_dir_off], eax
    mov eax, [ENTRY_OUT+E_CLUSTER]
    mov [fw_first], eax
    mov eax, [ENTRY_OUT+E_SIZE]
    mov [fw_bytes], eax
    cmp dword [fo_append], 0
    jne .append

    mov eax, [fw_first]
    call fat_free_chain
    mov dword [fw_first], 0
    mov dword [fw_cur], 0
    mov dword [fw_bytes], 0
    mov eax, [fw_dir_lba]
    mov edx, [fw_dir_off]
    xor ebx, ebx
    xor ecx, ecx
    call dir_update_cluster_size
    jc .fail
    jmp .ok

.append:
    cmp dword [fw_bytes], 0
    je .append_empty
    cmp dword [fw_first], 0
    je .append_empty
    mov eax, [fw_first]
    mov [fw_cur], eax
    xor ebp, ebp
.walk:
    inc ebp
    cmp ebp, 100000
    ja .fail
    mov eax, [fw_cur]
    call fat_get
    jc .fail
    cmp eax, 0x0FFFFFF8
    jae .ok
    cmp eax, 2
    jb .fail
    cmp eax, [max_cluster]
    ja .fail
    mov [fw_cur], eax
    jmp .walk
.append_empty:
    mov dword [fw_first], 0
    mov dword [fw_cur], 0
    mov dword [fw_bytes], 0
    jmp .ok

.create:
    mov eax, [fo_parent]
    call dir_alloc_slot
    jc .fail
    mov [fw_dir_lba], eax
    mov [fw_dir_off], edx
    mov dword [fw_first], 0
    mov dword [fw_cur], 0
    mov dword [fw_bytes], 0
    mov esi, [fo_name]
    mov edx, 0x20
    xor ebx, ebx
    xor ecx, ecx
    call fill_entry
    mov eax, [fw_dir_lba]
    mov edx, [fw_dir_off]
    mov esi, new_entry
    call dir_update_entry
    jc .fail
.ok:
    mov byte [fw_active], 1
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

fw_write:
    pushad
    mov [fw_len], ecx
    mov [fw_src], esi
.loop:
    cmp dword [fw_len], 0
    je .done

    mov eax, [fw_bytes]
    xor edx, edx
    div dword [cluster_size]
    mov ebp, edx

    cmp dword [fw_first], 0
    jne .have_first
    call fat_alloc
    jc .fail
    mov [fw_first], eax
    mov [fw_cur], eax
    jmp .have_cluster
.have_first:
    test ebp, ebp
    jnz .have_cluster
    call fat_alloc
    jc .fail
    mov [fw_new], eax
    mov eax, [fw_cur]
    mov edx, [fw_new]
    call fat_set
    jc .fail
    mov eax, [fw_new]
    mov [fw_cur], eax

.have_cluster:
    mov eax, [fw_cur]
    call cluster_to_lba
    mov edx, ebp
    shr edx, 9
    add eax, edx
    mov [fw_lba], eax
    mov eax, ebp
    and eax, 511
    mov [fw_offsec], eax
    mov ecx, 512
    sub ecx, eax
    cmp ecx, [fw_len]
    jbe .len_ok
    mov ecx, [fw_len]
.len_ok:
    mov [fw_n], ecx

    mov eax, [fw_lba]
    mov edi, SECTOR_BUF
    call ata_read_sector
    jc .fail
    mov esi, [fw_src]
    mov edi, SECTOR_BUF
    add edi, [fw_offsec]
    mov ecx, [fw_n]
    call memcpy
    mov eax, [fw_lba]
    mov edi, SECTOR_BUF
    call ata_write_sector
    jc .fail

    mov eax, [fw_n]
    add dword [fw_src], eax
    sub dword [fw_len], eax
    add dword [fw_bytes], eax
    jmp .loop
.done:
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

fw_close:
    pushad
    mov ebx, [fw_first]
    cmp dword [fw_bytes], 0
    jne .size_ok
    xor ebx, ebx
.size_ok:
    mov ecx, [fw_bytes]
    mov eax, [fw_dir_lba]
    mov edx, [fw_dir_off]
    call dir_update_cluster_size
    mov byte [fw_active], 0
    popad
    ret

dir_is_empty:
    pushad
    mov [die_cluster], eax
    xor ebp, ebp
.cluster:
    inc ebp
    cmp ebp, 100000
    ja .not_empty
    mov eax, [die_cluster]
    cmp eax, 2
    jb .empty
    cmp eax, [max_cluster]
    ja .empty
    cmp eax, 0x0FFFFFF8
    jae .empty
    mov edi, CLUSTER_BUF
    call read_cluster
    jc .not_empty
    xor ebx, ebx
.scan:
    cmp ebx, [cluster_size]
    jae .next
    mov esi, CLUSTER_BUF
    add esi, ebx
    cmp byte [esi], 0
    je .empty
    cmp byte [esi], 0xE5
    je .skip
    cmp byte [esi+11], 0x0F
    je .skip
    test byte [esi+11], 0x08
    jnz .skip
    cmp byte [esi], '.'
    je .skip
    jmp .not_empty
.skip:
    add ebx, 32
    jmp .scan
.next:
    mov eax, [die_cluster]
    call fat_get
    jc .not_empty
    mov [die_cluster], eax
    jmp .cluster
.empty:
    popad
    mov eax, 1
    ret
.not_empty:
    popad
    xor eax, eax
    ret

is_ancestor:
    pushad
    mov [anc_target], eax
    mov ebx, [cur_dir_cluster]
    xor ebp, ebp
.loop:
    inc ebp
    cmp ebp, 1000
    ja .no
    cmp ebx, [anc_target]
    je .yes
    cmp ebx, [bs_root_cluster]
    je .no
    mov eax, ebx
    mov esi, dotdot_name83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .no
    mov ebx, [ENTRY_OUT+E_CLUSTER]
    test ebx, ebx
    jnz .loop
    mov ebx, [bs_root_cluster]
    jmp .loop
.yes:
    popad
    mov eax, 1
    ret
.no:
    popad
    xor eax, eax
    ret

read_file_to_buf:
    pushad
    mov [rf_cluster], eax
    mov [rf_size], edx
    mov [rf_dest], edi
    xor ebp, ebp
.loop:
    cmp ebp, [rf_size]
    jae .done
    mov eax, [rf_cluster]
    cmp eax, 2
    jb .done
    cmp eax, [max_cluster]
    ja .done
    cmp eax, 0x0FFFFFF8
    jae .done
    mov edi, CLUSTER_BUF
    call read_cluster
    jc .done
    mov ecx, [cluster_size]
    mov eax, [rf_size]
    sub eax, ebp
    cmp ecx, eax
    jbe .len_ok
    mov ecx, eax
.len_ok:
    mov esi, CLUSTER_BUF
    mov edi, [rf_dest]
    add edi, ebp
    call memcpy
    add ebp, ecx
    mov eax, [rf_cluster]
    call fat_get
    jc .done
    mov [rf_cluster], eax
    jmp .loop
.done:
    mov [rf_copied], ebp
    popad
    mov eax, [rf_copied]
    ret

cmd_write:
    mov dword [write_append], 0
    jmp write_common

cmd_append:
    mov dword [write_append], 1
    jmp write_common

write_common:
    call require_fat32
    jc .done
    cmp dword [argc], 2
    jb .usage
    mov esi, [argv+4]
    call split_path
    jc .path_err

    mov edi, TEXT_BUF
    xor ebx, ebx
    mov ecx, 2
.join:
    cmp ecx, [argc]
    jae .joined
    cmp ecx, 2
    je .no_space
    cmp ebx, 4000
    jae .too_long
    mov byte [edi+ebx], ' '
    inc ebx
.no_space:
    mov esi, [argv+ecx*4]
.copy:
    lodsb
    test al, al
    jz .next_arg
    cmp ebx, 4000
    jae .too_long
    mov [edi+ebx], al
    inc ebx
    jmp .copy
.next_arg:
    inc ecx
    jmp .join
.joined:
    test ebx, ebx
    jz .no_newline
    cmp ebx, 4000
    jae .too_long
    mov byte [edi+ebx], 13
    inc ebx
    mov byte [edi+ebx], 10
    inc ebx
.no_newline:
    mov [write_len], ebx

    mov eax, [sp_parent]
    mov esi, NAME83
    mov edx, [write_append]
    call fw_open
    jc .cannot
    mov ecx, [write_len]
    test ecx, ecx
    jz .close
    mov esi, TEXT_BUF
    call fw_write
    jc .io_err
.close:
    call fw_close
    mov esi, msg_ok
    call print_string
    ret
.usage:
    mov esi, msg_usage_write
    call print_string
    ret
.path_err:
    mov esi, msg_path_error
    call print_string
    ret
.cannot:
    mov esi, msg_cannot_create
    call print_string
    ret
.io_err:
    mov esi, msg_io_error
    call print_string
    ret
.too_long:
    mov esi, msg_text_long
.done:
    call print_string
    ret

cmd_touch:
    call require_fat32
    jc .done
    cmp dword [argc], 2
    jb .usage
    mov esi, [argv+4]
    call split_path
    jc .path_err
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edx, 1
    call fw_open
    jc .cannot
    call fw_close
    mov esi, msg_ok
    call print_string
    ret
.usage:
    mov esi, msg_usage_touch
    call print_string
    ret
.path_err:
    mov esi, msg_path_error
    call print_string
    ret
.cannot:
    mov esi, msg_cannot_create
.done:
    call print_string
    ret

cmd_mkdir:
    call require_fat32
    jc .done
    cmp dword [argc], 2
    jb .usage
    mov esi, [argv+4]
    call split_path
    jc .path_err
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jnz .exists
    call fat_alloc
    jc .no_space
    mov [new_dir_cluster], eax
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edx, 0x10
    mov ebx, [new_dir_cluster]
    xor ecx, ecx
    call dir_add_entry
    jc .failed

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
    jc .failed

    mov esi, dotdot_name83
    mov edx, 0x10
    mov ebx, [sp_parent]
    cmp ebx, [bs_root_cluster]
    jne .dotdot_parent
    xor ebx, ebx
.dotdot_parent:
    xor ecx, ecx
    call fill_entry
    mov eax, [dot_lba]
    mov edx, 32
    mov esi, new_entry
    call dir_update_entry
    jc .failed

    mov esi, msg_ok
    call print_string
    ret
.usage:
    mov esi, msg_usage_mkdir
    call print_string
    ret
.path_err:
    mov esi, msg_path_error
    call print_string
    ret
.exists:
    mov esi, msg_exists
    call print_string
    ret
.no_space:
    mov esi, msg_no_space
    call print_string
    ret
.failed:
    mov esi, msg_io_error
.done:
    call print_string
    ret

cmd_rmdir:
    call require_fat32
    jc .done
    cmp dword [argc], 2
    jb .usage
    mov esi, [argv+4]
    call split_path
    jc .path_err
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .not_found
    test byte [ENTRY_OUT+E_ATTR], 0x10
    jz .not_dir
    mov eax, [ENTRY_OUT+E_CLUSTER]
    test eax, eax
    jz .root_op
    cmp eax, [bs_root_cluster]
    je .root_op
    mov [rmd_target], eax
    mov eax, [ENTRY_OUT+E_LBA]
    mov [rmd_lba], eax
    mov eax, [ENTRY_OUT+E_OFF]
    mov [rmd_off], eax
    mov eax, [rmd_target]
    call dir_is_empty
    test eax, eax
    jz .not_empty
    mov eax, [rmd_target]
    call is_ancestor
    test eax, eax
    jnz .in_use
    mov eax, [rmd_target]
    call fat_free_chain
    mov eax, [rmd_lba]
    mov edx, [rmd_off]
    call dir_set_deleted
    jc .io_err
    mov esi, msg_ok
    call print_string
    ret
.usage:
    mov esi, msg_usage_rmdir
    call print_string
    ret
.path_err:
    mov esi, msg_path_error
    call print_string
    ret
.not_found:
    mov esi, msg_file_not_found
    call print_string
    ret
.not_dir:
    mov esi, msg_not_dir
    call print_string
    ret
.root_op:
    mov esi, msg_root_op
    call print_string
    ret
.not_empty:
    mov esi, msg_not_empty
    call print_string
    ret
.in_use:
    mov esi, msg_in_use
    call print_string
    ret
.io_err:
    mov esi, msg_io_error
.done:
    call print_string
    ret

cmd_del:
    call require_fat32
    jc .done
    cmp dword [argc], 2
    jb .usage
    mov esi, [argv+4]
    call split_path
    jc .path_err
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .not_found
    test byte [ENTRY_OUT+E_ATTR], 0x10
    jnz .is_dir
    mov eax, [ENTRY_OUT+E_LBA]
    mov [rmd_lba], eax
    mov eax, [ENTRY_OUT+E_OFF]
    mov [rmd_off], eax
    mov eax, [ENTRY_OUT+E_CLUSTER]
    call fat_free_chain
    mov eax, [rmd_lba]
    mov edx, [rmd_off]
    call dir_set_deleted
    jc .io_err
    mov esi, msg_ok
    call print_string
    ret
.usage:
    mov esi, msg_usage_del
    call print_string
    ret
.path_err:
    mov esi, msg_path_error
    call print_string
    ret
.not_found:
    mov esi, msg_file_not_found
    call print_string
    ret
.is_dir:
    mov esi, msg_is_dir
    call print_string
    ret
.io_err:
    mov esi, msg_io_error
.done:
    call print_string
    ret

cmd_ren:
    call require_fat32
    jc .done
    cmp dword [argc], 3
    jb .usage
    mov esi, [argv+4]
    call split_path
    jc .path_err
    mov esi, NAME83
    mov edi, old_name83
    mov ecx, 11
    rep movsb
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .not_found
    mov eax, [ENTRY_OUT+E_LBA]
    mov [rmd_lba], eax
    mov eax, [ENTRY_OUT+E_OFF]
    mov [rmd_off], eax
    mov esi, [argv+8]
    mov edi, NAME83
    call make_name83
    jc .bad_name
    mov esi, NAME83
    mov edi, old_name83
    call name_eq
    test eax, eax
    jnz .ok
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jnz .exists
    mov eax, [rmd_lba]
    mov edx, [rmd_off]
    mov esi, NAME83
    call dir_rename
    jc .io_err
.ok:
    mov esi, msg_ok
    call print_string
    ret
.usage:
    mov esi, msg_usage_ren
    call print_string
    ret
.path_err:
    mov esi, msg_path_error
    call print_string
    ret
.not_found:
    mov esi, msg_file_not_found
    call print_string
    ret
.bad_name:
    mov esi, msg_bad_name
    call print_string
    ret
.exists:
    mov esi, msg_exists
    call print_string
    ret
.io_err:
    mov esi, msg_io_error
.done:
    call print_string
    ret

cmd_cp:
    call require_fat32
    jc .done
    cmp dword [argc], 3
    jb .usage
    mov esi, [argv+4]
    call split_path
    jc .path_err
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .not_found
    test byte [ENTRY_OUT+E_ATTR], 0x10
    jnz .is_dir
    mov eax, [ENTRY_OUT+E_SIZE]
    cmp eax, COPY_MAX
    ja .too_large
    mov [cp_size], eax
    mov eax, [ENTRY_OUT+E_CLUSTER]
    mov edx, [ENTRY_OUT+E_SIZE]
    mov edi, COPY_BUF
    call read_file_to_buf
    cmp eax, [cp_size]
    jb .io_err

    mov esi, [argv+8]
    call split_path
    jc .path_err
    mov eax, [sp_parent]
    mov esi, NAME83
    xor edx, edx
    call fw_open
    jc .cannot
    mov esi, COPY_BUF
    mov ecx, [cp_size]
    call fw_write
    jc .io_err
    call fw_close
    mov esi, msg_ok
    call print_string
    ret
.usage:
    mov esi, msg_usage_cp
    call print_string
    ret
.path_err:
    mov esi, msg_path_error
    call print_string
    ret
.not_found:
    mov esi, msg_file_not_found
    call print_string
    ret
.is_dir:
    mov esi, msg_is_dir
    call print_string
    ret
.too_large:
    mov esi, msg_too_large
    call print_string
    ret
.cannot:
    mov esi, msg_cannot_create
    call print_string
    ret
.io_err:
    mov esi, msg_io_error
.done:
    call print_string
    ret

cmd_sync:
    call ata_flush
    mov esi, msg_ok
    call print_string
    ret

cmd_free:
    pushad
    call require_fat32
    jc .out
    xor ebp, ebp
    xor ebx, ebx
.sector:
    cmp ebx, [bs_fat_size]
    jae .done
    mov eax, [fat_start]
    add eax, ebx
    mov edi, SECTOR_BUF
    call ata_read_sector
    jc .done
    xor ecx, ecx
.entry:
    mov eax, ebx
    shl eax, 7
    add eax, ecx
    cmp eax, 2
    jb .next_entry
    cmp eax, [max_cluster]
    ja .next_entry
    mov edx, [SECTOR_BUF+ecx*4]
    and edx, 0x0FFFFFFF
    test edx, edx
    jnz .next_entry
    inc ebp
.next_entry:
    inc ecx
    cmp ecx, 128
    jb .entry
    inc ebx
    jmp .sector
.done:
    mov esi, msg_free
    call print_string
    mov eax, ebp
    call print_u32
    mov esi, msg_clusters_bytes
    call print_string
    mov eax, ebp
    imul eax, [cluster_size]
    call print_u32
    mov esi, msg_bytes
    call print_string
.out:
    popad
    ret

cmd_disk:
    call require_fat32
    jc .done
    mov esi, msg_disk_total
    call print_string
    mov eax, [bs_total_sectors]
    shr eax, 1
    call print_u32
    mov esi, msg_kib
    call print_string
    mov esi, msg_disk_cluster
    call print_string
    mov eax, [cluster_size]
    call print_u32
    mov esi, msg_bytes_nl
    call print_string
    mov esi, msg_disk_fat
    call print_string
    mov eax, [fat_start]
    call print_hex32
    mov esi, msg_disk_data
    call print_string
    mov eax, [data_start]
    call print_hex32
    call print_nl
    mov esi, msg_disk_clusters
    call print_string
    mov eax, [max_cluster]
    dec eax
    call print_u32
    call print_nl
.done:
    ret

