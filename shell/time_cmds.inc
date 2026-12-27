; SPDX-License-Identifier: Proprietary
; shell/time_cmds.inc - DATE / TIME RTC commands

; -----------------------------------------------------------------------------
; cmd_date / cmd_time
; -----------------------------------------------------------------------------
cmd_date:
    call rtc_read
    movzx eax, byte [rtc_day]
    call print_u32
    mov al, '.'
    call print_char
    movzx eax, byte [rtc_month]
    call print_u32
    mov al, '.'
    call print_char
    movzx eax, word [rtc_year]
    call print_u32
    call print_nl
    ret

cmd_time:
    call rtc_read
    movzx eax, byte [rtc_hour]
    call print_u32
    mov al, ':'
    call print_char
    movzx eax, byte [rtc_min]
    call print_u32
    mov al, ':'
    call print_char
    movzx eax, byte [rtc_sec]
    call print_u32
    call print_nl
    ret

rtc_read:
    pushad
.wait:
    mov al, 0x0A
    out 0x70, al
    in al, 0x71
    test al, 0x80
    jnz .wait

    mov al, 0x00
    out 0x70, al
    in al, 0x71
    mov [rtc_sec], al
    mov al, 0x02
    out 0x70, al
    in al, 0x71
    mov [rtc_min], al
    mov al, 0x04
    out 0x70, al
    in al, 0x71
    mov [rtc_hour], al
    mov al, 0x07
    out 0x70, al
    in al, 0x71
    mov [rtc_day], al
    mov al, 0x08
    out 0x70, al
    in al, 0x71
    mov [rtc_month], al
    mov al, 0x09
    out 0x70, al
    in al, 0x71
    mov [rtc_year], al
    mov al, 0x32
    out 0x70, al
    in al, 0x71
    mov [rtc_century], al

    mov al, 0x0B
    out 0x70, al
    in al, 0x71
    test al, 0x04
    jnz .binary
    mov al, [rtc_sec]
    call bcd_to_bin
    mov [rtc_sec], al
    mov al, [rtc_min]
    call bcd_to_bin
    mov [rtc_min], al
    mov al, [rtc_hour]
    call bcd_to_bin
    mov [rtc_hour], al
    mov al, [rtc_day]
    call bcd_to_bin
    mov [rtc_day], al
    mov al, [rtc_month]
    call bcd_to_bin
    mov [rtc_month], al
    mov al, [rtc_year]
    call bcd_to_bin
    mov [rtc_year], al
    mov al, [rtc_century]
    call bcd_to_bin
    mov [rtc_century], al
.binary:
    movzx eax, byte [rtc_year]
    movzx edx, byte [rtc_century]
    imul edx, 100
    add eax, edx
    mov [rtc_year], ax
    popad
    ret

bcd_to_bin:
    push edx
    movzx eax, al
    mov edx, eax
    shr edx, 4
    imul edx, 10
    and eax, 0x0F
    add eax, edx
    pop edx
    ret

