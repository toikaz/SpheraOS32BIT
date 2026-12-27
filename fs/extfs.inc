; SPDX-License-Identifier: Proprietary
; fs/extfs.inc - ExtFS (SBF1) on-disk container

; =============================================================================
; ExtFS: отдельный SBF1-контейнер на диске (LBA 1104..65023), буфер 0x06000000
; =============================================================================
EXTFS_LBA        equ 1104
EXTFS_MAX_BYTES  equ (INST_RESERVED_SEC - EXTFS_LBA) * 512
EXTFS_BUF        equ 0x06000000

; Вход: EBX = drive index, EAX = exact start LBA. Выход: CF=0 если SBF1 загружен в EXTFS_BUF.
extfs_load_at_lba:
    pushad
    mov [extfs_base_lba], eax
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    jc .none

    cmp dword [SECTOR_BUF+0], 0x31464253         ; 'SBF1'
    jne .none
    mov eax, [SECTOR_BUF+8]                      ; BF_TOTAL
    cmp eax, 16
    jb .none
    cmp eax, EXTFS_MAX_BYTES
    ja .none

    add eax, 511
    shr eax, 9                                   ; total sectors
    mov [extfs_total_sectors], eax

    xor ecx, ecx
    mov edi, EXTFS_BUF
.rd_loop:
    cmp ecx, [extfs_total_sectors]
    jae .rd_ok
    mov eax, [extfs_base_lba]
    add eax, ecx
    push ebx
    push ecx
    push edi
    call disk_read_sector_raw
    pop edi
    pop ecx
    pop ebx
    jc .none
    add edi, 512
    inc ecx
    jmp .rd_loop
.rd_ok:
    popad
    clc
    ret
.none:
    popad
    stc
    ret

; Вход: EBX = drive index. Проверяет part_lba+EXTFS_LBA, затем raw EXTFS_LBA.
extfs_load_from_drive:
    push eax
    cmp byte [drv_type + ebx], DRV_TYPE_NONE
    je .fail
    mov eax, [drv_part_lba + ebx*4]
    add eax, EXTFS_LBA
    call extfs_load_at_lba
    jnc .ok
    cmp dword [drv_part_lba + ebx*4], 0
    je .fail
    mov eax, EXTFS_LBA
    call extfs_load_at_lba
    jnc .ok
.fail:
    pop eax
    stc
    ret
.ok:
    pop eax
    clc
    ret

unpack_extfs_core:
    pushad
    jmp .no_extfs
    pushad
.legacy_unused:
    cmp dword [extfs_preloaded], 1
    jne .scan_disk
    cmp dword [EXTFS_BUF], 0x31464253
    jne .scan_disk
    mov esi, msg_extfs_ram
    call print_string
    jmp .unpack_buf
.scan_disk:
    mov ebx, [cur_drive]
    call extfs_load_from_drive
    jnc .found
    xor ebx, ebx
.scan_drives:
    cmp ebx, DRIVE_COUNT
    jae .no_extfs
    cmp ebx, [cur_drive]
    je .next_drv
    call extfs_load_from_drive
    jnc .found
.next_drv:
    inc ebx
    jmp .scan_drives
.found:
    mov esi, msg_extfs_found
    call print_string
    mov al, 'A'
    add al, bl
    call print_char
    mov al, ':'
    call print_char
    call print_nl
.unpack_buf:
    mov dword [unpack_img_ptr], EXTFS_BUF
    mov eax, [EXTFS_BUF+8]
    mov [unpack_img_max], eax
    call unpack_sbf1_core
    jc .fail
    popad
    clc
    ret
.no_extfs:
    mov esi, msg_extfs_none
    call print_string
    mov esi, msg_extfs_diag
    call print_string
    mov eax, [extfs_pre_status]
    call print_u32
    mov esi, msg_extfs_drv
    call print_string
    movzx eax, byte [boot_bios_drv]
    call print_hex32
    mov esi, msg_extfs_err
    call print_string
    movzx eax, byte [preload_rm_err]
    call print_hex32
    mov esi, msg_extfs_mag
    call print_string
    mov eax, [extfs_pre_magic]
    call print_hex32
    call print_nl
.fail:
    popad
    stc
    ret


; =============================================================================
INST_RESERVED_SEC equ 65024
; Helper: ESI = directory path (e.g. "/TMP"), creates directory on mounted volume
inst_mkdir_helper:
    pushad
    call split_path
    jc .fail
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
    jne .p_ok
    xor ebx, ebx
.p_ok:
    xor ecx, ecx
    call fill_entry
    mov eax, [dot_lba]
    mov edx, 32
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

