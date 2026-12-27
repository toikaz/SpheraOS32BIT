; SPDX-License-Identifier: Proprietary
; arch/x86/boot/menu.inc - Boot header, TAB menu & boot config I/O

;----------------------------------------------------------------------
; draw_boot_header: sphere + A20 & E820 lines on rows 22..23
;----------------------------------------------------------------------
draw_boot_header:
    call draw_sphere

    mov ah, 0x02
    xor bh, bh
    mov dx, 0x1600                   ; row 22, col 0
    int 0x10

    mov si, m_banner
    mov bl, 0x07
    call puts_col
    call put_ok

    mov si, m_e820
    mov bl, 0x07
    call puts_col
    mov eax, [0x6004]
    call put_dec
    mov si, m_e820_end
    mov bl, 0x07
    call puts_col
    call put_ok
    ret


;----------------------------------------------------------------------
; wait_tab_key: waits ~1.5s (27 BIOS ticks)
; Returns ZF=0 if TAB was pressed, ZF=1 otherwise (timeout / other key)
;----------------------------------------------------------------------
wait_tab_key:
    xor ah, ah
    int 0x1A                         ; CX:DX = tick count
    add dx, 27                       ; ~1.5s at 18.2 Hz
    mov [wait_end], dx
.wt_loop:
    mov ah, 0x01
    int 0x16
    jz .wt_chk_time
    xor ah, ah
    int 0x16                         ; AL=ASCII, AH=scancode
    cmp al, 9                        ; TAB ASCII
    je .wt_tab
    cmp ah, 0x0F                     ; TAB scancode
    je .wt_tab
    ; Any other key skips delay and boots immediately
    xor ax, ax                       ; ZF=1
    ret
.wt_chk_time:
    xor ah, ah
    int 0x1A
    sub dx, [wait_end]
    js .wt_loop
    xor ax, ax                       ; ZF=1
    ret
.wt_tab:
    mov ax, 1
    test ax, ax                      ; ZF=0
    ret


;----------------------------------------------------------------------
; disk_menu: scans BIOS HDDs 0x80..0x87, shows size + FS, sets 0x6008/0x600C
;----------------------------------------------------------------------
disk_menu:
    call scan_disks
    cmp byte [drv_count], 0
    je .dm_exit

    mov al, [sel_idx]
    cmp al, [drv_count]
    jb .dm_draw
    mov byte [sel_idx], 0

.dm_draw:
    mov ax, 0x0003
    int 0x10

    ; Title bar
    mov ah, 0x02
    xor bh, bh
    mov dx, 0x0204                   ; row 2, col 4
    int 0x10
    mov si, m_dm_title
    mov bl, 0x0B
    call puts_col

    mov ah, 0x02
    xor bh, bh
    mov dx, 0x0304
    int 0x10
    mov si, m_dm_sub
    mov bl, 0x08
    call puts_col

    ; Draw each detected drive
    xor cx, cx
.dm_row:
    movzx ax, byte [drv_count]
    cmp cx, ax
    jae .dm_keys

    ; Position cursor: row = 5 + cx, col = 4
    mov dh, cl
    add dh, 5
    mov dl, 4
    mov ah, 0x02
    xor bh, bh
    int 0x10

    ; Pointer & attribute
    mov bl, 0x07
    mov al, cl
    cmp al, [sel_idx]
    jne .dm_noptr
    mov bl, 0x0F
    mov si, m_ptr
    jmp .dm_pptr
.dm_noptr:
    mov si, m_noptr
.dm_pptr:
    call puts_col

    ; Entry pointer: DRV_LIST + cx*8
    mov si, cx
    shl si, 3
    add si, DRV_LIST

    ; "hd" + index
    push si
    mov si, m_hd
    call puts_col
    pop si
    movzx eax, cx
    call put_dec_col

    ; " (0x8" + digit + ")   "
    push si
    mov si, m_ox8
    call puts_col
    pop si
    mov al, [si]                     ; BIOS drive (0x80..0x87)
    and al, 0x0F
    add al, '0'
    call putc_col

    push si
    mov si, m_rpar
    call puts_col
    pop si

    ; Size (MiB or GiB)
    mov eax, [si+4]
    cmp eax, 1024
    jb .sz_mib
    shr eax, 10
    call put_dec_col
    push si
    mov si, m_gib
    call puts_col
    pop si
    jmp .sz_done
.sz_mib:
    call put_dec_col
    push si
    mov si, m_mib
    call puts_col
    pop si
.sz_done:

    ; Filesystem name
    movzx di, byte [si+1]
    shl di, 1
    mov ax, [fs_ptrs + di]
    push si
    mov si, ax
    mov bl, 0x0A
    call puts_col
    pop si

    ; Tag default boot drive
    mov al, [si]
    cmp al, [boot_drv]
    jne .dm_next
    mov si, m_boot
    mov bl, 0x0E
    call puts_col

.dm_next:
    inc cx
    jmp .dm_row

.dm_keys:
    xor ah, ah
    int 0x16                         ; AL=ASCII, AH=scancode
    cmp ah, 0x48                     ; Up
    je .k_up
    cmp ah, 0x50                     ; Down
    je .k_dn
    cmp al, 13                       ; Enter
    je .k_ok
    cmp al, 27                       ; Esc
    je .dm_exit
    jmp .dm_keys

.k_up:
    cmp byte [sel_idx], 0
    je .dm_keys
    dec byte [sel_idx]
    jmp .dm_draw

.k_dn:
    mov al, [sel_idx]
    inc al
    cmp al, [drv_count]
    jae .dm_keys
    mov [sel_idx], al
    jmp .dm_draw

.k_ok:
    movzx ebx, byte [sel_idx]
    mov [0x600C], ebx                ; zero-based index for kernel cur_drive
    shl bx, 3
    movzx eax, byte [DRV_LIST + bx]  ; BIOS drive ID (0x80..0x87)
    mov [0x6008], eax
    call save_boot_cfg
.dm_exit:
    ret



;----------------------------------------------------------------------
; load_boot_cfg: reads saved Drive A choice from CFG_LBA (if CFG_SIG matches)
;----------------------------------------------------------------------
load_boot_cfg:
    mov al, [boot_drv]
    mov [drv], al
    mov word [dap_cnt], 1
    mov word [dap_off], 0
    mov word [dap_seg], BOUNCE_SEG
    mov dword [dap_lba], CFG_LBA
    mov dword [dap_lba+4], 0
    mov si, dap
    mov dl, [drv]
    mov ah, 0x42
    int 0x13
    jc .lc_done
    push es
    mov ax, BOUNCE_SEG
    mov es, ax
    cmp word [es:0], CFG_SIG
    jne .lc_pop
    movzx eax, byte [es:2]           ; saved BIOS drive (0x80..0x87)
    mov [0x6008], eax
    movzx eax, byte [es:3]           ; saved disk index (0..7)
    cmp eax, 8
    jae .lc_pop
    mov [0x600C], eax
    mov [sel_idx], al
.lc_pop:
    pop es
.lc_done:
    ret


;----------------------------------------------------------------------
; save_boot_cfg: writes selected Drive A choice to CFG_LBA (INT 13h AH=43h)
;----------------------------------------------------------------------
save_boot_cfg:
    push es
    mov ax, BOUNCE_SEG
    mov es, ax
    xor di, di
    xor ax, ax
    mov cx, 256
    cld
    rep stosw
    mov word [es:0], CFG_SIG
    mov al, [0x6008]
    mov [es:2], al
    mov al, [0x600C]
    mov [es:3], al
    pop es
    mov al, [boot_drv]
    mov [drv], al
    mov word [dap_cnt], 1
    mov word [dap_off], 0
    mov word [dap_seg], BOUNCE_SEG
    mov dword [dap_lba], CFG_LBA
    mov dword [dap_lba+4], 0
    mov si, dap
    mov dl, [drv]
    mov ah, 0x43
    xor al, al
    int 0x13
    ret

