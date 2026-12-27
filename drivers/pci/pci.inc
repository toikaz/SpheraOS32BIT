; SPDX-License-Identifier: Proprietary
; drivers/pci/pci.inc - PCI configuration space access (0xCF8/0xCFC)

; =============================================================================
;  PCI Configuration Space Access (ports 0xCF8 / 0xCFC)
; =============================================================================
storage_pci_read32:
    push edx
    or eax, 0x80000000
    mov dx, 0xCF8
    out dx, eax
    mov dx, 0xCFC
    in eax, dx
    pop edx
    ret

storage_pci_write32:
    push edx
    or eax, 0x80000000
    mov dx, 0xCF8
    out dx, eax
    mov dx, 0xCFC
    mov eax, ebx
    out dx, eax
    pop edx
    ret

storage_pci_make_addr:
    movzx eax, bh
    shl eax, 16
    movzx edx, bl
    and edx, 0x1F
    shl edx, 11
    or eax, edx
    movzx edx, ch
    and edx, 0x07
    shl edx, 8
    or eax, edx
    movzx edx, cl
    and edx, 0xFC
    or eax, edx
    ret

