; SPDX-License-Identifier: Proprietary
; drivers/block/block.inc - Unified block device dispatch layer

; =============================================================================
;  Unified Block Device Layer (dispatches to AHCI, ATA PIO, or USB MSD)
; =============================================================================

; Dispatch to the correct sector backend.  ECX is used as scratch to hold the
; drive type, so it must be saved: callers such as read_cluster/write_cluster
; keep their sector loop counter in ECX across these calls.
disk_read_sector_raw:
    cmp ebx, DRIVE_COUNT
    jae .err
    push ecx
    mov cl, [drv_type + ebx]
    cmp cl, DRV_TYPE_AHCI
    je .ahci
    cmp cl, DRV_TYPE_ATA
    je .ata
    cmp cl, DRV_TYPE_USB
    je .usb
    pop ecx
.err:
    stc
    ret
.ahci:
    push edx
    xor dl, dl
    call ahci_rw_sector
    pop edx
    jmp .done
.ata:
    call ata_pio_read_slot
    jmp .done
.usb:
    cmp dword [ehci_msd_present], 0
    jne .usb_ehci
    call usb_msd_read_sector
    jmp .done
.usb_ehci:
    call ehci_msd_read_sector
.done:
    pop ecx
    ret

disk_write_sector_raw:
    cmp ebx, DRIVE_COUNT
    jae .err
    push ecx
    mov cl, [drv_type + ebx]
    cmp cl, DRV_TYPE_AHCI
    je .ahci
    cmp cl, DRV_TYPE_ATA
    je .ata
    cmp cl, DRV_TYPE_USB
    je .usb
    pop ecx
.err:
    stc
    ret
.ahci:
    push edx
    mov dl, 1
    call ahci_rw_sector
    pop edx
    jmp .done
.ata:
    call ata_pio_write_slot
    jmp .done
.usb:
    cmp dword [ehci_msd_present], 0
    jne .usb_ehci
    call usb_msd_write_sector
    jmp .done
.usb_ehci:
    call ehci_msd_write_sector
.done:
    pop ecx
    ret

disk_flush_drive:
    cmp ebx, DRIVE_COUNT
    jae .done
    push ecx
    mov cl, [drv_type + ebx]
    cmp cl, DRV_TYPE_AHCI
    je .ahci
    cmp cl, DRV_TYPE_ATA
    je .ata
    pop ecx
.done:
    ret
.ahci:
    call ahci_flush_slot
    jmp .fin
.ata:
    call ata_pio_flush_slot
.fin:
    pop ecx
    ret

ata_read_sector:
    push ebx
    mov ebx, [cur_drive]
    add eax, [drv_part_lba + ebx*4]
    call disk_read_sector_raw
    pop ebx
    ret

ata_write_sector:
    push ebx
    mov ebx, [cur_drive]
    add eax, [drv_part_lba + ebx*4]
    call disk_write_sector_raw
    pop ebx
    ret

ata_flush:
    push ebx
    mov ebx, [cur_drive]
    call disk_flush_drive
    pop ebx
    ret

