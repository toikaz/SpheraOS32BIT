; SPDX-License-Identifier: Proprietary
; drivers/usb/storage.inc - Storage subsystem PCI scan & init

; =============================================================================
;  Storage Subsystem: PCI Scan + AHCI (SATA) + ATA PIO + USB MSD + Unified I/O
; =============================================================================

storage_init:
    pushad
    mov edi, drv_type
    mov ecx, 8
    xor al, al
    rep stosb

    mov edi, drv_sectors
    mov ecx, 8
    xor eax, eax
    rep stosd

    mov edi, drv_part_lba
    mov ecx, 8
    xor eax, eax
    rep stosd

    mov dword [drv_reg_count], 0
    mov dword [pci_ctrl_count], 0
    mov dword [ahci_abar], 0
    mov dword [usb_msd_present], 0

    mov word [ide_pri_cmd], 0x1F0
    mov word [ide_pri_ctrl], 0x3F6
    mov word [ide_sec_cmd], 0x170
    mov word [ide_sec_ctrl], 0x376

    call pci_scan_storage

    mov al, '['
    call dlog_putc
    mov esi, tag_pci
    call dlog_puts
    mov al, ']'
    call dlog_putc
    mov al, ' '
    call dlog_putc
    mov esi, msg_log_ctrl
    call dlog_puts
    mov eax, [pci_ctrl_count]
    call dlog_u32
    mov al, 10
    call dlog_putc

    cmp dword [ahci_abar], 0
    je .try_ata
    call ahci_init_controller

.try_ata:
    call ata_init_channels
    ; call usb_storage_init ; disabled: UHCI reset kills BIOS USB Legacy keyboard
    ; call ehci_storage_init ; disabled: hangs on legacy EHCI without BIOS handoff

    mov dword [cur_drive], 0

    ; Use disk selected via TAB menu in stage2.asm ([0x600C] = index 0..7)
    cmp dword [0x6000], 0x30323845  ; verify E820 header magic
    jne .auto_first
    mov ebx, [0x600C]
    cmp ebx, DRIVE_COUNT
    jae .auto_first
    cmp byte [drv_type + ebx], DRV_TYPE_NONE
    jne .found_first

.auto_first:
    xor ebx, ebx
.find_first:
    cmp ebx, DRIVE_COUNT
    jae .done
    cmp byte [drv_type + ebx], DRV_TYPE_NONE
    jne .found_first
    inc ebx
    jmp .find_first
.found_first:
    mov [cur_drive], ebx
.done:
    popad
    ret

pci_scan_storage:
    pushad
    xor ebx, ebx                    ; BH = bus (0..255), BL = slot (0..31)
.bus_loop:
    xor bl, bl
.slot_loop:
    xor ecx, ecx                    ; CH = func (0..7)
.func_loop:
    mov cl, 0x00
    call storage_pci_make_addr
    call storage_pci_read32
    cmp eax, 0xFFFFFFFF
    je .next_func
    mov [pci_tmp_ven_dev], eax

    mov cl, 0x08
    call storage_pci_make_addr
    call storage_pci_read32
    mov [pci_tmp_class], eax

    shr eax, 24
    cmp al, 0x01
    jne .check_multifunc

    mov edx, [pci_ctrl_count]
    cmp edx, 16
    jae .check_multifunc
    mov [pci_ctrl_bus + edx], bh
    mov [pci_ctrl_slot + edx], bl
    mov [pci_ctrl_func + edx], ch
    mov eax, [pci_tmp_class]
    shr eax, 16
    and al, 0xFF
    mov [pci_ctrl_sub + edx], al
    mov eax, [pci_tmp_class]
    shr eax, 8
    and al, 0xFF
    mov [pci_ctrl_pif + edx], al
    mov eax, [pci_tmp_ven_dev]
    mov [pci_ctrl_vendev + edx*4], eax
    inc dword [pci_ctrl_count]

.check_multifunc:
    test ch, ch
    jnz .next_func
    mov cl, 0x0C
    call storage_pci_make_addr
    call storage_pci_read32
    test eax, 0x00800000
    jz .next_slot
.next_func:
    inc ch
    cmp ch, 8
    jb .func_loop
.next_slot:
    inc bl
    cmp bl, 32
    jb .slot_loop
    inc bh
    jnz .bus_loop

    xor esi, esi
.cfg_loop:
    cmp esi, [pci_ctrl_count]
    jae .scan_done

    mov bh, [pci_ctrl_bus + esi]
    mov bl, [pci_ctrl_slot + esi]
    mov ch, [pci_ctrl_func + esi]
    mov al, [pci_ctrl_sub + esi]

    cmp al, 0x06                    ; SATA
    jne .cfg_check_ide
    cmp byte [pci_ctrl_pif + esi], 0x01
    jne .cfg_next

    push ebx
    mov cl, 0x04
    call storage_pci_make_addr
    push eax
    call storage_pci_read32
    or eax, 0x00000006
    mov ebx, eax
    pop eax
    call storage_pci_write32
    pop ebx

    mov cl, 0x24
    call storage_pci_make_addr
    call storage_pci_read32
    and eax, 0xFFFFFFF0
    test eax, eax
    jz .cfg_next
    mov [pci_ctrl_bar + esi*4], eax
    cmp dword [ahci_abar], 0
    jne .cfg_next
    mov [ahci_abar], eax
    jmp .cfg_next

.cfg_check_ide:
    cmp al, 0x01                    ; IDE
    jne .cfg_next

    push ebx
    mov cl, 0x04
    call storage_pci_make_addr
    push eax
    call storage_pci_read32
    or eax, 0x00000005
    mov ebx, eax
    pop eax
    call storage_pci_write32
    pop ebx

    mov cl, 0x10
    call storage_pci_make_addr
    call storage_pci_read32
    mov [pci_ctrl_bar + esi*4], eax
    test eax, 1
    jz .ide_bar2
    and eax, 0xFFFC
    cmp eax, 0x100
    jb .ide_bar2
    mov [ide_pri_cmd], ax
    mov cl, 0x14
    call storage_pci_make_addr
    call storage_pci_read32
    and eax, 0xFFFC
    cmp eax, 0x100
    jb .ide_bar2
    add ax, 2
    mov [ide_pri_ctrl], ax

.ide_bar2:
    mov cl, 0x18
    call storage_pci_make_addr
    call storage_pci_read32
    test eax, 1
    jz .cfg_next
    and eax, 0xFFFC
    cmp eax, 0x100
    jb .cfg_next
    mov [ide_sec_cmd], ax
    mov cl, 0x1C
    call storage_pci_make_addr
    call storage_pci_read32
    and eax, 0xFFFC
    cmp eax, 0x100
    jb .cfg_next
    add ax, 2
    mov [ide_sec_ctrl], ax

.cfg_next:
    inc esi
    jmp .cfg_loop

.scan_done:
    popad
    ret

