; SPDX-License-Identifier: Proprietary
; arch/x86/boot/e820.inc - E820 memory map, sphere splash & stage2 data

;----------------------------------------------------------------------
; collect_e820: BIOS INT 15h, E820 memory map -> 0x6000
;----------------------------------------------------------------------
collect_e820:
    push es
    xor ax, ax
    mov es, ax
    mov dword [es:0x6000], 0x30323845 ; 'E820'
    mov dword [es:0x6004], 0          ; count
    mov dword [es:0x6008], 0
    mov dword [es:0x600C], 0
    mov di, 0x6010
    xor ebx, ebx
    xor bp, bp                        ; entry counter (max 64)
.e820_loop:
    mov dword [es:di+20], 1           ; default ACPI 3.0 ext attrs
    mov eax, 0xE820
    mov edx, 0x534D4150               ; 'SMAP'
    mov ecx, 24
    int 0x15
    jc .e820_done
    cmp eax, 0x534D4150
    jne .e820_done
    mov eax, [es:di+8]
    or  eax, [es:di+12]
    jz .e820_skip
    inc bp
    add di, 24
    cmp bp, 64
    jae .e820_done
.e820_skip:
    test ebx, ebx
    jnz .e820_loop
.e820_done:
    movzx eax, bp
    mov [es:0x6004], eax
    pop es
    ret


;----------------------------------------------------------------------
; draw_sphere: draws sphere directly into VGA text video memory 0xB800
; Entry format: db y, x, count, char, attr (ring first, sphere on top)
;----------------------------------------------------------------------
draw_sphere:
    push ax
    push bx
    push cx
    push dx
    push si
    push di
    push bp
    mov ax, 0xB800
    mov es, ax
    mov si, sphere_runs
.next_run:
    lodsb
    cmp al, 0xFF
    je .ds_done
    movzx dx, al                     ; y
    lodsb
    movzx cx, al                     ; x
    mov ax, dx
    imul ax, ax, 80
    add ax, cx
    shl ax, 1                        ; di = (y*80+x)*2
    mov di, ax
    lodsb
    movzx bp, al                     ; count
    lodsb
    mov ah, al                       ; char
    lodsb                            ; attr
    xchg al, ah                      ; ax = attr:char
.ds_run:
    mov [es:di], ax
    add di, 2
    dec bp
    jnz .ds_run
    jmp .next_run
.ds_done:
    xor ax, ax
    mov es, ax
    pop bp
    pop di
    pop si
    pop dx
    pop cx
    pop bx
    pop ax
    ret

rd13:
    mov cx, 3
.rd_retry:
    push cx
    mov si, dap
    mov dl, [drv]
    mov ah, 0x42
    int 0x13
    pop cx
    jnc .rd_ok
    push ax
    push cx
    xor ah, ah
    mov dl, [drv]
    int 0x13
    pop cx
    pop ax
    loop .rd_retry
    jmp .err
.rd_ok:
    ret
.err:
    mov si, m_err
    mov bl, 0x0C
    call puts_col
    cli
    hlt
    jmp $

putc_col:
    push ax
    push bx
    push cx
    mov ah, 0x09
    xor bh, bh
    mov cx, 1
    int 0x10
    mov ah, 0x0E
    int 0x10
    pop cx
    pop bx
    pop ax
    ret

puts_col:
    push ax
    push bx
    push cx
.l:
    lodsb
    test al, al
    jz .d
    cmp al, 13
    je .ctrl
    cmp al, 10
    je .ctrl
    mov ah, 0x09
    mov bh, 0
    mov cx, 1
    int 0x10
.ctrl:
    mov ah, 0x0E
    mov bh, 0
    int 0x10
    jmp .l
.d:
    pop cx
    pop bx
    pop ax
    ret

put_ok:
    mov si, m_ok_l
    mov bl, 0x08
    call puts_col
    mov si, m_ok_t
    mov bl, 0x0A
    call puts_col
    mov si, m_ok_r
    mov bl, 0x08
    call puts_col
    ret

put_dec:
    mov bl, 0x0F
put_dec_col:
    pushad
    xor cx, cx
    mov edi, 10
.div_l:
    xor edx, edx
    div edi
    push dx
    inc cx
    test eax, eax
    jnz .div_l
.prt_l:
    pop ax
    add al, '0'
    call putc_col
    loop .prt_l
    popad
    ret

drv        db 0
boot_drv   db 0
drv_count  db 0
sel_idx    db 0
wait_end   dw 0
chunk_sec  dw 0
prog_pos   dw 0
tmp_mib    dd 0
sec_left   dd 0
sec_total  dd 0
kern_bytes dd 0
cur_lba    dd 0
dst_addr   dd 0
log_cnt    dd 0

m_banner   db '[ 0.000] sphera-boot: A20 enabled, 8x16 ROM font @ 0x5000 ', 0
m_e820     db '[ 0.004] e820: BIOS memory map ready (', 0
m_e820_end db ' entries) @ 0x6000 ', 0
m_tab_hint db '[TAB] Select Drive A for kernel...', 0
m_kload    db '[ 0.012] SPH: loading /kernel.bin (', 0
m_kb       db ' KiB) ', 0
m_slash    db '/', 0
m_kb_end   db ' KiB ', 0
m_ok_l     db '[', 0
m_ok_t     db ' OK ', 0
m_ok_r     db ']', 13, 10, 0
m_go       db '[ 0.098] kexec: SSE2/CR4 init -> jumping to 0x08000000', 0
m_hdr      db '[PANIC] bad kernel header at LBA 16', 13, 10, 0
m_err      db '[PANIC] INT 13h disk read error', 13, 10, 0

m_dm_title db 'SpheraOS/32 Boot Disk Selector', 0
m_dm_sub   db 'Up/Down: move   Enter: set as [boot]   Esc: cancel', 0
m_ptr      db '> ', 0
m_noptr    db '  ', 0
m_hd       db 'hd', 0
m_ox8      db ' (0x8', 0
m_rpar     db ')   ', 0
m_mib      db ' MiB   ', 0
m_gib      db ' GiB   ', 0
m_boot     db '  [boot]', 0

fs_raw_s   db 'RAW', 0
fs_fat32_s db 'FAT32', 0
fs_fat16_s db 'FAT16', 0
fs_fat12_s db 'FAT12', 0
fs_ntfs_s  db 'NTFS', 0
fs_ext_s   db 'ext2/3/4', 0
fs_gpt_s   db 'GPT', 0
fs_ptrs    dw fs_raw_s, fs_fat32_s, fs_fat16_s, fs_fat12_s, fs_ntfs_s, fs_ext_s, fs_gpt_s

dap:
    db 16, 0
dap_cnt: dw 1
dap_off: dw 0
dap_seg: dw BOUNCE_SEG
dap_lba: dq KERNEL_LBA

gdt:
    dq 0                             ; 0x00: null
    dq 0x00CF9A000000FFFF            ; 0x08: 32-bit code
    dq 0x00CF92000000FFFF            ; 0x10: 32-bit data
    dq 0x00009A000000FFFF            ; 0x18: 16-bit code
    dq 0x000092000000FFFF            ; 0x20: 16-bit data
gdt_end:

gdtr:
    dw gdt_end - gdt - 1
    dd gdt

sphere_runs:
    db 4, 23, 5, 46, 0x08
    db 5, 19, 5, 46, 0x08
    db 6, 16, 3, 46, 0x08
    db 7, 15, 2, 46, 0x08
    db 8, 14, 1, 46, 0x08
    db 9, 14, 1, 46, 0x08
    db 10, 14, 2, 46, 0x08
    db 11, 14, 2, 46, 0x08
    db 11, 65, 2, 46, 0x08
    db 12, 16, 2, 46, 0x08
    db 12, 66, 2, 46, 0x08
    db 13, 18, 2, 46, 0x08
    db 13, 67, 1, 46, 0x08
    db 14, 20, 3, 46, 0x08
    db 14, 67, 1, 46, 0x08
    db 15, 23, 1, 46, 0x08
    db 15, 65, 2, 46, 0x08
    db 16, 63, 3, 46, 0x08
    db 17, 58, 5, 46, 0x08
    db 18, 53, 5, 46, 0x08
    db 1, 40, 1, 58, 0x04
    db 2, 33, 1, 43, 0x0C
    db 2, 34, 9, 35, 0x0C
    db 2, 43, 4, 43, 0x0C
    db 2, 47, 1, 58, 0x04
    db 3, 30, 3, 35, 0x0C
    db 3, 33, 8, 64, 0x0C
    db 3, 41, 5, 35, 0x0C
    db 3, 46, 3, 43, 0x0C
    db 3, 49, 2, 58, 0x04
    db 4, 28, 2, 35, 0x0C
    db 4, 30, 13, 64, 0x0C
    db 4, 43, 4, 35, 0x0C
    db 4, 47, 3, 43, 0x0C
    db 4, 50, 3, 58, 0x04
    db 5, 26, 1, 43, 0x0C
    db 5, 27, 1, 35, 0x0C
    db 5, 28, 16, 64, 0x0C
    db 5, 44, 4, 35, 0x0C
    db 5, 48, 3, 43, 0x0C
    db 5, 51, 3, 58, 0x04
    db 5, 54, 1, 46, 0x04
    db 6, 25, 2, 35, 0x0C
    db 6, 27, 5, 64, 0x0C
    db 6, 32, 6, 64, 0x0F
    db 6, 38, 7, 64, 0x0C
    db 6, 45, 4, 35, 0x0C
    db 6, 49, 3, 43, 0x0C
    db 6, 52, 2, 58, 0x04
    db 6, 54, 2, 46, 0x04
    db 7, 24, 1, 43, 0x0C
    db 7, 25, 1, 35, 0x0C
    db 7, 26, 5, 64, 0x0C
    db 7, 31, 7, 64, 0x0F
    db 7, 38, 7, 64, 0x0C
    db 7, 45, 4, 35, 0x0C
    db 7, 49, 3, 43, 0x0C
    db 7, 52, 2, 58, 0x04
    db 7, 54, 3, 46, 0x04
    db 8, 23, 1, 43, 0x0C
    db 8, 24, 2, 35, 0x0C
    db 8, 26, 6, 64, 0x0C
    db 8, 32, 5, 64, 0x0F
    db 8, 37, 7, 64, 0x0C
    db 8, 44, 4, 35, 0x0C
    db 8, 48, 4, 43, 0x0C
    db 8, 52, 2, 58, 0x04
    db 8, 54, 4, 46, 0x04
    db 9, 23, 1, 43, 0x0C
    db 9, 24, 2, 35, 0x0C
    db 9, 26, 18, 64, 0x0C
    db 9, 44, 4, 35, 0x0C
    db 9, 48, 3, 43, 0x0C
    db 9, 51, 3, 58, 0x04
    db 9, 54, 4, 46, 0x04
    db 10, 23, 1, 43, 0x0C
    db 10, 24, 3, 35, 0x0C
    db 10, 27, 15, 64, 0x0C
    db 10, 42, 5, 35, 0x0C
    db 10, 47, 4, 43, 0x0C
    db 10, 51, 3, 58, 0x04
    db 10, 54, 4, 46, 0x04
    db 11, 22, 1, 58, 0x04
    db 11, 23, 1, 43, 0x0C
    db 11, 24, 4, 35, 0x0C
    db 11, 28, 13, 64, 0x0C
    db 11, 41, 5, 35, 0x0C
    db 11, 46, 4, 43, 0x0C
    db 11, 50, 3, 58, 0x04
    db 11, 53, 6, 46, 0x04
    db 12, 23, 2, 43, 0x0C
    db 12, 25, 5, 35, 0x0C
    db 12, 30, 8, 64, 0x0C
    db 12, 38, 6, 35, 0x0C
    db 12, 44, 5, 43, 0x0C
    db 12, 49, 3, 58, 0x04
    db 12, 52, 6, 46, 0x04
    db 13, 23, 1, 58, 0x04
    db 13, 24, 2, 43, 0x0C
    db 13, 26, 16, 35, 0x0C
    db 13, 42, 5, 43, 0x0C
    db 13, 47, 4, 58, 0x04
    db 13, 51, 7, 46, 0x04
    db 14, 23, 2, 58, 0x04
    db 14, 25, 3, 43, 0x0C
    db 14, 28, 11, 35, 0x0C
    db 14, 39, 6, 43, 0x0C
    db 14, 45, 4, 58, 0x04
    db 14, 49, 9, 46, 0x04
    db 15, 24, 2, 58, 0x04
    db 15, 26, 17, 43, 0x0C
    db 15, 43, 5, 58, 0x04
    db 15, 48, 9, 46, 0x04
    db 16, 25, 4, 58, 0x04
    db 16, 29, 10, 43, 0x0C
    db 16, 39, 6, 58, 0x04
    db 16, 45, 11, 46, 0x04
    db 17, 26, 2, 46, 0x04
    db 17, 28, 14, 58, 0x04
    db 17, 42, 13, 46, 0x04
    db 18, 28, 5, 46, 0x04
    db 18, 33, 3, 58, 0x04
    db 18, 36, 17, 46, 0x04
    db 19, 30, 21, 46, 0x04
    db 20, 33, 15, 46, 0x04
    db 21, 40, 1, 46, 0x04
    db 0xFF
