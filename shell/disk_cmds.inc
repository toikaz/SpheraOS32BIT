; SPDX-License-Identifier: Proprietary
; shell/disk_cmds.inc - PCI, DISKS, DRIVE, FORMAT32 commands

; =============================================================================
;  Disk & PCI management commands: PCI, DISKS, DRIVE <X:\>, FORMAT32 <X:\>
; =============================================================================

cmd_pci:
    pushad
    mov esi, msg_pci_hdr
    call print_string

    cmp dword [pci_ctrl_count], 0
    jne .list
    mov esi, msg_pci_none
    call print_string
    popad
    ret

.list:
    xor ebx, ebx
.loop:
    cmp ebx, [pci_ctrl_count]
    jae .done

    mov esi, msg_two_sp
    call print_string
    movzx eax, byte [pci_ctrl_bus + ebx]
    call print_hex8
    mov al, ':'
    call print_char
    movzx eax, byte [pci_ctrl_slot + ebx]
    call print_hex8
    mov al, '.'
    call print_char
    movzx eax, byte [pci_ctrl_func + ebx]
    call print_hex8

    mov esi, msg_pci_type
    call print_string
    mov al, [pci_ctrl_sub + ebx]
    cmp al, 0x06
    je .is_ahci
    cmp al, 0x01
    je .is_ide
    cmp al, 0x08
    je .is_nvme
    mov esi, msg_pci_other
    call print_string
    jmp .print_id
.is_ahci:
    mov esi, msg_pci_ahci
    call print_string
    jmp .print_id
.is_ide:
    mov esi, msg_pci_ide
    call print_string
    jmp .print_id
.is_nvme:
    mov esi, msg_pci_nvme
    call print_string

.print_id:
    mov esi, msg_pci_id
    call print_string
    mov eax, [pci_ctrl_vendev + ebx*4]
    call print_hex32
    mov esi, msg_pci_bar
    call print_string
    mov eax, [pci_ctrl_bar + ebx*4]
    call print_hex32
    call print_nl

    inc ebx
    jmp .loop
.done:
    popad
    ret

parse_drive_arg:
    push ebx
    test esi, esi
    jz .bad
    mov al, [esi]
    test al, al
    jz .bad
    cmp al, 'a'
    jb .check_upper
    cmp al, 'z'
    ja .check_upper
    sub al, 32
.check_upper:
    cmp al, 'A'
    jb .bad
    cmp al, 'E'
    ja .bad
    movzx ebx, al
    sub ebx, 'A'

    mov al, [esi+1]
    test al, al
    jz .ok
    cmp al, ':'
    jne .bad
    mov al, [esi+2]
    test al, al
    jz .ok
    cmp al, '/'
    je .trail_ok
    cmp al, 92
    je .trail_ok
    jmp .bad
.trail_ok:
    cmp byte [esi+3], 0
    jne .bad
.ok:
    mov eax, ebx
    pop ebx
    clc
    ret
.bad:
    pop ebx
    stc
    ret

; ESI -> unsigned decimal string, EAX=result, CF=1 on invalid/overflow.
parse_u32_arg:
    push ebx
    push ecx
    push edx
    xor eax, eax
    xor ecx, ecx
.parse:
    mov bl, [esi+ecx]
    test bl, bl
    jz .done
    cmp bl, '0'
    jb .bad
    cmp bl, '9'
    ja .bad
    imul eax, 10
    jc .bad
    sub bl, '0'
    movzx edx, bl
    add eax, edx
    jc .bad
    inc ecx
    jmp .parse
.done:
    test ecx, ecx
    jz .bad
    pop edx
    pop ecx
    pop ebx
    clc
    ret
.bad:
    pop edx
    pop ecx
    pop ebx
    stc
    ret

inspect_drive_info:
    pushad
    mov dword [drv_has_fat32], 0
    mov dword [insp_sectors], 0
    mov dword [drv_fs_type], fs_name_raw
    mov byte [drv_label], 0
    mov dword [insp_part_lba], 0

    mov eax, [drv_sectors + ebx*4]
    mov [insp_sectors], eax

    xor eax, eax
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    jc .done

    cmp word [SECTOR_BUF+510], 0xAA55
    jne .done
    cmp dword [SECTOR_BUF+82], 'FAT3'
    jne .try_mbr
    cmp byte [SECTOR_BUF+86], '2'
    je .check_fs

.try_mbr:
    call mbr_find_partition
    jc .check_fs
    mov [insp_part_lba], eax
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    jc .done

.check_fs:
    cmp dword [insp_sectors], 0
    jne .check_sig
    mov eax, [SECTOR_BUF+32]
    test eax, eax
    jnz .set_sec32
    movzx eax, word [SECTOR_BUF+19]
.set_sec32:
    mov [insp_sectors], eax

.check_sig:
    cmp word [SECTOR_BUF+510], 0xAA55
    jne .done

    cmp dword [SECTOR_BUF+82], 'FAT3'
    jne .check_other_fat
    cmp byte [SECTOR_BUF+86], '2'
    jne .check_other_fat
    cmp dword [SECTOR_BUF+36], 0
    je .check_other_fat
    cmp dword [SECTOR_BUF+44], 2
    jb .check_other_fat

    mov dword [drv_has_fat32], 1
    mov dword [drv_fs_type], fs_name_fat32

    mov esi, SECTOR_BUF + 71
    mov edi, drv_label
    mov ecx, 11
    call copy_trim_label
    jmp .check_root_label

.check_other_fat:
    cmp dword [SECTOR_BUF+54], 'FAT1'
    jne .check_ntfs
    cmp byte [SECTOR_BUF+58], '6'
    je .is_fat16
    cmp byte [SECTOR_BUF+58], '2'
    je .is_fat12
.is_fat16:
    mov dword [drv_fs_type], fs_name_fat16
    mov esi, SECTOR_BUF + 43
    mov edi, drv_label
    mov ecx, 11
    call copy_trim_label
    jmp .done
.is_fat12:
    mov dword [drv_fs_type], fs_name_fat12
    mov esi, SECTOR_BUF + 43
    mov edi, drv_label
    mov ecx, 11
    call copy_trim_label
    jmp .done

.check_ntfs:
    cmp dword [SECTOR_BUF+3], 'NTFS'
    jne .done
    mov dword [drv_fs_type], fs_name_ntfs
    jmp .done

.check_root_label:
    cmp byte [drv_label], 0
    je .scan_root_vol
    mov esi, drv_label
    mov edi, str_no_name
    call stricmp
    test eax, eax
    jnz .scan_root_vol
    jmp .done

.scan_root_vol:
    movzx eax, word [SECTOR_BUF+14]
    movzx ecx, byte [SECTOR_BUF+16]
    mov edx, [SECTOR_BUF+36]
    imul ecx, edx
    add eax, ecx
    mov ecx, [SECTOR_BUF+44]
    sub ecx, 2
    movzx edx, byte [SECTOR_BUF+13]
    imul ecx, edx
    add eax, ecx
    add eax, [insp_part_lba]

    mov edi, SECTOR_BUF2
    call disk_read_sector_raw
    jc .done

    xor ecx, ecx
.root_ent:
    cmp ecx, 512
    jae .done
    mov al, [SECTOR_BUF2 + ecx]
    test al, al
    jz .done
    cmp al, 0xE5
    je .next_ent
    mov dl, [SECTOR_BUF2 + ecx + 11]
    cmp dl, 0x0F
    je .next_ent
    test dl, 0x08
    jz .next_ent
    lea esi, [SECTOR_BUF2 + ecx]
    mov edi, drv_label
    push ecx
    mov ecx, 11
    call copy_trim_label
    pop ecx
    jmp .done
.next_ent:
    add ecx, 32
    jmp .root_ent

.done:
    popad
    ret

copy_trim_label:
    push eax
    push ecx
    push esi
    push edi
    xor edx, edx
.loop:
    test ecx, ecx
    jz .trim
    lodsb
    test al, al
    jz .trim
    cmp al, 0x20
    jb .skip_ch
    cmp al, 0x7E
    ja .skip_ch
    stosb
    inc edx
.skip_ch:
    dec ecx
    jmp .loop
.trim:
    test edx, edx
    jz .end_trim
    cmp byte [edi-1], ' '
    jne .end_trim
    dec edi
    dec edx
    jmp .trim
.end_trim:
    mov byte [edi], 0
    pop edi
    pop esi
    pop ecx
    pop eax
    ret

cmd_disks:
    pushad
    mov esi, msg_disks_hdr
    call print_string

    xor ebx, ebx
    xor ebp, ebp
.loop:
    cmp ebx, DRIVE_COUNT
    jae .summary

    cmp byte [drv_type + ebx], DRV_TYPE_NONE
    je .next_drive

    inc ebp
    call inspect_drive_info

    mov al, ' '
    call print_char
    mov al, ' '
    call print_char
    mov al, 'A'
    add al, bl
    call print_char
    mov al, ':'
    call print_char
    mov al, ' '
    call print_char

    cmp byte [drv_type + ebx], DRV_TYPE_AHCI
    je .tag_ahci
    cmp byte [drv_type + ebx], DRV_TYPE_USB
    je .tag_usb
    mov esi, msg_bus_ata
    call print_string
    jmp .print_fs
.tag_ahci:
    mov esi, msg_bus_ahci
    call print_string
    jmp .print_fs
.tag_usb:
    mov esi, msg_bus_usb
    call print_string
    jmp .print_fs

.print_fs:
    mov esi, [drv_fs_type]
    call print_string

    mov esi, msg_fat32_tag
    call print_string
    cmp dword [drv_has_fat32], 1
    je .is_fat32
    mov esi, msg_no
    call print_string
    jmp .print_size
.is_fat32:
    mov esi, msg_yes
    call print_string

.print_size:
    mov esi, msg_size_tag
    call print_string
    mov eax, [insp_sectors]
    shr eax, 1
    cmp eax, 10240
    jb .show_kib
    shr eax, 10
    call print_u32
    mov esi, msg_mib_sp
    call print_string
    jmp .print_label
.show_kib:
    call print_u32
    mov esi, msg_kib_sp
    call print_string

.print_label:
    mov esi, msg_label_tag
    call print_string
    cmp byte [drv_label], 0
    jne .has_lbl
    mov esi, msg_none_lbl
    call print_string
    jmp .nl
.has_lbl:
    mov esi, drv_label
    call print_string
.nl:
    call print_nl

.next_drive:
    inc ebx
    jmp .loop

.summary:
    test ebp, ebp
    jnz .done
    mov esi, msg_no_disks
    call print_string
.done:
    popad
    ret

; Parse X, X:, X:/, X0..X3, X0:, X0:/ (case-insensitive)
; Output: EAX = drive (0..4), EDX = part slot (0..3) or -1, CF=1 on error
parse_drive_part_arg:
    push ebx
    push ecx
    test esi, esi
    jz .bad
    mov al, [esi]
    test al, al
    jz .bad
    cmp al, 'a'
    jb .up
    cmp al, 'z'
    ja .up
    sub al, 32
.up:
    cmp al, 'A'
    jb .bad
    cmp al, 'E'
    ja .bad
    movzx ebx, al
    sub ebx, 'A'

    mov edx, -1
    mov ecx, 1
    mov al, [esi+ecx]
    cmp al, '0'
    jb .check_end
    cmp al, '3'
    ja .check_end
    movzx edx, al
    sub edx, '0'
    inc ecx

.check_end:
    mov al, [esi+ecx]
    test al, al
    jz .ok
    cmp al, ':'
    jne .bad
    inc ecx
    mov al, [esi+ecx]
    test al, al
    jz .ok
    cmp al, '/'
    je .trail
    cmp al, 92
    je .trail
    jmp .bad
.trail:
    inc ecx
    cmp byte [esi+ecx], 0
    jne .bad
.ok:
    mov eax, ebx
    pop ecx
    pop ebx
    clc
    ret
.bad:
    pop ecx
    pop ebx
    stc
    ret

cmd_drive:
    pushad
    cmp dword [argc], 2
    jb .usage

    mov esi, [argv+4]
    call parse_drive_part_arg
    jc .bad_arg
    mov ebx, eax
    mov ebp, edx                ; -1 or 0..3

    cmp byte [drv_type + ebx], DRV_TYPE_NONE
    je .not_present

    mov eax, ebx
    mov edx, ebp
    call fat_mount_drive_part
    jnc .mounted

    ; If explicit partition requested and LBA == 0, partition is missing
    cmp ebp, 0
    jl .switch_nofat
    cmp dword [drv_part_lba + ebx*4], 0
    jne .switch_nofat
    mov esi, msg_part_missing
    call print_string
    popad
    ret

.switch_nofat:
    mov [cur_drive], ebx
    mov dword [path_depth], 0
    mov byte [cur_path], '/'
    mov byte [cur_path+1], 0

    mov esi, msg_drive_switched
    call print_string
    mov al, 'A'
    add al, bl
    call print_char
    cmp ebp, 0
    jl .nofat_end
    mov al, '0'
    add al, byte [drv_part_idx + ebx]
    call print_char
.nofat_end:
    mov esi, msg_drive_warn_nofat32
    call print_string
    popad
    ret

.mounted:
    mov esi, msg_drive_switched
    call print_string
    mov al, 'A'
    add al, bl
    call print_char
    cmp ebp, 0
    jl .mnt_end
    mov al, '0'
    add al, byte [drv_part_idx + ebx]
    call print_char
.mnt_end:
    mov esi, msg_colon_nl
    call print_string
    popad
    ret

.usage:
    mov esi, msg_usage_drive
    call print_string
    popad
    ret
.bad_arg:
    mov esi, msg_bad_drive
    call print_string
    popad
    ret
.not_present:
    mov esi, msg_drive_missing
    call print_string
    popad
    ret

cmd_format32:
    pushad
    cmp dword [argc], 2
    jb .usage

    mov esi, [argv+4]
    call parse_drive_part_arg
    jc .bad_arg
    mov ebx, eax
    mov [fmt_drive], ebx
    mov [fmt_part_req], edx
    mov dword [fmt_base_lba], 0

    cmp byte [drv_type + ebx], DRV_TYPE_NONE
    je .not_present

    cmp edx, 3
    ja .fmt_whole_disk

    ; FORMAT32 X0..X3 -> format inside existing MBR partition without wiping MBR
    xor eax, eax
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    jc .io_err
    cmp word [SECTOR_BUF + 510], 0xAA55
    jne .part_err
    mov edx, [fmt_part_req]
    mov esi, edx
    shl esi, 4
    add esi, SECTOR_BUF + 0x1BE
    cmp byte [esi + 4], 0
    je .part_err
    mov eax, [esi + 8]
    test eax, eax
    jz .part_err
    mov [fmt_base_lba], eax
    mov [drv_part_lba + ebx*4], eax
    mov [drv_part_idx + ebx], dl
    mov eax, [esi + 12]
    cmp eax, 64
    jb .part_err
    mov [fmt_total_sec], eax
    jmp .sec_ok

.fmt_whole_disk:
    mov dword [drv_part_lba + ebx*4], 0
    mov byte [drv_part_idx + ebx], 0xFF
    mov eax, [drv_sectors + ebx*4]
    cmp eax, 64
    jae .sec_ok
    mov eax, 65536
.sec_ok:
    mov [fmt_total_sec], eax
    mov dword [fmt_spc], 8
.spc_done:

    ; FORMAT32 X [reserved_sectors]: slot 0 / whole disk -> INST_RESERVED_SEC, slots 1..3 -> 32
    mov dword [fmt_reserved], INST_RESERVED_SEC
    cmp dword [fmt_part_req], 1
    jb .res_os_default
    cmp dword [fmt_part_req], 3
    ja .res_os_default
    mov dword [fmt_reserved], 32
.res_os_default:
    cmp dword [argc], 3
    jb .reserved_default
    mov esi, [argv+8]
    call parse_u32_arg
    jc .bad_reserved
    cmp eax, 32
    jb .bad_reserved
    cmp eax, 65535
    ja .bad_reserved
    mov [fmt_reserved], eax
.reserved_default:
    mov dword [fmt_num_fats], 2
    mov dword [fmt_root_cl], 2

    mov eax, [fmt_total_sec]
    sub eax, [fmt_reserved]
    xor edx, edx
    div dword [fmt_spc]
    add eax, 2
    shl eax, 2
    add eax, 511
    shr eax, 9
    test eax, eax
    jnz .fat_sz_ok
    mov eax, 1
.fat_sz_ok:
    mov [fmt_fat_sz], eax

    mov edi, SECTOR_BUF
    xor al, al
    mov ecx, 512
    rep stosb

    mov byte [SECTOR_BUF+0], 0xEB
    mov byte [SECTOR_BUF+1], 0x58
    mov byte [SECTOR_BUF+2], 0x90

    mov dword [SECTOR_BUF+3], 'SPHE'
    mov dword [SECTOR_BUF+7], 'RA32'

    mov word [SECTOR_BUF+11], 512
    mov eax, [fmt_spc]
    mov byte [SECTOR_BUF+13], al
    mov eax, [fmt_reserved]
    mov word [SECTOR_BUF+14], ax
    mov eax, [fmt_num_fats]
    mov byte [SECTOR_BUF+16], al
    mov word [SECTOR_BUF+17], 0
    mov word [SECTOR_BUF+19], 0
    mov byte [SECTOR_BUF+21], 0xF8
    mov word [SECTOR_BUF+22], 0
    mov word [SECTOR_BUF+24], 63
    mov word [SECTOR_BUF+26], 16
    mov dword [SECTOR_BUF+28], 0
    mov eax, [fmt_total_sec]
    mov dword [SECTOR_BUF+32], eax
    mov eax, [fmt_fat_sz]
    mov dword [SECTOR_BUF+36], eax
    mov word [SECTOR_BUF+40], 0
    mov word [SECTOR_BUF+42], 0
    mov eax, [fmt_root_cl]
    mov dword [SECTOR_BUF+44], eax
    mov word [SECTOR_BUF+48], 1
    mov word [SECTOR_BUF+50], 6

    mov byte [SECTOR_BUF+64], 0x80
    mov byte [SECTOR_BUF+66], 0x29
    mov dword [SECTOR_BUF+67], 0x53504833
    mov dword [SECTOR_BUF+71], 'SPHE'
    mov dword [SECTOR_BUF+75], 'RA_V'
    mov dword [SECTOR_BUF+79], 'OL '
    mov dword [SECTOR_BUF+82], 'FAT3'
    mov dword [SECTOR_BUF+86], '2   '
    mov word [SECTOR_BUF+510], 0xAA55

    mov eax, [fmt_base_lba]
    mov [SECTOR_BUF + 28], eax      ; Hidden sectors = partition start LBA

    mov ebx, [fmt_drive]
    mov eax, [fmt_base_lba]
    mov edi, SECTOR_BUF
    call disk_write_sector_raw
    jc .io_err

    mov eax, [fmt_base_lba]
    add eax, 6
    mov edi, SECTOR_BUF
    call disk_write_sector_raw
    jc .io_err

    mov edi, SECTOR_BUF
    xor al, al
    mov ecx, 512
    rep stosb
    mov dword [SECTOR_BUF+0], 0x41615252
    mov dword [SECTOR_BUF+484], 0x61417272
    mov dword [SECTOR_BUF+488], 0xFFFFFFFF
    mov dword [SECTOR_BUF+492], 2
    mov word [SECTOR_BUF+510], 0xAA55

    mov eax, [fmt_base_lba]
    add eax, 1
    mov edi, SECTOR_BUF
    call disk_write_sector_raw
    jc .io_err

    mov edi, SECTOR_BUF
    xor al, al
    mov ecx, 512
    rep stosb

    mov ecx, [fmt_fat_sz]
    shl ecx, 1
    mov ebp, [fmt_reserved]
    add ebp, [fmt_base_lba]
.zero_fat:
    test ecx, ecx
    jz .init_fat_entries
    mov eax, ebp
    mov edi, SECTOR_BUF
    call disk_write_sector_raw
    jc .io_err
    inc ebp
    dec ecx
    jmp .zero_fat

.init_fat_entries:
    xor esi, esi
.fat_hdr_loop:
    cmp esi, [fmt_num_fats]
    jae .zero_root
    mov eax, [fmt_fat_sz]
    imul eax, esi
    add eax, [fmt_reserved]
    add eax, [fmt_base_lba]
    push eax
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    pop eax
    jc .io_err

    mov dword [SECTOR_BUF+0], 0x0FFFFFF8
    mov dword [SECTOR_BUF+4], 0x0FFFFFFF
    mov dword [SECTOR_BUF+8], 0x0FFFFFFF

    push eax
    mov edi, SECTOR_BUF
    call disk_write_sector_raw
    pop eax
    jc .io_err

    inc esi
    jmp .fat_hdr_loop

.zero_root:
    mov eax, [fmt_num_fats]
    imul eax, [fmt_fat_sz]
    add eax, [fmt_reserved]
    add eax, [fmt_base_lba]
    mov ebp, eax

    mov edi, SECTOR_BUF
    xor al, al
    mov ecx, 512
    rep stosb

    mov ecx, [fmt_spc]
.root_sec_loop:
    mov eax, ebp
    mov edi, SECTOR_BUF
    call disk_write_sector_raw
    jc .io_err
    inc ebp
    dec ecx
    jnz .root_sec_loop

    mov ebx, [fmt_drive]
    call disk_flush_drive

    mov eax, [cur_drive]
    cmp eax, [fmt_drive]
    jne .done_msg
    mov eax, [fmt_drive]
    mov edx, [fmt_part_req]
    call fat_mount_drive_part
    jmp .done_msg

.part_err:
    mov esi, msg_part_missing
    call print_string
    popad
    ret

.done_msg:
    mov esi, msg_fmt_ok
    call print_string
    mov al, 'A'
    add al, byte [fmt_drive]
    call print_char
    mov esi, msg_colon_nl
    call print_string
    popad
    ret

.bad_reserved:
    mov esi, msg_usage_format32
    call print_string
    popad
    ret
.usage:
    mov esi, msg_usage_format32
    call print_string
    popad
    ret
.bad_arg:
    mov esi, msg_bad_drive
    call print_string
    popad
    ret
.not_present:
    mov esi, msg_drive_missing
    call print_string
    popad
    ret
.io_err:
    mov esi, msg_io_error
    call print_string
    popad
    ret



; =============================================================================
;  FDISK - MBR Primary Partition Manager (built-in)
;  Commands:
;    FDISK X                          (list partitions 0..3)
;    FDISK X LIST
;    FDISK X INIT                     (write empty MBR with 0xAA55)
;    FDISK X ADD <0-3> <hex> <MB>     (auto-place after prev or LBA 2048)
;    FDISK X ADDLBA <0-3> <hex> <lba> <sectors>
;    FDISK X DEL <0-3>
;    FDISK X ACTIVE <0-3>
; =============================================================================

; Case-insensitive ASCII compare: ESI = input, EDI = UPPER literal. ZF=1 if equal.
fdisk_streq_ci:
    push eax
    push esi
    push edi
.l:
    mov al, [esi]
    cmp al, 'a'
    jb .c
    cmp al, 'z'
    ja .c
    sub al, 32
.c:
    mov ah, [edi]
    cmp al, ah
    jne .ne
    test al, al
    jz .eq
    inc esi
    inc edi
    jmp .l
.eq:
    xor eax, eax
    pop edi
    pop esi
    pop eax
    ret
.ne:
    or eax, 1
    pop edi
    pop esi
    pop eax
    ret

; ESI -> 1-2 hex digits, AL = value, CF=1 if invalid
fdisk_parse_hex8:
    push ebx
    push ecx
    xor eax, eax
    xor ecx, ecx
.l:
    mov bl, [esi + ecx]
    test bl, bl
    jz .done
    cmp ecx, 2
    jae .bad
    shl eax, 4
    cmp bl, '0'
    jb .bad
    cmp bl, '9'
    jbe .dig
    cmp bl, 'a'
    jb .up
    cmp bl, 'z'
    ja .bad
    sub bl, 32
.up:
    cmp bl, 'A'
    jb .bad
    cmp bl, 'F'
    ja .bad
    sub bl, 'A' - 10
    jmp .add
.dig:
    sub bl, '0'
.add:
    or al, bl
    inc ecx
    jmp .l
.done:
    test ecx, ecx
    jz .bad
    pop ecx
    pop ebx
    clc
    ret
.bad:
    pop ecx
    pop ebx
    stc
    ret

fdisk_s_list:   db 'LIST', 0
fdisk_s_init:   db 'INIT', 0
fdisk_s_add:    db 'ADD', 0
fdisk_s_addlba: db 'ADDLBA', 0
fdisk_s_del:    db 'DEL', 0
fdisk_s_active: db 'ACTIVE', 0
fdisk_s_auto:   db 'AUTO', 0

cmd_fdisk:
    pushad
    cmp dword [argc], 2
    jb .usage

    mov esi, [argv+4]
    call parse_drive_arg
    jc .usage
    mov ebx, eax
    mov [fdisk_drive], ebx

    cmp byte [drv_type + ebx], DRV_TYPE_NONE
    je .no_drive

    ; No subcommand -> LIST
    cmp dword [argc], 3
    jb .do_list

    mov esi, [argv+8]
    mov edi, fdisk_s_list
    call fdisk_streq_ci
    je .do_list

    mov edi, fdisk_s_init
    call fdisk_streq_ci
    je .do_init

    mov edi, fdisk_s_add
    call fdisk_streq_ci
    je .do_add_mb

    mov edi, fdisk_s_addlba
    call fdisk_streq_ci
    je .do_add_lba

    mov edi, fdisk_s_del
    call fdisk_streq_ci
    je .do_del

    mov edi, fdisk_s_active
    call fdisk_streq_ci
    je .do_active

    mov edi, fdisk_s_auto
    call fdisk_streq_ci
    je .do_auto

    jmp .usage

.do_list:
    mov ebx, [fdisk_drive]
    xor eax, eax
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    jc .io_err

    mov esi, msg_fdisk_hdr
    call print_string
    mov al, 'A'
    add al, byte [fdisk_drive]
    call print_char
    mov esi, msg_colon_nl
    call print_string

    cmp word [SECTOR_BUF + 510], 0xAA55
    jne .no_mbr

    mov esi, msg_fdisk_cols
    call print_string

    xor ecx, ecx
.list_loop:
    cmp ecx, 4
    jae .done
    mov esi, ecx
    shl esi, 4
    add esi, SECTOR_BUF + 0x1BE

    ; Slot number
    mov al, '0'
    add al, cl
    call print_char
    mov al, ' '
    call print_char
    mov al, ' '
    call print_char
    mov al, ' '
    call print_char
    mov al, ' '
    call print_char

    cmp byte [esi + 4], 0
    jne .slot_used
    push esi
    mov esi, msg_fdisk_empty
    call print_string
    pop esi
    inc ecx
    jmp .list_loop

.slot_used:
    ; Bootable flag
    mov al, ' '
    cmp byte [esi], 0x80
    jne .not_act
    mov al, '*'
.not_act:
    call print_char
    mov al, ' '
    call print_char
    mov al, ' '
    call print_char
    mov al, ' '
    call print_char

    ; Type hex
    mov al, [esi + 4]
    call print_hex8
    mov al, ' '
    call print_char
    mov al, ' '
    call print_char
    mov al, ' '
    call print_char

    ; Type short name
    push esi
    mov al, [esi + 4]
    cmp al, 0x0B
    je .t_fat32
    cmp al, 0x0C
    je .t_fat32
    cmp al, 0x06
    je .t_fat16
    cmp al, 0x0E
    je .t_fat16
    cmp al, 0x07
    je .t_ntfs
    cmp al, 0x83
    je .t_ext
    cmp al, 0xEE
    je .t_gpt
    cmp al, 0x05
    je .t_ex
    cmp al, 0x0F
    je .t_ex
    mov esi, msg_fdisk_t_unk
    jmp .t_prt
.t_fat32:
    mov esi, msg_fdisk_t_fat32
    jmp .t_prt
.t_fat16:
    mov esi, msg_fdisk_t_fat16
    jmp .t_prt
.t_ntfs:
    mov esi, msg_fdisk_t_ntfs
    jmp .t_prt
.t_ext:
    mov esi, msg_fdisk_t_ext
    jmp .t_prt
.t_gpt:
    mov esi, msg_fdisk_t_gpt
    jmp .t_prt
.t_ex:
    mov esi, msg_fdisk_t_ex
.t_prt:
    call print_string
    pop esi
    mov al, ' '
    call print_char

    ; Start LBA
    mov eax, [esi + 8]
    call print_u32
    mov al, ' '
    call print_char
    mov al, ' '
    call print_char

    ; Sectors
    mov eax, [esi + 12]
    call print_u32
    mov al, ' '
    call print_char
    mov al, ' '
    call print_char

    ; Size MB = sectors / 2048
    mov eax, [esi + 12]
    shr eax, 11
    call print_u32
    call print_nl

    inc ecx
    jmp .list_loop

.do_init:
    mov edi, SECTOR_BUF
    xor eax, eax
    mov ecx, 128
    rep stosd
    mov word [SECTOR_BUF + 510], 0xAA55
    mov ebx, [fdisk_drive]
    xor eax, eax
    mov edi, SECTOR_BUF
    call disk_write_sector_raw
    jc .io_err
    call disk_flush_drive
    mov esi, msg_fdisk_init_ok
    call print_string
    jmp .done

.do_add_mb:
    ; FDISK X ADD <0-3> <hex_type> <size_mb>
    cmp dword [argc], 6
    jb .usage
    mov esi, [argv+12]
    call parse_u32_arg
    jc .bad_slot
    cmp eax, 3
    ja .bad_slot
    mov [fdisk_slot], eax

    mov esi, [argv+16]
    call fdisk_parse_hex8
    jc .bad_type
    test al, al
    jz .bad_type
    mov [fdisk_type], al

    mov esi, [argv+20]
    call parse_u32_arg
    jc .bad_size
    test eax, eax
    jz .bad_size
    shl eax, 11                 ; MB -> sectors (x2048)
    mov [fdisk_count], eax

    mov ebx, [fdisk_drive]
    xor eax, eax
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    jc .io_err
    cmp word [SECTOR_BUF + 510], 0xAA55
    jne .no_mbr

    ; Auto start LBA = max(2048, highest existing partition end)
    mov ebp, 2048
    xor ecx, ecx
.find_end:
    cmp ecx, 4
    jae .found_end
    cmp ecx, [fdisk_slot]
    je .fe_next
    mov esi, ecx
    shl esi, 4
    add esi, SECTOR_BUF + 0x1BE
    cmp byte [esi + 4], 0
    je .fe_next
    mov eax, [esi + 8]
    add eax, [esi + 12]
    cmp eax, ebp
    jbe .fe_next
    mov ebp, eax
.fe_next:
    inc ecx
    jmp .find_end
.found_end:
    mov [fdisk_start], ebp
    jmp .write_slot

.do_add_lba:
    ; FDISK X ADDLBA <0-3> <hex_type> <start_lba> <sectors>
    cmp dword [argc], 7
    jb .usage
    mov esi, [argv+12]
    call parse_u32_arg
    jc .bad_slot
    cmp eax, 3
    ja .bad_slot
    mov [fdisk_slot], eax

    mov esi, [argv+16]
    call fdisk_parse_hex8
    jc .bad_type
    test al, al
    jz .bad_type
    mov [fdisk_type], al

    mov esi, [argv+20]
    call parse_u32_arg
    jc .bad_size
    test eax, eax
    jz .bad_size
    mov [fdisk_start], eax

    mov esi, [argv+24]
    call parse_u32_arg
    jc .bad_size
    cmp eax, 64
    jb .bad_size
    mov [fdisk_count], eax

    mov ebx, [fdisk_drive]
    xor eax, eax
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    jc .io_err
    cmp word [SECTOR_BUF + 510], 0xAA55
    jne .no_mbr

.write_slot:
    mov edi, [fdisk_slot]
    shl edi, 4
    add edi, SECTOR_BUF + 0x1BE
    ; Clear 16-byte entry
    xor eax, eax
    mov [edi+0], eax
    mov [edi+4], eax
    mov [edi+8], eax
    mov [edi+12], eax

    mov al, [fdisk_type]
    mov [edi+4], al
    mov byte [edi+1], 0xFE
    mov byte [edi+2], 0xFF
    mov byte [edi+3], 0xFF
    mov byte [edi+5], 0xFE
    mov byte [edi+6], 0xFF
    mov byte [edi+7], 0xFF
    mov eax, [fdisk_start]
    mov [edi+8], eax
    mov eax, [fdisk_count]
    mov [edi+12], eax

    mov ebx, [fdisk_drive]
    xor eax, eax
    mov edi, SECTOR_BUF
    call disk_write_sector_raw
    jc .io_err
    call disk_flush_drive
    mov esi, msg_fdisk_add_ok
    call print_string
    jmp .done

.do_del:
    cmp dword [argc], 4
    jb .usage
    mov esi, [argv+12]
    call parse_u32_arg
    jc .bad_slot
    cmp eax, 3
    ja .bad_slot
    mov [fdisk_slot], eax

    mov ebx, [fdisk_drive]
    xor eax, eax
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    jc .io_err
    cmp word [SECTOR_BUF + 510], 0xAA55
    jne .no_mbr

    mov edi, [fdisk_slot]
    shl edi, 4
    add edi, SECTOR_BUF + 0x1BE
    xor eax, eax
    mov [edi+0], eax
    mov [edi+4], eax
    mov [edi+8], eax
    mov [edi+12], eax

    mov ebx, [fdisk_drive]
    xor eax, eax
    mov edi, SECTOR_BUF
    call disk_write_sector_raw
    jc .io_err
    call disk_flush_drive
    mov esi, msg_fdisk_del_ok
    call print_string
    jmp .done

.do_active:
    cmp dword [argc], 4
    jb .usage
    mov esi, [argv+12]
    call parse_u32_arg
    jc .bad_slot
    cmp eax, 3
    ja .bad_slot
    mov [fdisk_slot], eax

    mov ebx, [fdisk_drive]
    xor eax, eax
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    jc .io_err
    cmp word [SECTOR_BUF + 510], 0xAA55
    jne .no_mbr

    xor ecx, ecx
.act_l:
    cmp ecx, 4
    jae .act_wr
    mov edi, ecx
    shl edi, 4
    add edi, SECTOR_BUF + 0x1BE
    mov byte [edi], 0
    cmp ecx, [fdisk_slot]
    jne .act_n
    mov byte [edi], 0x80
.act_n:
    inc ecx
    jmp .act_l
.act_wr:
    mov ebx, [fdisk_drive]
    xor eax, eax
    mov edi, SECTOR_BUF
    call disk_write_sector_raw
    jc .io_err
    call disk_flush_drive
    mov esi, msg_fdisk_act_ok
    call print_string
    jmp .done

.do_auto:
    ; FDISK X AUTO [os_mb] -> MBR + X0 (active FAT32, default 100 MB) + X1 (FAT32 rest of disk)
    mov eax, 100
    cmp dword [argc], 4
    jb .auto_have_mb
    mov esi, [argv+12]
    call parse_u32_arg
    jc .bad_size
    cmp eax, 36
    jb .bad_size
.auto_have_mb:
    shl eax, 11                 ; MB -> sectors (x2048)
    mov [fdisk_count], eax      ; slot 0 size

    mov ebx, [fdisk_drive]
    mov edx, [drv_sectors + ebx*4]
    mov ecx, 409600             ; 200 MiB start for X0 (leaves room for ~87 MiB kernel.bin!)
    add ecx, [fdisk_count]      ; slot 1 start LBA
    cmp edx, ecx
    jbe .bad_size
    sub edx, ecx                ; slot 1 sectors = total - slot1_start
    cmp edx, 64
    jb .bad_size

    ; Clear MBR sector & set 0xAA55
    mov edi, SECTOR_BUF
    xor eax, eax
    push ecx
    mov ecx, 128
    rep stosd
    pop ecx
    mov word [SECTOR_BUF + 510], 0xAA55

    ; Slot 0: OS (bootable 0x80, type 0x0C FAT32 LBA, LBA 2048, os_mb)
    mov edi, SECTOR_BUF + 0x1BE
    mov byte [edi+0], 0x80
    mov byte [edi+1], 0xFE
    mov byte [edi+2], 0xFF
    mov byte [edi+3], 0xFF
    mov byte [edi+4], 0x0C
    mov byte [edi+5], 0xFE
    mov byte [edi+6], 0xFF
    mov byte [edi+7], 0xFF
    mov dword [edi+8], 409600
    mov eax, [fdisk_count]
    mov [edi+12], eax

    ; Slot 1: DATA (type 0x0C FAT32 LBA, start = 2048 + os_sec, rest of disk)
    mov edi, SECTOR_BUF + 0x1BE + 16
    mov byte [edi+0], 0x00
    mov byte [edi+1], 0xFE
    mov byte [edi+2], 0xFF
    mov byte [edi+3], 0xFF
    mov byte [edi+4], 0x0C
    mov byte [edi+5], 0xFE
    mov byte [edi+6], 0xFF
    mov byte [edi+7], 0xFF
    mov [edi+8], ecx
    mov [edi+12], edx

    mov ebx, [fdisk_drive]
    xor eax, eax
    mov edi, SECTOR_BUF
    call disk_write_sector_raw
    jc .io_err
    call disk_flush_drive

    mov esi, msg_fdisk_auto_ok
    call print_string
    jmp .done

.no_mbr:
    mov esi, msg_fdisk_no_mbr
    call print_string
    jmp .done
.no_usb:
    mov esi, msg_inst_no_usb
    call print_string
    jmp .done
.no_drive:
    mov esi, msg_drive_missing
    call print_string
    jmp .done
.bad_slot:
    mov esi, msg_fdisk_bad_slot
    call print_string
    jmp .done
.bad_type:
    mov esi, msg_fdisk_bad_type
    call print_string
    jmp .done
.bad_size:
    mov esi, msg_fdisk_bad_size
    call print_string
    jmp .done
.io_err:
    mov esi, msg_io_error
    call print_string
    jmp .done
.usage:
    mov esi, msg_usage_fdisk
    call print_string
.done:
    popad
    ret


; =============================================================================
;  INITFS - RAM Disk Manager (creates virtual FAT32 drive in RAM)
;  Usage:
;    INITFS [sizeMB]          - create RAM disk (default 64 MiB @ INITFS_RAM_BASE 0x38000000)
;    INITFS MOUNT [sizeMB]    - create + FORMAT32 (reserved=32) + DRIVE X
;    INITFS BOOT [sizeMB]     - create + FORMAT32 + DRIVE X + UNPACK-BASEFS
; =============================================================================
initfs_s_mount: db 'MOUNT', 0
initfs_s_boot:  db 'BOOT', 0

; (INITFS removed in v7)

cmd_installboot:
    pushad
    cmp dword [argc], 2
    jb .usage

    mov esi, [argv+4]
    call parse_drive_arg
    jc .usage
    mov [inst_dst], eax

    ; Reject RAM disk as destination
    mov ebx, [inst_dst]
    cmp byte [drv_type + ebx], DRV_TYPE_NONE
    je .no_drive

    ; If explicit <src> given (INSTALL B C), use legacy drive-to-drive copy
    cmp dword [argc], 3
    jae .from_drive

    ; Default: INSTALL <dst> -> install from RAM snapshot (BOOT_SNAP_BASE)!
    ; Works with ANY boot media (USB without FS, USB 3.0 xHCI, SATA, QEMU).
    cmp dword [BOOT_SNAP_BASE + 0x0200], 0x504E5342   ; 'BSNP'
    jne .no_snap
    cmp word [BOOT_SNAP_BASE + 510], 0xAA55
    jne .no_snap

    mov eax, [BOOT_SNAP_BASE + 0x0204]
    add eax, 511
    shr eax, 9                  ; kernel sector count
    mov [inst_end_lba], eax

    mov esi, msg_inst_snap
    call print_string
    call print_u32
    mov esi, msg_inst_snap_sec
    call print_string

    ; Copy snapshotted boot.asm (512 B) -> SECTOR_BUF
    mov esi, BOOT_SNAP_BASE
    mov edi, SECTOR_BUF
    mov ecx, 128
    rep movsd

    ; Preserve dst MBR partition table (0x1BE..0x1FD) if valid
    mov ebx, [inst_dst]
    xor eax, eax
    mov edi, SECTOR_BUF2
    call disk_read_sector_raw
    jc .snap_no_dst_mbr
    cmp word [SECTOR_BUF2 + 510], 0xAA55
    jne .snap_no_dst_mbr
    mov esi, SECTOR_BUF2 + 0x1BE
    mov edi, SECTOR_BUF + 0x1BE
    mov ecx, 16
    rep movsd
.snap_no_dst_mbr:
    mov word [SECTOR_BUF + 510], 0xAA55

    ; Write merged LBA 0 (boot + dst partition table)
    mov ebx, [inst_dst]
    xor eax, eax
    mov edi, SECTOR_BUF
    call disk_write_sector_raw
    jc .io_err

    ; Write stage2 (8 sectors at LBA 8..15)
    xor ecx, ecx
.snap_s2:
    cmp ecx, 8
    jae .snap_kern_start
    mov esi, ecx
    shl esi, 9
    add esi, BOOT_SNAP_BASE + 0x1000
    mov edi, SECTOR_BUF
    push ecx
    mov ecx, 128
    rep movsd
    pop ecx
    mov ebx, [inst_dst]
    mov eax, ecx
    add eax, 8
    mov edi, SECTOR_BUF
    call disk_write_sector_raw
    jc .io_err
    inc ecx
    jmp .snap_s2

.snap_kern_start:
    mov esi, msg_inst_copying
    call print_string
    xor ecx, ecx
.snap_kern:
    cmp ecx, [inst_end_lba]
    jae .copy_done
    test ecx, 63
    jnz .sk_nodot
    call inst_draw_spinner
.sk_nodot:
    mov esi, ecx
    shl esi, 9
    add esi, BOOT_SNAP_BASE + 0x2000
    mov edi, SECTOR_BUF
    push ecx
    mov ecx, 128
    rep movsd
    pop ecx
    mov ebx, [inst_dst]
    mov eax, ecx
    add eax, 16
    mov edi, SECTOR_BUF
    call disk_write_sector_raw
    jc .io_err
    inc ecx
    jmp .snap_kern

.from_drive:
    mov esi, [argv+8]
    call parse_drive_arg
    jc .usage
    mov [inst_src], eax

    mov dword [inst_end_lba], 2048
    cmp dword [argc], 4
    jb .fd_check
    mov esi, [argv+12]
    call parse_u32_arg
    jc .usage
    cmp eax, 32
    jb .usage
    mov [inst_end_lba], eax

.fd_check:
    mov ebx, [inst_src]
    cmp byte [drv_type + ebx], DRV_TYPE_NONE
    je .no_drive
    cmp ebx, [inst_dst]
    je .same_drive

    mov ebx, [inst_src]
    xor eax, eax
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    jc .io_err
    cmp word [SECTOR_BUF + 510], 0xAA55
    jne .bad_src

    mov ebx, [inst_dst]
    xor eax, eax
    mov edi, SECTOR_BUF2
    call disk_read_sector_raw
    jc .fd_no_dst_mbr
    cmp word [SECTOR_BUF2 + 510], 0xAA55
    jne .fd_no_dst_mbr
    mov esi, SECTOR_BUF2 + 0x1BE
    mov edi, SECTOR_BUF + 0x1BE
    mov ecx, 16
    rep movsd
.fd_no_dst_mbr:
    mov word [SECTOR_BUF + 510], 0xAA55
    mov ebx, [inst_dst]
    xor eax, eax
    mov edi, SECTOR_BUF
    call disk_write_sector_raw
    jc .io_err

    mov esi, msg_inst_copying
    call print_string
    mov ecx, 8
.fd_loop:
    cmp ecx, [inst_end_lba]
    jae .copy_done
    test ecx, 127
    jnz .fd_nodot
    mov al, '.'
    call print_char
.fd_nodot:
    mov ebx, [inst_src]
    mov eax, ecx
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    jc .io_err
    mov ebx, [inst_dst]
    mov eax, ecx
    mov edi, SECTOR_BUF
    call disk_write_sector_raw
    jc .io_err
    inc ecx
    jmp .fd_loop

.copy_done:
    mov ebx, [inst_dst]
    call disk_flush_drive
    mov esi, msg_inst_ok
    call print_string
    mov al, 'A'
    add al, byte [inst_dst]
    call print_char
    mov esi, msg_colon_nl
    call print_string
    jmp .done

.usage:
    mov esi, msg_inst_usage
    call print_string
    jmp .done
.no_snap:
    mov esi, msg_inst_no_snap
    call print_string
    jmp .done
.no_drive:
    mov esi, msg_drive_missing
    call print_string
    jmp .done
.is_ram:
    mov esi, msg_inst_no_ram
    call print_string
    jmp .done
.same_drive:
    mov esi, msg_inst_same
    call print_string
    jmp .done
.bad_src:
    mov esi, msg_inst_bad_src_mbr
    call print_string
    jmp .done
.io_err:
    mov esi, msg_io_error
    call print_string
.done:
    popad
    ret

; --- Spinner & Progress Bar for INSTALL ---
inst_spin_chars: db '|/-\'
inst_spin_idx:   dd 0
inst_msg_ok:     db 'Kernel & bootloader installed successfully', 0

inst_draw_spinner:                  ; ECX = current sector, [inst_end_lba] = total
    pushad
    mov eax, [inst_end_lba]
    test eax, eax
    jz .is_done
    mov al, 13
    call print_char
    mov byte [vga_attr], 0x0F
    mov al, '['
    call print_char
    mov edx, [inst_spin_idx]
    and edx, 3
    inc dword [inst_spin_idx]
    mov byte [vga_attr], 0x0B       ; bright cyan spinner
    mov al, [inst_spin_chars + edx]
    call print_char
    mov byte [vga_attr], 0x0F
    mov al, ']'
    call print_char
    mov al, ' '
    call print_char
    mov byte [vga_attr], 0x07
    mov al, 'W'
    call print_char
    mov al, 'r'
    call print_char
    mov al, 'i'
    call print_char
    mov al, 't'
    call print_char
    mov al, 'e'
    call print_char
    mov al, ' '
    call print_char
    ; pct = ecx * 100 / inst_end_lba
    mov eax, ecx
    imul eax, 100
    xor edx, edx
    div dword [inst_end_lba]
    cmp eax, 100
    jbe .is_pct_ok
    mov eax, 100
.is_pct_ok:
    push eax                        ; save pct
    mov byte [vga_attr], 0x0F
    mov al, '['
    call print_char
    pop eax
    push eax
    xor edx, edx
    mov ebx, 5
    div ebx
    mov ebx, eax                    ; filled 0..20
    xor ecx, ecx
.is_bar:
    cmp ecx, 20
    jae .is_bar_end
    cmp ecx, ebx
    jae .is_emp
    mov byte [vga_attr], 0x0A
    mov al, '#'
    jmp .is_em
.is_emp:
    mov byte [vga_attr], 0x08
    mov al, '-'
.is_em:
    call print_char
    inc ecx
    jmp .is_bar
.is_bar_end:
    mov byte [vga_attr], 0x0F
    mov al, ']'
    call print_char
    mov al, ' '
    call print_char
    pop eax
    call print_u32
    mov al, '%'
    call print_char
    mov al, ' '
    call print_char
    mov byte [vga_attr], 0x07
.is_done:
    popad
    ret
