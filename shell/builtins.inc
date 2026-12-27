; SPDX-License-Identifier: Proprietary
; shell/builtins.inc - Built-in shell commands

; =============================================================================
;  Basic commands
; =============================================================================
cmd_help:
    mov esi, msg_help
    call print_string
    ret

cmd_ver:
    mov esi, msg_version
    call print_string
    ret

cmd_echo:
    mov ecx, 1
.loop:
    cmp ecx, [argc]
    jae .done
    mov esi, [argv+ecx*4]
    call print_string
    inc ecx
    cmp ecx, [argc]
    jae .done
    mov al, ' '
    call print_char
    jmp .loop
.done:
    call print_nl
    ret


cmd_res:
    pushad
    cmp dword [argc], 2
    jb .usage
    mov esi, [argv+4]
    mov edi, str_res_1024
    call stricmp
    test eax, eax
    jnz .set_1024
    mov esi, [argv+4]
    mov edi, str_res_320
    call stricmp
    test eax, eax
    jnz .set_320
    mov esi, [argv+4]
    mov edi, str_res_text
    call stricmp
    test eax, eax
    jnz .set_320
.usage:
    mov esi, msg_res_usage
    call print_string
    popad
    ret
.set_1024:
    mov byte [vga_graphics_on], 0
    mov byte [con_1024_active], 0
    call vga_enter_1024
    cmp byte [vga_mode_1024], 0
    je .fail_1024
    mov byte [con_1024_active], 1
    mov byte [vga_graphics_on], 0
    call vga_clear
    mov esi, msg_res_1024_ok
    call print_string
    popad
    ret
.fail_1024:
    mov byte [vga_graphics_on], 0
    mov esi, msg_res_fail
    call print_string
    popad
    ret
.set_320:
    cmp byte [vga_mode_1024], 1
    jne .no_bga_off
    mov dx, 0x01CE
    mov ax, 4
    out dx, ax
    mov dx, 0x01CF
    xor ax, ax
    out dx, ax
.no_bga_off:
    call vbe_real_set_text
    mov byte [vga_mode_1024], 0
    mov byte [con_1024_active], 0
    mov byte [vga_graphics_on], 0
    call vga_clear
    mov esi, msg_res_320_ok
    call print_string
    popad
    ret

str_res_1024:    db '1024x768', 0
str_res_320:     db '320x200', 0
str_res_text:    db 'text', 0
msg_res_usage:   db 'Usage: res <1024x768 | 320x200>', 10, 0
msg_res_1024_ok: db 27, '[1;37m[ ', 27, '[1;32mOK', 27, '[1;37m ] ', 27, '[0mConsole resolution: 1024x768 (128x48)', 10, 0
msg_res_320_ok:  db 27, '[1;37m[ ', 27, '[1;32mOK', 27, '[1;37m ] ', 27, '[0mConsole mode: classic 80x25 (320x200 ready)', 10, 0
msg_res_fail:    db 27, '[1;37m[', 27, '[1;31mFAIL', 27, '[1;37m] ', 27, '[0mFailed to enter 1024x768 mode.', 10, 0

cmd_cls:
    call vga_clear
    ret

cmd_reboot:
    cli
    mov al, 0xFE
    out 0x64, al
.halt:
    hlt
    jmp .halt

cmd_halt:
    cli
.h:
    hlt
    jmp .h

