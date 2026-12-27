; SPDX-License-Identifier: Proprietary
; arch/x86/boot/disk.inc - BIOS disk scanner & filesystem detection

;----------------------------------------------------------------------
; scan_disks: probes BIOS hard drives 0x80..0x87 into DRV_LIST
;----------------------------------------------------------------------
scan_disks:
    mov byte [drv_count], 0
    mov dl, 0x80
.sd_loop:
    cmp dl, 0x88
    jae .sd_done
    push dx

    ; Check LBA extensions present
    mov ah, 0x41
    mov bx, 0x55AA
    int 0x13
    jc .sd_next
    cmp bx, 0xAA55
    jne .sd_next

    ; Get total sectors via INT 13h AH=48h
    pop dx
    push dx
    mov si, EDP_ADDR
    mov word [si], 0x1A
    mov ah, 0x48
    int 0x13
    jc .sd_next

    ; sectors_lo = [EDP_ADDR+16], sectors_hi = [EDP_ADDR+20]
    ; mib = sectors >> 11
    mov eax, [EDP_ADDR + 16]
    mov ebx, [EDP_ADDR + 20]
    shrd eax, ebx, 11                ; eax = size in MiB
    mov [tmp_mib], eax

    ; Read LBA 0 into BOUNCE_SEG:0 for FS detection
    pop dx
    push dx
    mov [drv], dl
    mov word [dap_cnt], 1
    mov word [dap_off], 0
    mov word [dap_seg], BOUNCE_SEG
    mov dword [dap_lba], 0
    mov dword [dap_lba+4], 0
    mov si, dap
    mov ah, 0x42
    int 0x13
    jc .sd_fs_raw

    call detect_fs
    jmp .sd_store
.sd_fs_raw:
    xor al, al                       ; FS_RAW

.sd_store:
    pop dx
    movzx bx, byte [drv_count]
    shl bx, 3
    add bx, DRV_LIST
    mov [bx], dl                     ; BIOS drive
    mov [bx+1], al                   ; FS ID
    mov ecx, [tmp_mib]
    mov [bx+4], ecx                  ; MiB
    inc byte [drv_count]
    inc dl
    jmp .sd_loop

.sd_next:
    pop dx
    inc dl
    jmp .sd_loop
.sd_done:
    ret


;----------------------------------------------------------------------
; detect_fs: inspects LBA 0 at BOUNCE_SEG:0
; Returns AL = 0:RAW, 1:FAT32, 2:FAT16, 3:FAT12, 4:NTFS, 5:ext, 6:GPT
;----------------------------------------------------------------------
detect_fs:
    push es
    mov ax, BOUNCE_SEG
    mov es, ax

    ; Superfloppy signatures
    cmp dword [es:0x52], 0x33544146  ; "FAT3"
    je .fs_fat32
    cmp dword [es:0x36], 0x31544146  ; "FAT1"
    jne .chk_ntfs
    cmp byte [es:0x3A], '6'
    je .fs_fat16
    cmp byte [es:0x3A], '2'
    je .fs_fat12
.chk_ntfs:
    cmp dword [es:0x03], 0x5346544E  ; "NTFS"
    je .fs_ntfs

    ; MBR partition table (scan 4 entries at 0x1BE..0x1EE)
    cmp word [es:0x1FE], 0xAA55
    jne .fs_raw
    mov bx, 0x1BE
    mov cx, 4
.mbr_l:
    mov al, [es:bx+4]                ; partition type
    cmp al, 0x0B
    je .fs_fat32
    cmp al, 0x0C
    je .fs_fat32
    cmp al, 0x06
    je .fs_fat16
    cmp al, 0x0E
    je .fs_fat16
    cmp al, 0x04
    je .fs_fat16
    cmp al, 0x01
    je .fs_fat12
    cmp al, 0x07
    je .fs_ntfs
    cmp al, 0x83
    je .fs_ext
    cmp al, 0xEE
    je .fs_gpt
    add bx, 16
    loop .mbr_l

.fs_raw:
    xor al, al
    jmp .fs_ret
.fs_fat32:
    mov al, 1
    jmp .fs_ret
.fs_fat16:
    mov al, 2
    jmp .fs_ret
.fs_fat12:
    mov al, 3
    jmp .fs_ret
.fs_ntfs:
    mov al, 4
    jmp .fs_ret
.fs_ext:
    mov al, 5
    jmp .fs_ret
.fs_gpt:
    mov al, 6
.fs_ret:
    pop es
    ret


