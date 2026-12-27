; SPDX-License-Identifier: Proprietary
; drivers/ata/ahci.inc - AHCI (SATA) driver

; =============================================================================
;  AHCI (SATA) Driver
; =============================================================================

ahci_init_controller:
    pushad
    mov esi, [ahci_abar]
    test esi, esi
    jz .done

    mov eax, [esi + 0x04]
    or eax, 0x80000000
    mov [esi + 0x04], eax

    mov eax, [esi + 0x0C]
    mov [ahci_pi], eax

    xor ecx, ecx
.port_loop:
    cmp ecx, 32
    jae .done
    cmp dword [drv_reg_count], DRIVE_COUNT
    jae .done

    bt [ahci_pi], ecx
    jnc .next_port

    mov edi, ecx
    shl edi, 7
    add edi, 0x100
    add edi, esi

    mov eax, [edi + 0x28]
    mov edx, eax
    and edx, 0x0F
    cmp edx, 3
    jne .next_port
    shr eax, 8
    and eax, 0x0F
    cmp eax, 1
    jne .next_port

    mov eax, [edi + 0x24]
    cmp eax, 0xEB140101
    je .next_port

    mov ebx, [drv_reg_count]
    mov [drv_ahci_port + ebx], cl
    mov [drv_ahci_mmio + ebx*4], edi

    call ahci_stop_cmd

    mov eax, ebx
    imul eax, AHCI_PORT_STRIDE
    add eax, AHCI_MEM_BASE
    mov [drv_ahci_mem + ebx*4], eax

    push edi
    mov edi, eax
    push ecx
    mov ecx, AHCI_PORT_STRIDE
    xor al, al
    rep stosb
    pop ecx
    pop edi

    mov eax, [drv_ahci_mem + ebx*4]
    mov [edi + 0x00], eax
    mov dword [edi + 0x04], 0
    add eax, 0x400
    mov [edi + 0x08], eax
    mov dword [edi + 0x0C], 0

    mov dword [edi + 0x30], 0xFFFFFFFF
    mov dword [edi + 0x10], 0xFFFFFFFF

    call ahci_start_cmd

    push ecx
    push esi
    mov eax, SECTOR_BUF
    call ahci_identify_slot
    pop esi
    pop ecx
    jc .next_port

    mov eax, [SECTOR_BUF + 200]
    cmp dword [SECTOR_BUF + 204], 0
    je .check_lba48_low
    mov eax, 0xFFFFFFFF
    jmp .store_ahci_drv
.check_lba48_low:
    test eax, eax
    jnz .store_ahci_drv
    mov eax, [SECTOR_BUF + 120]
    test eax, eax
    jnz .store_ahci_drv
    mov eax, 1

.store_ahci_drv:
    mov byte [drv_type + ebx], DRV_TYPE_AHCI
    mov [drv_sectors + ebx*4], eax
    inc dword [drv_reg_count]

.next_port:
    inc ecx
    jmp .port_loop

.done:
    popad
    ret

ahci_stop_cmd:
    push eax
    push ecx
    mov eax, [edi + 0x18]
    and eax, ~0x00000011
    mov [edi + 0x18], eax
    mov ecx, 500000
.wait:
    mov eax, [edi + 0x18]
    test eax, 0x0000C000
    jz .ok
    pause
    loop .wait
.ok:
    pop ecx
    pop eax
    ret

ahci_start_cmd:
    push eax
    push ecx
    mov ecx, 500000
.wait_cr:
    mov eax, [edi + 0x18]
    test eax, 0x00008000
    jz .ready
    pause
    loop .wait_cr
.ready:
    mov eax, [edi + 0x18]
    or eax, 0x00000010
    mov [edi + 0x18], eax
    or eax, 0x00000001
    mov [edi + 0x18], eax
    pop ecx
    pop eax
    ret

ahci_identify_slot:
    pushad
    mov [ahci_io_buf], eax
    mov edi, [drv_ahci_mmio + ebx*4]
    mov esi, [drv_ahci_mem + ebx*4]

    mov ecx, 500000
.wait_rdy:
    mov eax, [edi + 0x20]
    test eax, 0x88
    jz .build_cmd
    pause
    loop .wait_rdy
    jmp .fail

.build_cmd:
    mov dword [edi + 0x10], 0xFFFFFFFF
    mov dword [edi + 0x30], 0xFFFFFFFF

    mov dword [esi + 0], 0x00010005
    mov dword [esi + 4], 0
    lea eax, [esi + 0x500]
    mov [esi + 8], eax
    mov dword [esi + 12], 0

    push edi
    lea edi, [esi + 0x500]
    mov ecx, 64
    xor eax, eax
    rep stosd
    pop edi

    lea edx, [esi + 0x500]
    mov byte [edx + 0], 0x27
    mov byte [edx + 1], 0x80
    mov byte [edx + 2], 0xEC

    mov eax, [ahci_io_buf]
    mov [edx + 0x80], eax
    mov dword [edx + 0x84], 0
    mov dword [edx + 0x8C], 511

    mov dword [edi + 0x38], 1

    mov ecx, 2000000
.wait_ci:
    mov eax, [edi + 0x10]
    test eax, 0x40000000
    jnz .fail
    mov eax, [edi + 0x38]
    test eax, 1
    jz .done
    pause
    loop .wait_ci
    jmp .fail

.done:
    mov eax, [edi + 0x20]
    test eax, 0x01
    jnz .fail
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

ahci_rw_sector:
    pushad
    mov [ahci_io_lba], eax
    mov [ahci_io_buf], edi
    mov [ahci_io_dir], dl

    mov edi, [drv_ahci_mmio + ebx*4]
    mov esi, [drv_ahci_mem + ebx*4]

    mov ecx, 1000000
.wait_rdy:
    mov eax, [edi + 0x20]
    test eax, 0x88
    jz .build_cmd
    pause
    loop .wait_rdy
    jmp .fail

.build_cmd:
    mov dword [edi + 0x10], 0xFFFFFFFF
    mov dword [edi + 0x30], 0xFFFFFFFF

    mov eax, 0x00010005
    cmp byte [ahci_io_dir], 0
    je .hdr_dir_ok
    or eax, 0x00000040
.hdr_dir_ok:
    mov [esi + 0], eax
    mov dword [esi + 4], 0
    lea eax, [esi + 0x500]
    mov [esi + 8], eax
    mov dword [esi + 12], 0

    push edi
    lea edi, [esi + 0x500]
    mov ecx, 64
    xor eax, eax
    rep stosd
    pop edi

    lea edx, [esi + 0x500]
    mov byte [edx + 0], 0x27
    mov byte [edx + 1], 0x80
    cmp byte [ahci_io_dir], 0
    je .cmd_read
    mov byte [edx + 2], 0x35
    jmp .cmd_lba
.cmd_read:
    mov byte [edx + 2], 0x25
.cmd_lba:
    mov eax, [ahci_io_lba]
    mov [edx + 4], al
    shr eax, 8
    mov [edx + 5], al
    shr eax, 8
    mov [edx + 6], al
    mov byte [edx + 7], 0x40
    mov eax, [ahci_io_lba]
    shr eax, 24
    mov [edx + 8], al
    mov word [edx + 12], 1

    mov eax, [ahci_io_buf]
    mov [edx + 0x80], eax
    mov dword [edx + 0x84], 0
    mov dword [edx + 0x8C], 511

    mov dword [edi + 0x38], 1

    mov ecx, 2000000
.wait_ci:
    mov eax, [edi + 0x10]
    test eax, 0x40000000
    jnz .fail
    mov eax, [edi + 0x38]
    test eax, 1
    jz .done
    pause
    loop .wait_ci
    jmp .fail

.done:
    mov eax, [edi + 0x20]
    test eax, 0x01
    jnz .fail
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

ahci_flush_slot:
    pushad
    mov edi, [drv_ahci_mmio + ebx*4]
    mov esi, [drv_ahci_mem + ebx*4]

    mov ecx, 1000000
.wait_rdy:
    mov eax, [edi + 0x20]
    test eax, 0x88
    jz .build_cmd
    pause
    loop .wait_rdy
    jmp .done

.build_cmd:
    mov dword [edi + 0x10], 0xFFFFFFFF
    mov dword [edi + 0x30], 0xFFFFFFFF

    mov dword [esi + 0], 0x00000005
    mov dword [esi + 4], 0
    lea eax, [esi + 0x500]
    mov [esi + 8], eax
    mov dword [esi + 12], 0

    push edi
    lea edi, [esi + 0x500]
    mov ecx, 64
    xor eax, eax
    rep stosd
    pop edi

    lea edx, [esi + 0x500]
    mov byte [edx + 0], 0x27
    mov byte [edx + 1], 0x80
    mov byte [edx + 2], 0xEA
    mov byte [edx + 7], 0x40

    mov dword [edi + 0x38], 1
    mov ecx, 2000000
.wait_ci:
    mov eax, [edi + 0x38]
    test eax, 1
    jz .done
    pause
    loop .wait_ci
.done:
    popad
    ret

