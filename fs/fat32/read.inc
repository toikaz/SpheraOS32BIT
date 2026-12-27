; SPDX-License-Identifier: Proprietary
; fs/fat32/read.inc - MBR partition table & FAT32 read driver

; =============================================================================
;  MBR Partition Table & FAT32 Driver
; =============================================================================

mbr_find_partition:
    push ebx
    push ecx
    push esi
    cmp word [SECTOR_BUF + 510], 0xAA55
    jne .none

    xor ebx, ebx
    mov esi, SECTOR_BUF + 0x1BE
    mov ecx, 4
.loop:
    mov al, [esi + 4]
    test al, al
    jz .next
    cmp al, 0xEE
    je .next
    cmp al, 0x05
    je .next
    cmp al, 0x0F
    je .next

    mov eax, [esi + 8]
    test eax, eax
    jz .next
    cmp dword [esi + 12], 64
    jb .next

    mov dl, [esi + 4]
    cmp dl, 0x0B
    je .found
    cmp dl, 0x0C
    je .found

    test ebx, ebx
    jnz .next
    mov ebx, eax
.next:
    add esi, 16
    loop .loop

    test ebx, ebx
    jz .none
    mov eax, ebx
.found:
    pop esi
    pop ecx
    pop ebx
    clc
    ret
.none:
    pop esi
    pop ecx
    pop ebx
    stc
    ret

fat_init:
    pushad
    mov eax, [cur_drive]
    call fat_mount_drive
    popad
    ret

fat_mount_drive:
    push edx
    mov edx, -1
    call fat_mount_drive_part
    pop edx
    ret

; EAX = drive index (0..7), EDX = MBR slot (0..3) or -1 (auto)
fat_mount_drive_part:
    pushad
    mov byte [fat_mounted], 0
    mov dword [bs_sectors_per_cluster], 0
    mov dword [cluster_size], 0
    mov dword [max_cluster], 0

    mov [cur_drive], eax
    mov dword [path_depth], 0
    mov byte [cur_path], '/'
    mov byte [cur_path+1], 0
    mov dword [cur_dir_cluster], 0
    mov dword [drv_part_lba + eax*4], 0
    mov byte [drv_part_idx + eax], 0xFF

    mov ebx, [cur_drive]
    cmp byte [drv_type + ebx], DRV_TYPE_NONE
    je .fail

    ; Read raw LBA 0 (save EDX because AHCI backend clobbers DL!)
    push edx
    xor eax, eax
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    pop edx
    jc .fail

    ; Explicit partition slot requested (0..3)
    cmp edx, 3
    jbe .explicit_part

    call fat_parse_bpb_buf
    jnc .mounted

    call mbr_find_partition
    jc .fail

    mov ebx, [cur_drive]
    mov [drv_part_lba + ebx*4], eax
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    jc .fail_reset_part

    call fat_parse_bpb_buf
    jc .fail_reset_part
    jmp .mounted

.explicit_part:
    cmp word [SECTOR_BUF + 510], 0xAA55
    jne .fail
    mov esi, edx
    shl esi, 4
    add esi, SECTOR_BUF + 0x1BE
    cmp byte [esi + 4], 0
    je .fail
    mov eax, [esi + 8]
    test eax, eax
    jz .fail
    cmp dword [esi + 12], 64
    jb .fail

    mov ebx, [cur_drive]
    mov [drv_part_lba + ebx*4], eax
    mov [drv_part_idx + ebx], dl

    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    jc .fail_reset_part

    call fat_parse_bpb_buf
    jnc .mounted

.fail_keep_part:
    ; Keep drv_part_lba / drv_part_idx so non-FAT32 partitions remain selected
    mov byte [fat_mounted], 0
    popad
    stc
    ret

.mounted:
    mov eax, [bs_root_cluster]
    mov [cur_dir_cluster], eax
    mov dword [next_free], 2
    mov byte [fat_mounted], 1
    mov esi, tag_fat32
    mov edi, msg_log_fat_mount
    call dlog_msg
    popad
    clc
    ret

.fail_reset_part:
    mov ebx, [cur_drive]
    mov dword [drv_part_lba + ebx*4], 0
    mov byte [drv_part_idx + ebx], 0xFF
.fail:
    mov byte [fat_mounted], 0
    popad
    stc
    ret

fat_parse_bpb_buf:
    pushad
    cmp word [SECTOR_BUF+510], 0xAA55
    jne .fail
    cmp word [SECTOR_BUF+11], 512
    jne .fail

    cmp word [SECTOR_BUF+17], 0
    jne .fail
    cmp word [SECTOR_BUF+22], 0
    jne .fail

    movzx eax, byte [SECTOR_BUF+13]
    test eax, eax
    jz .fail
    cmp eax, 128
    ja .fail
    mov ecx, eax
    dec ecx
    test eax, ecx
    jnz .fail
    mov [bs_sectors_per_cluster], eax

    movzx eax, word [SECTOR_BUF+14]
    test eax, eax
    jz .fail
    mov [bs_reserved], eax

    movzx eax, byte [SECTOR_BUF+16]
    test eax, eax
    jz .fail
    mov [bs_num_fats], eax

    mov eax, [SECTOR_BUF+36]
    test eax, eax
    jz .fail
    mov [bs_fat_size], eax

    mov eax, [SECTOR_BUF+32]
    test eax, eax
    jz .fail
    mov [bs_total_sectors], eax

    mov eax, [SECTOR_BUF+44]
    cmp eax, 2
    jb .fail
    mov [bs_root_cluster], eax

    mov eax, [bs_reserved]
    mov [fat_start], eax
    mov eax, [bs_num_fats]
    imul eax, [bs_fat_size]
    add eax, [bs_reserved]
    mov [data_start], eax
    cmp eax, [bs_total_sectors]
    jae .fail

    mov eax, [bs_sectors_per_cluster]
    shl eax, 9
    mov [cluster_size], eax

    mov eax, [bs_total_sectors]
    sub eax, [data_start]
    xor edx, edx
    div dword [bs_sectors_per_cluster]
    test eax, eax
    jz .fail
    inc eax
    mov [max_cluster], eax

    popad
    clc
    ret
.fail:
    popad
    stc
    ret

cluster_to_lba:
    push edx
    sub eax, 2
    imul eax, [bs_sectors_per_cluster]
    add eax, [data_start]
    pop edx
    ret

fat_get:
    push ebx
    push edx
    push edi
    mov ebx, eax
    shl eax, 2
    mov edx, eax
    shr eax, 9
    add eax, [fat_start]
    and edx, 511
    mov [fat_entry_off], edx
    mov edi, SECTOR_BUF2
    call ata_read_sector
    jc .err
    mov edi, SECTOR_BUF2
    add edi, [fat_entry_off]
    mov eax, [edi]
    and eax, 0x0FFFFFFF
    pop edi
    pop edx
    pop ebx
    clc
    ret
.err:
    pop edi
    pop edx
    pop ebx
    stc
    ret

fat_set:
    pushad
    mov [fat_new_value], edx
    shl eax, 2
    mov edx, eax
    shr eax, 9
    mov [fat_sec_index], eax
    and edx, 511
    mov [fat_entry_off], edx
    xor ebp, ebp
.fat_loop:
    mov eax, [bs_fat_size]
    imul eax, ebp
    add eax, [fat_start]
    add eax, [fat_sec_index]
    mov edi, SECTOR_BUF2
    call ata_read_sector
    jc .err
    mov edi, SECTOR_BUF2
    add edi, [fat_entry_off]
    mov eax, [edi]
    and eax, 0xF0000000
    mov edx, [fat_new_value]
    and edx, 0x0FFFFFFF
    or eax, edx
    mov [edi], eax
    mov eax, [bs_fat_size]
    imul eax, ebp
    add eax, [fat_start]
    add eax, [fat_sec_index]
    mov edi, SECTOR_BUF2
    call ata_write_sector
    jc .err
    inc ebp
    cmp ebp, [bs_num_fats]
    jb .fat_loop
    popad
    clc
    ret
.err:
    popad
    stc
    ret

zero_cluster:
    pushad
    cmp dword [bs_sectors_per_cluster], 0
    je .err
    call cluster_to_lba
    mov ebp, eax
    mov edi, SECTOR_BUF
    mov ecx, 512
    xor eax, eax
    rep stosb
    mov ecx, [bs_sectors_per_cluster]
.loop:
    mov eax, ebp
    mov edi, SECTOR_BUF
    call ata_write_sector
    jc .err
    inc ebp
    loop .loop
    popad
    clc
    ret
.err:
    popad
    stc
    ret

fat_alloc:
    push ebx
    push edx
    mov ebx, [next_free]
    cmp ebx, 2
    jae .loop
    mov ebx, 2
.loop:
    cmp ebx, [max_cluster]
    ja .fail
    mov eax, ebx
    call fat_get
    jc .fail
    test eax, eax
    jz .found
    inc ebx
    jmp .loop
.found:
    mov eax, ebx
    mov edx, 0x0FFFFFFF
    call fat_set
    jc .fail
    mov eax, ebx
    call zero_cluster
    jc .fail
    mov [next_free], ebx
    inc dword [next_free]
    mov eax, ebx
    pop edx
    pop ebx
    clc
    ret
.fail:
    pop edx
    pop ebx
    stc
    ret

fat_free_chain:
    pushad
    mov ebx, eax
    test ebx, ebx
    jz .done
    cmp ebx, 2
    jb .done
    cmp ebx, [next_free]
    jae .no_hint
    mov [next_free], ebx
.no_hint:
    mov edi, 0
.loop:
    cmp edi, 100000
    ja .done
    cmp ebx, 2
    jb .done
    cmp ebx, [max_cluster]
    ja .done
    mov eax, ebx
    call fat_get
    jc .done
    mov ebp, eax
    mov eax, ebx
    xor edx, edx
    call fat_set
    jc .done
    mov ebx, ebp
    inc edi
    cmp ebx, 0x0FFFFFF8
    jae .done
    jmp .loop
.done:
    popad
    ret

read_cluster:
    pushad
    cmp dword [bs_sectors_per_cluster], 0
    je .err
    mov ebp, edi
    call cluster_to_lba
    mov ebx, eax
    mov ecx, [bs_sectors_per_cluster]
.loop:
    mov eax, ebx
    mov edi, ebp
    call ata_read_sector
    jc .err
    inc ebx
    add ebp, 512
    loop .loop
    popad
    clc
    ret
.err:
    popad
    stc
    ret

write_cluster:
    pushad
    cmp dword [bs_sectors_per_cluster], 0
    je .err
    mov ebp, esi
    call cluster_to_lba
    mov ebx, eax
    mov ecx, [bs_sectors_per_cluster]
.loop:
    mov eax, ebx
    mov esi, ebp
    mov edi, SECTOR_BUF
    push ecx
    mov ecx, 512
    call memcpy
    pop ecx
    mov eax, ebx
    mov edi, SECTOR_BUF
    call ata_write_sector
    jc .err
    inc ebx
    add ebp, 512
    loop .loop
    popad
    clc
    ret
.err:
    popad
    stc
    ret

name_eq:
    push ebx
    push ecx
    push esi
    push edi
    mov ecx, 11
.loop:
    mov al, [esi]
    mov bl, [edi]
    cmp al, 'a'
    jb .a1
    cmp al, 'z'
    ja .a1
    sub al, 32
.a1:
    cmp bl, 'a'
    jb .a2
    cmp bl, 'z'
    ja .a2
    sub bl, 32
.a2:
    cmp al, bl
    jne .no
    test al, al
    inc esi
    inc edi
    loop .loop
    mov eax, 1
    jmp .out
.no:
    xor eax, eax
.out:
    pop edi
    pop esi
    pop ecx
    pop ebx
    ret

make_name83:
    pushad
    mov ebp, edi
    mov ecx, 11
    mov al, ' '
    rep stosb

    cmp byte [esi], '.'
    jne .normal
    cmp byte [esi+1], 0
    jne .maybe_dotdot
    mov byte [ebp], '.'
    jmp .ok
.maybe_dotdot:
    cmp byte [esi+1], '.'
    jne .normal
    cmp byte [esi+2], 0
    jne .normal
    mov byte [ebp], '.'
    mov byte [ebp+1], '.'
    jmp .ok

.normal:
    xor ebx, ebx
    xor ecx, ecx
    xor edi, edi
.copy:
    lodsb
    test al, al
    jz .done
    cmp al, '.'
    je .dot
    cmp al, 0x20
    jbe .bad
    cmp al, 'a'
    jb .up
    cmp al, 'z'
    ja .up
    sub al, 32
.up:
    cmp al, '"'
    je .bad
    cmp al, '*'
    je .bad
    cmp al, '/'
    je .bad
    cmp al, ':'
    je .bad
    cmp al, '<'
    je .bad
    cmp al, '>'
    je .bad
    cmp al, '?'
    je .bad
    cmp al, 92
    je .bad
    test ecx, ecx
    jnz .ext_char
    cmp ebx, 8
    jae .bad
    mov [ebp+ebx], al
    inc ebx
    jmp .copy
.ext_char:
    cmp edi, 3
    jae .bad
    mov [ebp+8+edi], al
    inc edi
    jmp .copy
.dot:
    test ecx, ecx
    jnz .bad
    test ebx, ebx
    jz .bad
    mov ecx, 1
    jmp .copy
.done:
    test ebx, ebx
    jz .bad
.ok:
    popad
    clc
    ret
.bad:
    popad
    stc
    ret

dir_find:
    pushad
    mov [df_cluster], eax
    mov [df_name], esi
    mov [df_out], edi
    xor ebp, ebp
.cluster:
    mov eax, [df_cluster]
    cmp eax, 2
    jb .nf
    cmp eax, [max_cluster]
    ja .nf
    cmp eax, 0x0FFFFFF8
    jae .nf
    inc ebp
    cmp ebp, 100000
    ja .nf
    mov edi, CLUSTER_BUF
    call read_cluster
    jc .nf
    xor ebx, ebx
.scan:
    cmp ebx, [cluster_size]
    jae .next
    mov esi, CLUSTER_BUF
    add esi, ebx
    cmp byte [esi], 0
    je .nf
    cmp byte [esi], 0xE5
    je .skip
    cmp byte [esi+11], 0x0F
    je .skip
    test byte [esi+11], 0x08
    jnz .skip
    mov edi, [df_name]
    call name_eq
    test eax, eax
    jz .skip

    mov eax, [df_cluster]
    call cluster_to_lba
    mov edx, ebx
    shr edx, 9
    add eax, edx
    mov edi, [df_out]
    mov [edi+E_LBA], eax
    mov eax, ebx
    and eax, 511
    mov [edi+E_OFF], eax
    mov esi, CLUSTER_BUF
    add esi, ebx
    movzx eax, word [esi+20]
    shl eax, 16
    movzx edx, word [esi+26]
    or eax, edx
    mov [edi+E_CLUSTER], eax
    mov eax, [esi+28]
    mov [edi+E_SIZE], eax
    movzx eax, byte [esi+11]
    mov [edi+E_ATTR], eax
    popad
    mov eax, 1
    ret
.skip:
    add ebx, 32
    jmp .scan
.next:
    mov eax, [df_cluster]
    call fat_get
    jc .nf
    mov [df_cluster], eax
    jmp .cluster
.nf:
    popad
    xor eax, eax
    ret

path_resolve:
    pushad
    mov [rp_stack], edi
    mov [rp_depth], edx
    mov [rp_cursor], esi
    cmp dword [cur_is_admin], 0
    jne .perm_ok
    call perm_path_denied
    jc .bad
.perm_ok:
    mov esi, [rp_cursor]

    mov edi, PATH_TMP
    mov ecx, 255
.copy:
    lodsb
    stosb
    test al, al
    jz .copied
    loop .copy
    jmp .bad
.copied:

    cmp byte [PATH_TMP], '/'
    je .abs_slash
    cmp byte [PATH_TMP], 92
    je .abs_slash
    jmp .relative
.abs_slash:
    mov eax, [bs_root_cluster]
    mov [rp_cluster], eax
    mov dword [rp_depth], 0
    jmp .parse
.relative:
    mov eax, [cur_dir_cluster]
    mov [rp_cluster], eax

.parse:
    mov esi, PATH_TMP
    xor ebp, ebp
.skip_slash:
    mov al, [esi]
    cmp al, '/'
    je .inc_slash
    cmp al, 92
    je .inc_slash
    jmp .component
.inc_slash:
    inc esi
    jmp .skip_slash
.component:
    cmp byte [esi], 0
    je .done
    inc ebp
    cmp ebp, 256
    ja .bad
    mov edi, NAME_STR
    xor ecx, ecx
.copy_component:
    lodsb
    test al, al
    jz .component_end
    cmp al, '/'
    je .component_end
    cmp al, 92
    je .component_end
    cmp ecx, 12
    jae .bad
    stosb
    inc ecx
    jmp .copy_component
.component_end:
    test al, al
    jnz .component_keep
    dec esi
.component_keep:
    mov byte [edi], 0
    test ecx, ecx
    jz .skip_slash

    cmp byte [NAME_STR], '.'
    jne .ordinary
    cmp byte [NAME_STR+1], 0
    jne .check_dotdot
    jmp .skip_slash
.check_dotdot:
    cmp byte [NAME_STR+1], '.'
    jne .ordinary
    cmp byte [NAME_STR+2], 0
    jne .ordinary
    mov eax, [rp_cluster]
    cmp eax, [bs_root_cluster]
    je .skip_slash

    mov [rp_cursor], esi
    mov esi, dotdot_name83
    mov eax, [rp_cluster]
    mov edi, ENTRY_OUT
    call dir_find
    mov esi, [rp_cursor]
    test eax, eax
    jz .bad
    mov eax, [ENTRY_OUT+E_CLUSTER]
    test eax, eax
    jnz .dotdot_set
    mov eax, [bs_root_cluster]
.dotdot_set:
    mov [rp_cluster], eax
    cmp dword [rp_depth], 0
    je .skip_slash
    dec dword [rp_depth]
    jmp .skip_slash

.ordinary:
    mov [rp_cursor], esi
    mov esi, NAME_STR
    mov edi, NAME83
    call make_name83
    jc .bad
    mov eax, [rp_cluster]
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .bad
    test byte [ENTRY_OUT+E_ATTR], 0x10
    jz .bad
    mov eax, [ENTRY_OUT+E_CLUSTER]
    test eax, eax
    jz .bad
    mov [rp_cluster], eax

    mov edi, [rp_stack]
    test edi, edi
    jz .ordinary_done
    mov eax, [rp_depth]
    cmp eax, 32
    jae .bad
    imul eax, 11
    add edi, eax
    mov esi, NAME83
    mov ecx, 11
    rep movsb
    inc dword [rp_depth]
.ordinary_done:
    mov esi, [rp_cursor]
    jmp .skip_slash

.done:
    cmp dword [cur_is_admin], 0
    jne .done_ok
    mov eax, [rp_cluster]
    cmp eax, [sys_dir_cluster]
    je .bad
.done_ok:
    popad
    mov eax, [rp_cluster]
    mov edx, [rp_depth]
    clc
    ret
.bad:
    popad
    stc
    ret

split_path:
    pushad
    mov edi, SPLIT_BUF
    mov ecx, 255
.copy:
    lodsb
    stosb
    test al, al
    jz .copied
    loop .copy
    jmp .bad
.copied:
    cmp dword [cur_is_admin], 0
    jne .perm_ok
    mov esi, SPLIT_BUF
    call perm_path_denied
    jc .bad
.perm_ok:
    mov esi, SPLIT_BUF
    mov edi, -1
.scan:
    mov al, [esi]
    test al, al
    jz .scan_done
    cmp al, '/'
    je .mark_sep
    cmp al, 92
    je .mark_sep
    jmp .next
.mark_sep:
    mov edi, esi
.next:
    inc esi
    jmp .scan
.scan_done:
    cmp edi, -1
    jne .have_slash
    mov eax, [cur_dir_cluster]
    mov [sp_parent], eax
    mov dword [sp_name], SPLIT_BUF
    jmp .make
.have_slash:
    lea eax, [edi+1]
    mov [sp_name], eax
    cmp byte [eax], 0
    je .bad
    mov byte [edi], 0
    cmp byte [SPLIT_BUF], 0
    jne .resolve
    mov eax, [bs_root_cluster]
    mov [sp_parent], eax
    jmp .make
.resolve:
    mov esi, SPLIT_BUF
    xor edi, edi
    xor edx, edx
    call path_resolve
    jc .bad
    mov [sp_parent], eax
.make:
    mov esi, [sp_name]
    mov edi, NAME83
    call make_name83
    jc .bad
    popad
    mov eax, [sp_parent]
    clc
    ret
.bad:
    popad
    stc
    ret

rebuild_path:
    pushad
    mov edi, cur_path
    mov byte [edi], '/'
    inc edi
    xor ebx, ebx
.component:
    cmp ebx, [path_depth]
    jae .done
    test ebx, ebx
    jz .no_sep
    mov byte [edi], '/'
    inc edi
.no_sep:
    mov esi, ebx
    imul esi, 11
    add esi, path_stack
    xor ecx, ecx
.base:
    cmp ecx, 8
    jae .ext
    mov al, [esi+ecx]
    cmp al, ' '
    je .base_skip
    mov [edi], al
    inc edi
.base_skip:
    inc ecx
    jmp .base
.ext:
    cmp byte [esi+8], ' '
    je .next_comp
    mov byte [edi], '.'
    inc edi
    xor ecx, ecx
.ext_loop:
    cmp ecx, 3
    jae .next_comp
    mov al, [esi+8+ecx]
    cmp al, ' '
    je .ext_done
    mov [edi], al
    inc edi
    inc ecx
    jmp .ext_loop
.ext_done:
    jmp .next_comp
.next_comp:
    inc ebx
    jmp .component
.done:
    mov byte [edi], 0
    popad
    ret

print_name83:
    push eax
    push ecx
    push edx
    push esi
    mov edx, 8
.trim:
    test edx, edx
    jz .base
    cmp byte [esi+edx-1], ' '
    jne .base
    dec edx
    jmp .trim
.base:
    xor ecx, ecx
.base_loop:
    cmp ecx, edx
    jae .ext
    mov al, [esi+ecx]
    call print_char
    inc ecx
    jmp .base_loop
.ext:
    cmp byte [esi+8], ' '
    je .done
    mov al, '.'
    call print_char
    xor ecx, ecx
.ext_loop:
    cmp ecx, 3
    jae .done
    mov al, [esi+8+ecx]
    cmp al, ' '
    je .done
    call print_char
    inc ecx
    jmp .ext_loop
.done:
    pop esi
    pop edx
    pop ecx
    pop eax
    ret

LS_COL_WIDTH    equ 16
LS_COLS_PER_ROW equ 5
LS_MAX_ITEMS    equ 512

list_dir:
    pushad
    mov [ld_cluster], eax
    xor ebp, ebp                    ; EBP = число собранных элементов
    xor ecx, ecx

.cluster:
    inc ecx
    cmp ecx, 100000
    ja .render
    mov eax, [ld_cluster]
    cmp eax, 2
    jb .render
    cmp eax, [max_cluster]
    ja .render
    cmp eax, 0x0FFFFFF8
    jae .render

    mov edi, CLUSTER_BUF
    call read_cluster
    jc .render

    xor ebx, ebx
.scan:
    cmp ebx, [cluster_size]
    jae .next_cluster

    mov esi, CLUSTER_BUF
    add esi, ebx
    cmp byte [esi], 0
    je .render
    cmp byte [esi], 0xE5
    je .skip
    cmp byte [esi+11], 0x0F
    je .skip
    test byte [esi+11], 0x08
    jnz .skip
    cmp byte [esi], '.'
    je .skip

    mov eax, [ld_cluster]
    call perm_entry_hidden
    test eax, eax
    jnz .skip

    cmp ebp, LS_MAX_ITEMS
    jae .render

    ; Формируем имя в FILE_BUF + EBP*16
    mov edi, FILE_BUF
    mov eax, ebp
    shl eax, 4
    add edi, eax

    push ebx
    push ecx
    push esi

    ; Базовое имя (до 8 символов без хвостовых пробелов)
    mov edx, 8
.trim_base:
    test edx, edx
    jz .copy_base
    cmp byte [esi+edx-1], ' '
    jne .copy_base
    dec edx
    jmp .trim_base
.copy_base:
    xor ecx, ecx
.base_loop:
    cmp ecx, edx
    jae .do_ext
    mov al, [esi+ecx]
    mov [edi], al
    inc edi
    inc ecx
    jmp .base_loop

.do_ext:
    cmp byte [esi+8], ' '
    je .do_slash
    mov byte [edi], '.'
    inc edi
    xor ecx, ecx
.ext_loop:
    cmp ecx, 3
    jae .do_slash
    mov al, [esi+8+ecx]
    cmp al, ' '
    je .do_slash
    mov [edi], al
    inc edi
    inc ecx
    jmp .ext_loop

.do_slash:
    test byte [esi+11], 0x10
    jz .term
    mov byte [edi], '/'
    inc edi
.term:
    mov byte [edi], 0

    pop esi
    pop ecx
    pop ebx
    inc ebp

.skip:
    add ebx, 32
    jmp .scan

.next_cluster:
    mov eax, [ld_cluster]
    call fat_get
    jc .render
    mov [ld_cluster], eax
    jmp .cluster

.render:
    test ebp, ebp
    jnz .grid
    mov esi, msg_empty_dir
    call print_string
    popad
    ret

.grid:
    xor ebx, ebx                    ; EBX = индекс элемента (0..EBP-1)
    xor ecx, ecx                    ; ECX = номер столбца в строке (0..4)

.item_loop:
    cmp ebx, ebp
    jae .done

    mov esi, FILE_BUF
    mov eax, ebx
    shl eax, 4
    add esi, eax

    call strlen                     ; EAX = длина имени
    mov edx, eax                    ; EDX = сколько символов выведено
    call print_string

    inc ebx
    inc ecx

    cmp ebx, ebp
    jae .need_nl

    cmp ecx, LS_COLS_PER_ROW
    jae .row_break

    ; Добиваем пробелами до LS_COL_WIDTH
    mov eax, LS_COL_WIDTH
    cmp edx, eax
    jb .calc_pad
    mov eax, edx
    inc eax
.calc_pad:
    sub eax, edx
    jbe .item_loop
.pad_loop:
    push eax
    mov al, ' '
    call print_char
    pop eax
    dec eax
    jnz .pad_loop
    jmp .item_loop

.row_break:
    call print_nl
    xor ecx, ecx
    jmp .item_loop

.need_nl:
    call print_nl

.done:
    popad
    ret

cat_putc:
    cmp al, 10
    jne .not_lf
    mov al, 10
    call print_char
    mov byte [cat_last_nl], 1
    ret
.not_lf:
    cmp al, 13
    je .done
    cmp al, 9
    jne .printable
    mov al, ' '
    call print_char
    mov byte [cat_last_nl], 0
    ret
.printable:
    cmp al, 0x20
    jb .dot
    cmp al, 0x7E
    ja .dot
    call print_char
    mov byte [cat_last_nl], 0
    ret
.dot:
    mov al, '.'
    call print_char
    mov byte [cat_last_nl], 0
.done:
    ret

cmd_pwd:
    mov esi, cur_path
    call print_string
    call print_nl
    ret

cmd_cd:
    call require_fat32
    jc .done
    cmp dword [argc], 1
    jbe .root
    mov esi, [argv+4]
    cmp byte [esi], 0
    je .root
    mov edi, path_stack
    mov edx, [path_depth]
    call path_resolve
    jc .err
    mov [cur_dir_cluster], eax
    mov [path_depth], edx
    call rebuild_path
    ret
.root:
    mov eax, [bs_root_cluster]
    mov [cur_dir_cluster], eax
    mov dword [path_depth], 0
    mov byte [cur_path], '/'
    mov byte [cur_path+1], 0
    ret
.err:
    mov esi, msg_path_error
    call print_string
.done:
    ret

cmd_ls:
    call require_fat32
    jc .done
    cmp dword [argc], 1
    jbe .current
    mov esi, [argv+4]
    xor edi, edi
    xor edx, edx
    call path_resolve
    jc .err
    call list_dir
    ret
.current:
    mov eax, [cur_dir_cluster]
    call list_dir
    ret
.err:
    mov esi, msg_path_error
    call print_string
.done:
    ret

cmd_cat:
    call require_fat32
    jc .done
    cmp dword [argc], 1
    jbe .usage
    mov esi, [argv+4]
    call split_path
    jc .err
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .notfound
    test byte [ENTRY_OUT+E_ATTR], 0x10
    jnz .isdir
    mov ebp, [ENTRY_OUT+E_SIZE]
    mov ebx, [ENTRY_OUT+E_CLUSTER]
    mov byte [cat_last_nl], 0
.loop:
    test ebp, ebp
    jz .finish
    cmp ebx, 2
    jb .finish
    cmp ebx, [max_cluster]
    ja .finish
    cmp ebx, 0x0FFFFFF8
    jae .finish
    mov eax, ebx
    mov edi, CLUSTER_BUF
    call read_cluster
    jc .finish
    mov ecx, [cluster_size]
    cmp ecx, ebp
    jbe .have_len
    mov ecx, ebp
.have_len:
    push ecx
    xor edi, edi
.byte_loop:
    mov al, [CLUSTER_BUF+edi]
    call cat_putc
    inc edi
    loop .byte_loop
    pop ecx
    sub ebp, ecx
    mov eax, ebx
    call fat_get
    jc .finish
    mov ebx, eax
    jmp .loop
.finish:
    cmp byte [cat_last_nl], 0
    jne .out
    call print_nl
.out:
    ret
.notfound:
    mov esi, msg_file_not_found
    call print_string
    ret
.isdir:
    mov esi, msg_is_dir
    call print_string
    ret
.err:
    mov esi, msg_path_error
    call print_string
    ret
.usage:
    mov esi, msg_usage_cat
    call print_string
.done:
    ret

cmd_run:
    pushad
    call require_fat32
    jc .done
    cmp dword [argc], 2
    jb .usage
    mov dword [sph_arg_base], 1
    mov esi, [argv+4]
    call exec_sph_common
    mov dword [sph_arg_base], 0
    popad
    ret
.usage:
    mov esi, msg_usage_run
    call print_string
.done:
    popad
    ret


