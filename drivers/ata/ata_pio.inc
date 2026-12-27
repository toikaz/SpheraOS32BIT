; SPDX-License-Identifier: Proprietary
; drivers/ata/ata_pio.inc - ATA PIO driver (PCI IDE & legacy)

; =============================================================================
;  ATA PIO Driver (supports PCI IDE BAR ports + legacy 0x1F0/0x170)
; =============================================================================
ata_init_channels:
    pushad
    xor ebp, ebp
.probe_loop:
    cmp ebp, 4
    jae .done
    cmp dword [drv_reg_count], DRIVE_COUNT
    jae .done

    mov eax, ebp
    call ata_get_channel_hw
    call ata_probe_hw
    jc .next

    mov ecx, [drv_reg_count]
    mov byte [drv_type + ecx], DRV_TYPE_ATA
    mov [drv_sectors + ecx*4], eax
    mov [drv_ata_base + ecx*2], dx
    mov [drv_ata_dev + ecx], bl
    inc dword [drv_reg_count]

.next:
    inc ebp
    jmp .probe_loop
.done:
    popad
    ret

ata_get_channel_hw:
    test eax, 2
    jnz .sec
    mov dx, [ide_pri_cmd]
    jmp .dev
.sec:
    mov dx, [ide_sec_cmd]
.dev:
    test eax, 1
    jnz .slave
    mov bl, 0xE0
    ret
.slave:
    mov bl, 0xF0
    ret

ata_probe_hw:
    push ebx
    push ecx
    push edx
    push edi
    mov [probe_base], dx
    mov [probe_dev], bl

    add dx, 6
    mov al, [probe_dev]
    out dx, al
    mov dx, [probe_base]
    call ata_delay_port

    mov dx, [probe_base]
    add dx, 7
    in al, dx
    cmp al, 0xFF
    je .no_drive
    test al, al
    jz .no_drive

    mov dx, [probe_base]
    add dx, 2
    xor al, al
    out dx, al
    inc dx
    out dx, al
    inc dx
    out dx, al
    inc dx
    out dx, al

    mov dx, [probe_base]
    add dx, 7
    mov al, 0xEC
    out dx, al
    mov dx, [probe_base]
    call ata_delay_port

    mov dx, [probe_base]
    add dx, 7
    in al, dx
    test al, al
    jz .no_drive

    mov ecx, 200000
.wait_id:
    mov dx, [probe_base]
    add dx, 7
    in al, dx
    test al, 0x80
    jnz .next_wait
    test al, 0x01
    jnz .no_drive
    test al, 0x20
    jnz .no_drive
    test al, 0x08
    jnz .read_id
.next_wait:
    pause
    loop .wait_id
    jmp .no_drive

.read_id:
    mov dx, [probe_base]
    mov edi, SECTOR_BUF
    mov ecx, 256
    rep insw

    mov eax, [SECTOR_BUF + 120]
    test eax, eax
    jnz .have_sec
    mov eax, 1
.have_sec:
    pop edi
    pop edx
    pop ecx
    pop ebx
    clc
    ret

.no_drive:
    pop edi
    pop edx
    pop ecx
    pop ebx
    stc
    ret

ata_delay_port:
    push eax
    push edx
    add dx, 7
    in al, dx
    in al, dx
    in al, dx
    in al, dx
    pop edx
    pop eax
    ret

ata_pio_read_slot:
    pushad
    mov [io_lba], eax
    mov [io_buf], edi
    movzx edx, word [drv_ata_base + ebx*2]
    mov [io_base], edx
    mov al, [drv_ata_dev + ebx]
    mov [io_dev], al

    mov ecx, 500000
.wait_idle:
    mov dx, [io_base]
    add dx, 7
    in al, dx
    test al, 0x80
    jz .prog_tf
    pause
    loop .wait_idle
    jmp .error

.prog_tf:
    mov eax, [io_lba]
    shr eax, 24
    and al, 0x0F
    or al, [io_dev]
    mov dx, [io_base]
    add dx, 6
    out dx, al

    mov dx, [io_base]
    add dx, 2
    mov al, 1
    out dx, al

    mov dx, [io_base]
    add dx, 3
    mov eax, [io_lba]
    out dx, al

    mov dx, [io_base]
    add dx, 4
    mov eax, [io_lba]
    shr eax, 8
    out dx, al

    mov dx, [io_base]
    add dx, 5
    mov eax, [io_lba]
    shr eax, 16
    out dx, al

    mov dx, [io_base]
    add dx, 7
    mov al, 0x20
    out dx, al

    mov dx, [io_base]
    call ata_delay_port

    mov ecx, 1000000
.wait:
    mov dx, [io_base]
    add dx, 7
    in al, dx
    test al, 0x80
    jnz .next
    test al, 0x01
    jnz .error
    test al, 0x20
    jnz .error
    test al, 0x08
    jnz .ready
.next:
    pause
    loop .wait
    jmp .error
.ready:
    mov dx, [io_base]
    mov ecx, 256
    mov edi, [io_buf]
    rep insw
    popad
    clc
    ret
.error:
    popad
    stc
    ret

ata_pio_write_slot:
    pushad
    mov [io_lba], eax
    mov [io_buf], edi
    movzx edx, word [drv_ata_base + ebx*2]
    mov [io_base], edx
    mov al, [drv_ata_dev + ebx]
    mov [io_dev], al

    mov ecx, 500000
.wait_idle:
    mov dx, [io_base]
    add dx, 7
    in al, dx
    test al, 0x80
    jz .prog_tf
    pause
    loop .wait_idle
    jmp .error

.prog_tf:
    mov eax, [io_lba]
    shr eax, 24
    and al, 0x0F
    or al, [io_dev]
    mov dx, [io_base]
    add dx, 6
    out dx, al

    mov dx, [io_base]
    add dx, 2
    mov al, 1
    out dx, al

    mov dx, [io_base]
    add dx, 3
    mov eax, [io_lba]
    out dx, al

    mov dx, [io_base]
    add dx, 4
    mov eax, [io_lba]
    shr eax, 8
    out dx, al

    mov dx, [io_base]
    add dx, 5
    mov eax, [io_lba]
    shr eax, 16
    out dx, al

    mov dx, [io_base]
    add dx, 7
    mov al, 0x30
    out dx, al

    mov dx, [io_base]
    call ata_delay_port

    mov ecx, 1000000
.wait:
    mov dx, [io_base]
    add dx, 7
    in al, dx
    test al, 0x80
    jnz .next
    test al, 0x01
    jnz .error
    test al, 0x20
    jnz .error
    test al, 0x08
    jnz .ready
.next:
    pause
    loop .wait
    jmp .error
.ready:
    mov dx, [io_base]
    mov ecx, 256
    mov esi, [io_buf]
    rep outsw

    mov dx, [io_base]
    call ata_delay_port

    mov ecx, 1000000
.wait_done:
    mov dx, [io_base]
    add dx, 7
    in al, dx
    test al, 0x80
    jz .check_err
    pause
    loop .wait_done
    jmp .error
.check_err:
    test al, 0x21
    jnz .error
    popad
    clc
    ret
.error:
    popad
    stc
    ret

ata_pio_flush_slot:
    pushad
    movzx edx, word [drv_ata_base + ebx*2]
    test edx, edx
    jz .done
    add dx, 7
    mov al, 0xE7
    out dx, al
    sub dx, 7
    call ata_delay_port
    mov ecx, 1000000
.wait:
    push edx
    add dx, 7
    in al, dx
    pop edx
    test al, 0x80
    jz .done
    pause
    loop .wait
.done:
    popad
    ret

