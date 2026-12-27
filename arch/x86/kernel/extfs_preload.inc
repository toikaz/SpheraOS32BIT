; SPDX-License-Identifier: Proprietary
; arch/x86/kernel/extfs_preload.inc - BIOS int 13h real-mode ExtFS preloader

; =============================================================================
;  BIOS int 13h preloader for ExtFS (LBA 1104 -> 0x06000000)
;  Placed in the first 64 KiB of kernel.bin so 16-bit Real Mode CS=0x1000 works.
; =============================================================================
bios_preload_extfs:
    ret ; ExtFS встроен прямо в kernel.bin
    pushad
    mov dword [extfs_preloaded], 0
    mov dword [extfs_pre_status], 0
    mov dword [extfs_pre_magic], 0

    ; Probe RAM at EXTFS_BUF (96 MiB)
    mov eax, [EXTFS_BUF]
    mov dword [EXTFS_BUF], 0x53424631
    cmp dword [EXTFS_BUF], 0x53424631
    jne .err_ram
    mov [EXTFS_BUF], eax

    ; Save original boot_bios_drv and try it first (including DL=0x00 for USB-FDD BIOS)
    mov al, [boot_bios_drv]
    mov [orig_bios_drv], al
    mov word [preload_dap_cnt], 1
    mov dword [preload_dap_lba], EXTFS_LBA
    call preload_rm_read
    mov al, [preload_rm_err]
    mov [orig_bios_err], al
    test al, al
    jnz .scan_bios_drv
    mov eax, [0x2000]
    mov [extfs_pre_magic], eax
    cmp eax, 0x31464253                          ; 'SBF1'
    je .hdr_found

.scan_bios_drv:
    mov bl, 0x80
.bios_drv_loop:
    cmp bl, 0x84
    jae .bios_not_found
    mov [boot_bios_drv], bl
    mov word [preload_dap_cnt], 1
    mov dword [preload_dap_lba], EXTFS_LBA
    push ebx
    call preload_rm_read
    pop ebx
    cmp byte [preload_rm_err], 0
    jne .next_bios_drv
    mov eax, [0x2000]
    mov [extfs_pre_magic], eax
    cmp eax, 0x31464253
    je .hdr_found
.next_bios_drv:
    inc bl
    jmp .bios_drv_loop

.bios_not_found:
    mov al, [orig_bios_drv]
    mov [boot_bios_drv], al
    mov al, [orig_bios_err]
    mov [preload_rm_err], al
    test al, al
    jnz .err_int13
    jmp .err_magic

.hdr_found:
    mov eax, [0x2008]                            ; BF_TOTAL
    cmp eax, 16
    jb .err_magic
    cmp eax, EXTFS_MAX_BYTES
    ja .err_magic

    add eax, 511
    shr eax, 9
    mov [extfs_total_sectors], eax
    mov [preload_sec_left], eax
    mov dword [preload_cur_lba], EXTFS_LBA
    mov dword [preload_dst_ptr], EXTFS_BUF

.chunk_loop:
    mov eax, [preload_sec_left]
    test eax, eax
    jz .preload_ok
    cmp eax, 32
    jbe .cnt_ok
    mov eax, 32
.cnt_ok:
    mov [preload_dap_cnt], ax
    mov edx, [preload_cur_lba]
    mov [preload_dap_lba], edx
    push eax
    call preload_rm_read
    pop eax
    cmp byte [preload_rm_err], 0
    jne .done_fail

    ; Copy eax*512 bytes from 0x2000 to [preload_dst_ptr]
    mov ecx, eax
    shl ecx, 7                                   ; sectors * 128 dwords
    mov esi, 0x2000
    mov edi, [preload_dst_ptr]
    cld
    rep movsd

    mov [preload_dst_ptr], edi
    add [preload_cur_lba], eax
    sub [preload_sec_left], eax
    jmp .chunk_loop

.preload_ok:
    mov dword [extfs_preloaded], 1
    mov esi, msg_pre_ok
    call print_string
    jmp .done
.err_drv:
    mov esi, msg_pre_drv
    call print_string
    jmp .done
.err_ram:
    mov dword [extfs_pre_status], 1
    mov esi, msg_pre_ram
    call print_string
    jmp .done
.err_int13:
    mov dword [extfs_pre_status], 2
    mov esi, msg_pre_i13
    call print_string
    jmp .done
.err_magic:
    mov dword [extfs_pre_status], 3
    mov esi, msg_pre_mag
    call print_string
    jmp .done
.done_fail:
    mov dword [EXTFS_BUF], 0
    mov esi, msg_pre_i13
    call print_string
.done:
    popad
    ret

preload_rm_read:
    mov [preload_saved_esp], esp
    lgdt [preload_gdtr]
    jmp 0x18:(preload_pm16 - $$)

[BITS 16]
preload_pm16:
    mov ax, 0x20
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov fs, ax
    mov gs, ax
    mov eax, cr0
    and eax, 0xFFFFFFFE
    mov cr0, eax
    jmp 0x1000:(preload_rm16 - $$)

preload_rm16:
    mov ax, 0x1000
    mov ds, ax
    mov es, ax
    xor ax, ax
    mov ss, ax
    mov sp, 0x7C00
    sti
    mov si, preload_dap - $$
    mov dl, [boot_bios_drv - $$]
    mov ah, 0x42
    int 0x13
    mov al, 0
    jnc .rm_ok
    mov al, ah
    test al, al
    jnz .rm_ok
    mov al, 0xFF
.rm_ok:
    mov [preload_rm_err - $$], al
    cli
    o32 lgdt [preload_gdtr - $$]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp dword 0x08:preload_back_pm32

[BITS 32]
preload_back_pm32:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, [preload_saved_esp]
    ret

align 8
preload_gdt:
    dq 0
    dq 0x00CF9A000000FFFF                        ; 0x08: 32-bit code flat
    dq 0x00CF92000000FFFF                        ; 0x10: 32-bit data flat
    dq 0x00009A010000FFFF                        ; 0x18: 16-bit code base=0x10000
    dq 0x000092000000FFFF                        ; 0x20: 16-bit data base=0
preload_gdt_end:

preload_gdtr:
    dw preload_gdt_end - preload_gdt - 1
    dd preload_gdt

preload_dap:
    db 16, 0
preload_dap_cnt:
    dw 1
preload_dap_off:
    dw 0x2000
preload_dap_seg:
    dw 0x0000
preload_dap_lba:
    dd 0
    dd 0

boot_bios_drv     db 0
preload_rm_err    db 0
align 4
preload_saved_esp dd 0
preload_sec_left  dd 0
preload_cur_lba   dd 0
preload_dst_ptr   dd 0
extfs_preloaded   dd 0
extfs_pre_status  dd 0
extfs_pre_magic   dd 0
orig_bios_drv     db 0
orig_bios_err     db 0

