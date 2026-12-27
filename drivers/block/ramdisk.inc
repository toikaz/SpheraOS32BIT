; SPDX-License-Identifier: Proprietary
; drivers/block/ramdisk.inc - INITFS RAM disk block device (DRV_TYPE_RAM)
;
; Backing store: INITFS_RAM_BASE (default 0x0C000000 = 192 MiB)
; Default size:  INITFS_DEF_MB   (64 MiB; fits in 256 MiB RAM)
; Register contract matches block.inc:
;   read:  EBX = drive idx, EAX = raw LBA, EDI = 512B dst buffer -> CF=0/1
;   write: EBX = drive idx, EAX = raw LBA, EDI = 512B src buffer -> CF=0/1

ramdisk_read_sector:
    push esi
    push edi
    push ecx
    push eax
    cmp eax, [drv_sectors + ebx*4]
    jae .oob
    shl eax, 9
    add eax, [ramdisk_base]
    mov esi, eax
    mov ecx, 128
    rep movsd
    pop eax
    pop ecx
    pop edi
    pop esi
    clc
    ret
.oob:
    pop eax
    pop ecx
    pop edi
    pop esi
    stc
    ret

ramdisk_write_sector:
    push esi
    push edi
    push ecx
    push eax
    cmp eax, [drv_sectors + ebx*4]
    jae .oob
    mov esi, edi                ; src = caller's EDI buffer
    shl eax, 9
    add eax, [ramdisk_base]
    mov edi, eax
    mov ecx, 128
    rep movsd
    pop eax
    pop ecx
    pop edi
    pop esi
    clc
    ret
.oob:
    pop eax
    pop ecx
    pop edi
    pop esi
    stc
    ret

; Create or resize RAM disk slot.
; Input: EAX = size in MiB (0 -> INITFS_DEF_MB)
; Output: EAX = drive index (0..DRIVE_COUNT-1), CF=1 if no free slot
ramdisk_init_mb:
    push ebx
    push ecx
    push edi
    push esi

    test eax, eax
    jnz .have_mb
    mov eax, INITFS_DEF_MB
.have_mb:
    mov ebp, eax                ; EBP = size in MiB

    ; Reuse existing RAM disk slot if present
    xor ebx, ebx
.find_existing:
    cmp ebx, DRIVE_COUNT
    jae .find_free
    cmp byte [drv_type + ebx], DRV_TYPE_RAM
    je .got_slot
    inc ebx
    jmp .find_existing

.find_free:
    xor ebx, ebx
.free_loop:
    cmp ebx, DRIVE_COUNT
    jae .no_slot
    cmp byte [drv_type + ebx], DRV_TYPE_NONE
    je .got_slot
    inc ebx
    jmp .free_loop

.got_slot:
    mov dword [ramdisk_base], INITFS_RAM_BASE
    mov byte [drv_type + ebx], DRV_TYPE_RAM
    mov [ramdisk_slot], ebx
    mov eax, ebp
    shl eax, 11                 ; MiB -> 512B sectors
    mov [drv_sectors + ebx*4], eax
    mov dword [drv_part_lba + ebx*4], 0
    mov byte [drv_part_idx + ebx], 0xFF

    ; Zero first 64 sectors (32 KiB) so old FS signatures are cleared
    mov edi, INITFS_RAM_BASE
    xor eax, eax
    mov ecx, (64 * 128)
    rep stosd

    mov eax, ebx
    pop esi
    pop edi
    pop ecx
    pop ebx
    clc
    ret

.no_slot:
    pop esi
    pop edi
    pop ecx
    pop ebx
    stc
    ret
