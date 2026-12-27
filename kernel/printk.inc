; SPDX-License-Identifier: Proprietary
; kernel/printk.inc - Kernel log ring buffer & formatting

; -----------------------------------------------------------------------------
;  Kernel log
; -----------------------------------------------------------------------------
dlog_putc:                          ; AL = character
    push eax
    push edi
    mov edi, [klog_len]
    cmp edi, KLOG_SIZE - 2
    jae .full
    mov [KLOG_BUF + edi], al
    inc edi
    mov [klog_len], edi
    mov byte [KLOG_BUF + edi], 0
.full:
    pop edi
    pop eax
    ret

dlog_puts:                          ; ESI = zero terminated string
    push eax
    push esi
.loop:
    lodsb
    test al, al
    jz .done
    call dlog_putc
    jmp .loop
.done:
    pop esi
    pop eax
    ret

dlog_u32:                           ; EAX = value
    pushad
    mov ebx, 10
    xor ecx, ecx
    test eax, eax
    jnz .digits
    mov al, '0'
    call dlog_putc
    popad
    ret
.digits:
    xor edx, edx
    div ebx
    add dl, '0'
    push edx
    inc ecx
    test eax, eax
    jnz .digits
.print:
    pop eax
    call dlog_putc
    loop .print
    popad
    ret

klog_print_tag:                     ; ESI = tag, BL = VGA attr
    push eax
    push esi
    mov al, 0x0F
    mov [vga_attr], al
    mov al, '['
    call print_char
    mov al, ' '
    call print_char
    mov [vga_attr], bl
    call print_string
    mov byte [vga_attr], 0x0F
    mov al, ' '
    call print_char
    mov al, ']'
    call print_char
    mov al, ' '
    call print_char
    mov byte [vga_attr], 0x07
    pop esi
    pop eax
    ret

klog_ok:                            ; ESI = message
    pushad
    mov ebx, 0x0A                   ; bright green
    push esi
    mov esi, kstr_ok
    call klog_print_tag
    pop esi
    call print_string
    mov al, 10
    call print_char
    popad
    ret

klog_info:                          ; ESI = message
    pushad
    mov ebx, 0x0B                   ; bright cyan
    push esi
    mov esi, kstr_info
    call klog_print_tag
    pop esi
    call print_string
    mov al, 10
    call print_char
    popad
    ret

klog_warn:                          ; ESI = message
    pushad
    mov ebx, 0x0E                   ; bright yellow
    push esi
    mov esi, kstr_warn
    call klog_print_tag
    pop esi
    call print_string
    mov al, 10
    call print_char
    popad
    ret

klog_fail:                          ; ESI = message
    pushad
    mov ebx, 0x0C                   ; bright red
    push esi
    mov esi, kstr_fail
    call klog_print_tag
    pop esi
    call print_string
    mov al, 10
    call print_char
    popad
    ret

kstr_ok:    db ' OK ', 0
kstr_info:  db 'INFO', 0
kstr_warn:  db 'WARN', 0
kstr_fail:  db 'FAIL', 0

dlog_msg:                           ; ESI = tag, EDI = message
    pushad
    mov [dm_tag], esi
    mov [dm_msg], edi
    ; 1. Write plain text to KLOG_BUF
    mov al, '['
    call dlog_putc
    mov esi, [dm_tag]
    call dlog_puts
    mov al, ']'
    call dlog_putc
    mov al, ' '
    call dlog_putc
    mov esi, [dm_msg]
    call dlog_puts
    mov al, 10
    call dlog_putc
    ; 2. Live Linux-style colorized echo on console
    mov esi, [dm_tag]
    mov bl, 0x0A                    ; default bright green
    mov al, [esi]
    cmp al, 'I'                     ; INFO
    je .c_info
    cmp al, 'W'                     ; WARN
    je .c_warn
    cmp al, 'E'                     ; ERR / ERROR
    je .c_err
    cmp al, 'F'                     ; FAIL
    je .c_err
    cmp al, 'D'                     ; DISK
    je .c_disk
    jmp .c_go
.c_info:
    mov bl, 0x0B                    ; bright cyan
    jmp .c_go
.c_warn:
    mov bl, 0x0E                    ; bright yellow
    jmp .c_go
.c_err:
    mov bl, 0x0C                    ; bright red
    jmp .c_go
.c_disk:
    mov bl, 0x0A                    ; bright green
.c_go:
    call klog_print_tag
    mov esi, [dm_msg]
    call print_string
    mov al, 10
    call print_char
    popad
    ret

log_drives:
    pushad
    xor ebx, ebx
.loop:
    cmp ebx, DRIVE_COUNT
    jae .done
    cmp byte [drv_type + ebx], DRV_TYPE_NONE
    je .next
    mov al, '['
    call dlog_putc
    mov esi, tag_disk
    call dlog_puts
    mov al, ']'
    call dlog_putc
    mov al, ' '
    call dlog_putc
    mov al, 'A'
    add al, bl
    call dlog_putc
    mov al, ':'
    call dlog_putc
    mov al, ' '
    call dlog_putc
    movzx eax, byte [drv_type + ebx]
    cmp eax, DRV_TYPE_AHCI
    je .ahci
    cmp eax, DRV_TYPE_USB
    je .usb
    mov esi, str_ata_short
    jmp .type
.ahci:
    mov esi, str_ahci_short
    jmp .type
.usb:
    mov esi, str_usb_short
.type:
    call dlog_puts
    mov al, ' '
    call dlog_putc
    mov esi, msg_log_sectors
    call dlog_puts
    mov eax, [drv_sectors + ebx*4]
    call dlog_u32
    mov al, 10
    call dlog_putc
.next:
    inc ebx
    jmp .loop
.done:
    popad
    ret

