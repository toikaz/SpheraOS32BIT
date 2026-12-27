; SPDX-License-Identifier: Proprietary
; shell/ext_cmds.inc - Extended shell commands

; -----------------------------------------------------------------------------
;  New shell commands
; -----------------------------------------------------------------------------
print_klog_color:                   ; ESI = zero-terminated KLOG_BUF
    pushad
.pkc_line:
    mov al, [esi]
    test al, al
    jz .pkc_done
    cmp al, '['
    jne .pkc_plain
    ; Colorize tag [TAG] at start of line
    mov byte [vga_attr], 0x0F
    call print_char
    inc esi
    mov bl, 0x0A                    ; default bright green (DISK/PCI/OK)
    mov al, [esi]
    cmp al, 'I'                     ; INFO
    jne .pkc_c1
    mov bl, 0x0B
    jmp .pkc_cgo
.pkc_c1:
    cmp al, 'W'                     ; WARN
    jne .pkc_c2
    mov bl, 0x0E
    jmp .pkc_cgo
.pkc_c2:
    cmp al, 'E'                     ; ERR
    je .pkc_cr
    cmp al, 'F'                     ; FAIL
    jne .pkc_cgo
.pkc_cr:
    mov bl, 0x0C
.pkc_cgo:
    mov [vga_attr], bl
.pkc_tag:
    mov al, [esi]
    test al, al
    jz .pkc_done
    cmp al, ']'
    je .pkc_tag_end
    cmp al, 10
    je .pkc_nl
    call print_char
    inc esi
    jmp .pkc_tag
.pkc_tag_end:
    mov byte [vga_attr], 0x0F
    call print_char
    inc esi
    mov byte [vga_attr], 0x07
.pkc_plain:
    mov al, [esi]
    test al, al
    jz .pkc_done
    call print_char
    inc esi
    cmp al, 10
    je .pkc_line
    jmp .pkc_plain
.pkc_nl:
    mov byte [vga_attr], 0x07
    call print_char
    inc esi
    jmp .pkc_line
.pkc_done:
    mov byte [vga_attr], 0x07
    popad
    ret

cmd_dmesg:
    mov esi, KLOG_BUF
    mov al, [esi]
    test al, al
    jnz .print
    mov esi, msg_log_empty
    call print_string
    ret
.print:
    call print_klog_color
    ret

cmd_bootlog:
    mov esi, msg_bootlog_title
    call print_string
    mov esi, KLOG_BUF
    call print_klog_color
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
    call prompt_reload_cfgs
    mov esi, prompt_dyn_host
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

