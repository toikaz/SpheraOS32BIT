; SPDX-License-Identifier: Proprietary
; shell/shell.inc - Main shell loop & dispatcher

; =============================================================================
;  Shell
; =============================================================================
shell:
    cmp byte [cur_path], 0
    jne .loop
    mov byte [cur_path], '/'
    mov byte [cur_path+1], 0
.loop:
    call print_prompt
    mov edi, LINE_BUF
    call getline
    call parse_args
    cmp dword [argc], 0
    je .loop
    call execute_command
    jmp .loop

prompt_default_fmt:   db '{%u:%h} %p ~%$ ', 0
prompt_cfg_path:      db '/SYS/PROMPT.CFG', 0
hostname_cfg_path:    db '/SYS/HOSTNAME.CFG', 0
prompt_fallback_user: db 'root', 0
prompt_dyn_host:      times 64 db 0
prompt_dyn_fmt:       times 160 db 0
prompt_copy_tmp:      times 64 db 0

; Load first line of [ESI] file (if FAT32 mounted) into EDI (max ECX-1 bytes).
; Returns CF=0 on success, CF=1 if missing/empty.
prompt_load_first_line:
    pushad
    cmp byte [fat_mounted], 1
    jne .plf_fail
    push edi
    push ecx
    ; Copy path to prompt_copy_tmp because load_file_buf may modify it
    mov edi, prompt_copy_tmp
    mov ecx, 63
.plf_cp:
    lodsb
    stosb
    test al, al
    jz .plf_cp_end
    dec ecx
    jnz .plf_cp
    mov byte [edi], 0
.plf_cp_end:
    mov esi, prompt_copy_tmp
    call load_file_buf
    pop ecx
    pop edi
    jc .plf_fail
    mov edx, [file_size]
    test edx, edx
    jz .plf_fail
    dec ecx                         ; leave room for NUL
    mov esi, FILE_BUF
.plf_rd:
    test edx, edx
    jz .plf_done
    test ecx, ecx
    jz .plf_done
    lodsb
    cmp al, 13
    je .plf_done
    cmp al, 10
    je .plf_done
    test al, al
    jz .plf_done
    stosb
    dec edx
    dec ecx
    jmp .plf_rd
.plf_done:
    mov byte [edi], 0
    popad
    clc
    ret
.plf_fail:
    popad
    stc
    ret

prompt_reload_cfgs:
    pushad
    ; Hostname from /SYS/HOSTNAME.CFG, else fallback to host_name
    mov esi, hostname_cfg_path
    mov edi, prompt_dyn_host
    mov ecx, 64
    call prompt_load_first_line
    jnc .prc_fmt
    mov esi, host_name
    mov edi, prompt_dyn_host
    mov ecx, 63
.prc_hc:
    lodsb
    stosb
    test al, al
    jz .prc_fmt
    dec ecx
    jnz .prc_hc
    mov byte [edi], 0
.prc_fmt:
    ; Prompt format from /SYS/PROMPT.CFG, else default '{%u:%h} %p ~%$ '
    mov esi, prompt_cfg_path
    mov edi, prompt_dyn_fmt
    mov ecx, 160
    call prompt_load_first_line
    jnc .prc_done
    mov esi, prompt_default_fmt
    mov edi, prompt_dyn_fmt
    mov ecx, 159
.prc_fc:
    lodsb
    stosb
    test al, al
    jz .prc_done
    dec ecx
    jnz .prc_fc
    mov byte [edi], 0
.prc_done:
    popad
    ret

print_prompt:
    pushad
    call prompt_reload_cfgs
    mov esi, prompt_dyn_fmt
    mov byte [vga_attr], 0x07
.pp_loop:
    lodsb
    test al, al
    jz .pp_done
    cmp al, '%'
    je .pp_tok
    call print_char
    jmp .pp_loop
.pp_tok:
    lodsb
    test al, al
    jz .pp_done
    cmp al, '%'
    je .pp_lit_pct
    cmp al, 'u'
    je .pp_user
    cmp al, 'U'
    je .pp_user
    cmp al, 'h'
    je .pp_host
    cmp al, 'H'
    je .pp_host
    cmp al, 'p'
    je .pp_path
    cmp al, 'P'
    je .pp_path
    cmp al, '$'
    je .pp_priv
    ; Unknown token -> print verbatim
    push eax
    mov al, '%'
    call print_char
    pop eax
    call print_char
    jmp .pp_loop
.pp_lit_pct:
    mov al, '%'
    call print_char
    jmp .pp_loop
.pp_user:
    push esi
    mov byte [vga_attr], 0x0A       ; bright green user
    mov esi, cur_user
    cmp byte [esi], 0
    jne .pp_u_go
    mov esi, prompt_fallback_user
.pp_u_go:
    call print_string
    mov byte [vga_attr], 0x07
    pop esi
    jmp .pp_loop
.pp_host:
    push esi
    mov byte [vga_attr], 0x0B       ; bright cyan host
    mov esi, prompt_dyn_host
    call print_string
    mov byte [vga_attr], 0x07
    pop esi
    jmp .pp_loop
.pp_path:
    push esi
    push ebx
    mov byte [vga_attr], 0x0E       ; bright yellow path
    mov ebx, [cur_drive]
    mov al, 'A'
    add al, bl
    call print_char
    movzx eax, byte [drv_part_idx + ebx]
    cmp eax, 3
    ja .pp_path_colon
    add al, '0'
    call print_char
.pp_path_colon:
    mov al, ':'
    call print_char
    mov esi, cur_path
    call print_string
    mov byte [vga_attr], 0x07
    pop ebx
    pop esi
    jmp .pp_loop
.pp_priv:
    cmp dword [cur_is_admin], 0
    jne .pp_admin
    mov byte [vga_attr], 0x0A       ; green '$'
    mov al, '$'
    jmp .pp_priv_out
.pp_admin:
    mov byte [vga_attr], 0x0C       ; bright red '#'
    mov al, '#'
.pp_priv_out:
    call print_char
    mov byte [vga_attr], 0x07
    jmp .pp_loop
.pp_done:
    mov byte [vga_attr], 0x07
    popad
    ret

parse_args:
    push eax
    push ecx
    push esi
    push edi
    mov esi, LINE_BUF
    mov edi, argv
    xor ecx, ecx
.skip:
    mov al, [esi]
    test al, al
    jz .done
    cmp al, ' '
    je .skip_one
    cmp al, 9
    je .skip_one
    cmp ecx, 8
    jae .done
    mov [edi+ecx*4], esi
    inc ecx
.token:
    lodsb
    test al, al
    jz .done
    cmp al, ' '
    je .end_token
    cmp al, 9
    je .end_token
    jmp .token
.end_token:
    mov byte [esi-1], 0
    jmp .skip
.skip_one:
    inc esi
    jmp .skip
.done:
    mov [argc], ecx
    mov dword [argv+ecx*4], 0
    pop edi
    pop esi
    pop ecx
    pop eax
    ret

execute_command:
    push ebx
    push esi
    push edi
    mov esi, [argv]
    mov ebx, command_table
.loop:
    mov eax, [ebx]
    test eax, eax
    jz .unknown
    mov edi, eax
    call stricmp
    test eax, eax
    jnz .found
    add ebx, 8
    jmp .loop
.found:
    mov eax, [ebx+4]
    call eax
    pop edi
    pop esi
    pop ebx
    ret
.unknown:
    cmp byte [shell_no_auto], 0
    jne .no_auto
    call try_sph_autolaunch
    test eax, eax
    jnz .done
.no_auto:
    mov esi, msg_unknown
    call print_string
.done:
    pop edi
    pop esi
    pop ebx
    ret

require_fat32:
    cmp byte [fat_mounted], 1
    jne .not_ready
    cmp dword [bs_sectors_per_cluster], 0
    je .not_ready
    cmp dword [cluster_size], 0
    je .not_ready
    cmp dword [max_cluster], 2
    jb .not_ready
    clc
    ret
.not_ready:
    mov esi, msg_not_fat32_drv
    call print_string
    stc
    ret

