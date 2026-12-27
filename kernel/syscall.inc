; SPDX-License-Identifier: Proprietary
; kernel/syscall.inc - Sphera program API (int 0x60)

; =============================================================================
;  Sphera program API (int 0x60)
; =============================================================================
api_handler:
    push eax
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    pop eax
    mov [api_fn], eax
    mov [api_a], ebx
    mov [api_b], ecx
    mov [api_c], edx
    pushad

    mov eax, [api_fn]
    cmp eax, 1
    je .putc
    cmp eax, 2
    je .print
    cmp eax, 3
    je .getc
    cmp eax, 4
    je .gets
    cmp eax, 5
    je .cls
    cmp eax, 6
    je .getc_nb
    cmp eax, 7
    je .sleep
    cmp eax, 8
    je .video
    cmp eax, 9
    je .mouse
    cmp eax, 10
    je .mouse_pos
    cmp eax, 11
    je .key
    cmp eax, 12
    je .time
    cmp eax, 13
    je .date
    cmp eax, 14
    je .dir
    cmp eax, 15
    je .readfile
    cmp eax, 16
    je .writefile
    cmp eax, 17
    je .chdir
    cmp eax, 18
    je .argc
    cmp eax, 19
    je .argv
    cmp eax, 20
    je .cmdline
    cmp eax, 21
    je .shell
    cmp eax, 23
    je .login_user
    cmp eax, 24
    je .disk_read
    cmp eax, 25
    je .disk_write
    cmp eax, 26
    je .disk_flush
    test eax, eax
    jz .exit
    xor eax, eax
    jmp .ret

.putc:
    mov eax, [api_a]
    call print_char
    xor eax, eax
    jmp .ret
.print:
    mov esi, [api_a]
    call print_string
    xor eax, eax
    jmp .ret
.getc:
    call getchar
    movzx eax, al
    jmp .ret
.gets:
    mov edi, LINE_BUF
    call getline
    mov esi, LINE_BUF
    call strlen
    mov ecx, [api_b]
    test ecx, ecx
    jz .gets_zero
    dec ecx
    cmp eax, ecx
    jbe .gets_len
    mov eax, ecx
.gets_len:
    mov [api_len], eax
    mov ecx, eax
    mov esi, LINE_BUF
    mov edi, [api_a]
    call memcpy
    mov eax, [api_len]
    mov edi, [api_a]
    mov byte [edi+eax], 0
    jmp .ret
.gets_zero:
    xor eax, eax
    jmp .ret
.cls:
    call vga_clear
    xor eax, eax
    jmp .ret
.getc_nb:
    call serial_try
    jnc .getc_nb_ok
    call kbd_try
    jnc .getc_nb_ok
    mov eax, -1
    jmp .ret
.getc_nb_ok:
    movzx eax, al
    jmp .ret
.sleep:
    mov ebx, [api_a]
    call pit_sleep_ms
    xor eax, eax
    jmp .ret

.video:
    cmp dword [api_a], 0
    je .video_text
    cmp dword [api_a], 2
    je .video_1024
    call vga_enter_graphics
    xor eax, eax
    jmp .ret
.video_1024:
    call vga_enter_1024
    jmp .ret
.video_text:
    call vga_leave_graphics
    xor eax, eax
    jmp .ret

.mouse:
    call mouse_poll
    movzx eax, byte [mouse_buttons]
    movzx ecx, byte [mouse_wheel]
    shl ecx, 8
    or eax, ecx
    movzx ecx, byte [mouse_present]
    shl ecx, 16
    or eax, ecx
    movzx ecx, byte [mouse_type]
    shl ecx, 24
    or eax, ecx
    jmp .ret

.mouse_pos:
    call mouse_poll
    mov eax, [mouse_x]
    and eax, 0xFFFF
    mov ecx, [mouse_y]
    and ecx, 0xFFFF
    shl ecx, 16
    or eax, ecx
    jmp .ret

.key:
    call serial_try
    jnc .key_serial
    call kbd_try
    jnc .ret
    mov eax, -1
    jmp .ret
.key_serial:
    movzx eax, al
    jmp .ret

.time:
    call rtc_read
    movzx eax, byte [rtc_hour]
    shl eax, 16
    movzx ecx, byte [rtc_min]
    shl ecx, 8
    or eax, ecx
    movzx ecx, byte [rtc_sec]
    or eax, ecx
    jmp .ret

.date:
    call rtc_read
    movzx eax, word [rtc_year]
    shl eax, 16
    movzx ecx, byte [rtc_month]
    shl ecx, 8
    or eax, ecx
    movzx ecx, byte [rtc_day]
    or eax, ecx
    jmp .ret

.dir:
    cmp byte [fat_mounted], 1
    jne .api_fail
    mov eax, [api_b]
    mov edi, [api_a]
    call api_dir_get
    jmp .ret

.readfile:
    cmp byte [fat_mounted], 1
    jne .api_fail
    mov ebx, [api_a]
    mov ecx, [api_b]
    mov edx, [api_c]
    call api_read_file
    jmp .ret

.writefile:
    cmp byte [fat_mounted], 1
    jne .api_fail
    mov ebx, [api_a]
    mov ecx, [api_b]
    mov edx, [api_c]
    call api_write_file
    jmp .ret

.chdir:
    cmp byte [fat_mounted], 1
    jne .api_fail
    mov esi, [api_a]
    mov edi, path_stack
    mov edx, [path_depth]
    call path_resolve
    jc .chdir_fail
    mov [cur_dir_cluster], eax
    mov [path_depth], edx
    call rebuild_path
    xor eax, eax
    jmp .ret
.chdir_fail:
.api_fail:
    mov eax, -1
    jmp .ret

.argc:
    mov eax, [prog_argc]
    jmp .ret
.argv:
    mov ebx, [api_a]
    cmp ebx, 10
    jae .argv_none
    mov eax, [prog_argv + ebx*4]
    jmp .ret
.argv_none:
    xor eax, eax
    jmp .ret
.cmdline:
    mov eax, prog_cmdline
    jmp .ret

; API_SHELL: execute a kernel shell command line and capture its output.
;   EBX = command line, ECX = output buffer, EDX = buffer size
;   -> EAX = captured length, or -1
.shell:
    mov dword [shell_cap_ptr], 0
    mov byte [shell_no_auto], 0
    cmp dword [api_a], 0
    je .shell_fail
    cmp dword [api_b], 0
    je .shell_fail
    cmp dword [api_c], 2
    jb .shell_fail

    ; Copy the caller's line into the kernel shell input buffer. parse_args
    ; rewrites separators in place, so it cannot use program memory directly.
    mov esi, [api_a]
    mov edi, LINE_BUF
    mov ecx, 1023
.shell_copy:
    lodsb
    stosb
    test al, al
    jz .shell_ready
    loop .shell_copy
    mov byte [edi], 0
.shell_ready:
    mov esi, [api_b]
    mov [shell_cap_ptr], esi
    mov dword [shell_cap_len], 0
    mov eax, [api_c]
    dec eax
    mov [shell_cap_max], eax
    mov byte [shell_no_auto], 1

    call parse_args
    cmp dword [argc], 0
    je .shell_done
    call execute_command
.shell_done:
    mov eax, [shell_cap_len]
    mov edi, [api_b]
    mov byte [edi+eax], 0
    mov dword [shell_cap_ptr], 0
    mov dword [shell_cap_max], 0
    mov byte [shell_no_auto], 0
    jmp .ret
.shell_fail:
    mov dword [shell_cap_ptr], 0
    mov dword [shell_cap_max], 0
    mov byte [shell_no_auto], 0
    mov eax, -1
    jmp .ret

.login_user:
    cmp dword [users_present], 0
    jne .lu_check
    mov dword [cur_is_admin], 1
    mov esi, default_user
    mov edi, cur_user
    mov ecx, 31
    call str_copy_n
    mov byte [cur_run_globs], 0
    mov byte [cur_hide_globs], 0
    mov esi, msg_log_login
    mov edx, cur_user
    call auth_log
    mov eax, 1
    jmp .ret
.lu_check:
    mov esi, [api_a]
    mov edx, [api_b]
    call auth_check
    test eax, eax
    jz .ret
    mov esi, msg_log_login
    mov edx, cur_user
    call auth_log
    mov eax, 1
    jmp .ret

.disk_read:
    mov eax, [api_b]            ; LBA
    mov ebx, [api_a]            ; drive
    mov edi, [api_c]            ; 512-byte buffer
    call disk_read_sector_raw
    jc .api_fail
    xor eax, eax
    jmp .ret

.disk_write:
    mov eax, [api_b]            ; LBA
    mov ebx, [api_a]            ; drive
    mov edi, [api_c]            ; 512-byte buffer (ata_pio/ahci expect EDI!)
    call disk_write_sector_raw
    jc .api_fail
    xor eax, eax
    jmp .ret

.disk_flush:
    mov ebx, [api_a]            ; drive
    call disk_flush_drive
    xor eax, eax
    jmp .ret

.exit:
    cmp dword [prog_active], 0
    je .ret
    mov dword [esp+32], prog_return
    jmp .done
.ret:
    mov [esp+28], eax
.done:
    popad
    iret

api_dir_get:
    pushad
    mov [ad_index], eax
    mov [ad_buf], edi
    mov eax, [cur_dir_cluster]
    test eax, eax
    jnz .cluster_ok
    mov eax, [bs_root_cluster]
.cluster_ok:
    mov [ad_cluster], eax
    xor ebp, ebp
.cluster:
    mov eax, [ad_cluster]
    cmp eax, 2
    jb .none
    cmp eax, 0x0FFFFFF8
    jae .none
    cmp eax, [max_cluster]
    ja .none
    mov edi, CLUSTER_BUF
    call read_cluster
    jc .none
    xor ebx, ebx
.scan:
    cmp ebx, [cluster_size]
    jae .next
    mov esi, CLUSTER_BUF
    add esi, ebx
    cmp byte [esi], 0
    je .none
    cmp byte [esi], 0xE5
    je .skip
    cmp byte [esi+11], 0x0F
    je .skip
    test byte [esi+11], 0x08
    jnz .skip
    cmp byte [esi], '.'
    je .skip
    mov eax, [ad_cluster]
    call perm_entry_hidden
    test eax, eax
    jnz .skip
    cmp ebp, [ad_index]
    je .found
    inc ebp
.skip:
    add ebx, 32
    jmp .scan
.next:
    mov eax, [ad_cluster]
    call fat_get
    jc .none
    mov [ad_cluster], eax
    jmp .cluster
.found:
    mov edx, esi
    mov edi, [ad_buf]
    mov ecx, 11
    rep movsb
    mov al, [edx+11]
    stosb
    mov eax, [edx+28]
    stosd
    mov dword [ad_result], 1
    jmp .out
.none:
    mov dword [ad_result], 0
.out:
    popad
    mov eax, [ad_result]
    ret

api_read_file:
    pushad
    mov [ar_name], ebx
    mov [ar_buf], ecx
    mov [ar_max], edx

    ; Support full/relative paths with '/', '\', '.', '..' (e.g. "../foo.inc", "LIBS/MATH.SOL")
    mov esi, [ar_name]
    call split_path
    jc .fail
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .fail
    test byte [ENTRY_OUT+E_ATTR], 0x10
    jnz .fail

    mov edx, [ENTRY_OUT+E_SIZE]
    cmp edx, [ar_max]
    jbe .size_ok
    mov edx, [ar_max]
.size_ok:
    mov eax, [ENTRY_OUT+E_CLUSTER]
    mov edi, [ar_buf]
    call read_file_to_buf
    mov [ar_result], eax
    jmp .out
.fail:
    mov dword [ar_result], -1
.out:
    popad
    mov eax, [ar_result]
    ret

api_write_file:
    pushad
    mov [aw_buf], ecx
    mov [aw_len], edx

    ; Support full/relative paths with '/', '\', '.', '..'
    mov esi, ebx
    call split_path
    jc .fail
    mov esi, NAME83
    xor edx, edx
    call fw_open
    jc .fail

    mov ecx, [aw_len]
    test ecx, ecx
    jz .close
    mov esi, [aw_buf]
    call fw_write
    jc .close_fail
.close:
    call fw_close
    mov dword [aw_result], 0
    jmp .out
.close_fail:
    call fw_close
.fail:
    mov dword [aw_result], -1
.out:
    popad
    mov eax, [aw_result]
    ret

pit_read_counter:
    push edx
    mov al, 0
    out 0x43, al
    in al, 0x40
    mov dl, al
    in al, 0x40
    mov dh, al
    movzx eax, dx
    pop edx
    ret

pit_sleep_ms:
    pushad
    mov eax, ebx
    mov ecx, 1193
    mul ecx
    mov [sleep_target], eax
    call pit_read_counter
    mov [sleep_last], eax
    xor ebp, ebp
    mov ecx, 20000000
.wait:
    call pit_read_counter
    mov edx, [sleep_last]
    sub edx, eax
    and edx, 0xFFFF
    add ebp, edx
    mov [sleep_last], eax
    cmp ebp, [sleep_target]
    jae .done
    dec ecx
    jnz .wait
.done:
    popad
    ret
