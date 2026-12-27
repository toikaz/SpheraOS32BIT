; =============================================================================
;  drivers/video.inc - VGA 320x200x256 for the SpheraOS/32 GUI
;
;  Programs draw into the linear 0xA0000 framebuffer themselves.  Entering
;  graphics mode saves the complete text-mode state (registers, palette, font
;  and text screen) so that the shell can be restored when the GUI exits.
; =============================================================================

VGA_FB          equ 0xA0000

; -----------------------------------------------------------------------------
; vga_in / vga_out helpers are inlined below; the tables drive the register
; programming loops.
; -----------------------------------------------------------------------------
mode13_seq:     db 0x03, 0x01, 0x0F, 0x00, 0x0E
mode13_crtc:    db 0x5F, 0x4F, 0x50, 0x82, 0x54, 0x80, 0xBF, 0x1F
                db 0x00, 0x41, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
                db 0x9C, 0x0E, 0x8F, 0x28, 0x40, 0x96, 0xB9, 0xA3, 0xFF
mode13_gr:      db 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x05, 0x0F, 0xFF
mode13_ar:      db 0x00, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07
                db 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F
                db 0x41, 0x00, 0x0F, 0x00, 0x00

; standard EGA palette (6-bit RGB), used as the first 16 text/graphics colours
pal16:          db  0, 0, 0,   0, 0,42,   0,42, 0,   0,42,42
                db 42, 0, 0,  42, 0,42,  42,21, 0,  42,42,42
                db 21,21,21,  21,21,63,  21,63,21,  21,63,63
                db 63,21,21,  63,21,63,  63,63,21,  63,63,63

; -----------------------------------------------------------------------------
; vga_prog_seq/crtc/gr/ar - write one table of registers (ESI = values,
; ECX = count).  Small wrappers keep the port usage easy to audit.
; -----------------------------------------------------------------------------
vga_prog_seq:                       ; ESI = values, ECX = count
    push eax
    push ebx
    push edx
    xor ebx, ebx
.l:
    mov dx, 0x3C4
    mov al, bl
    out dx, al
    inc dx
    mov al, [esi+ebx]
    out dx, al
    inc ebx
    loop .l
    pop edx
    pop ebx
    pop eax
    ret

vga_prog_crtc:                      ; ESI = values, ECX = count
    push eax
    push ebx
    push edx
    xor ebx, ebx
.l:
    mov dx, 0x3D4
    mov al, bl
    out dx, al
    inc dx
    mov al, [esi+ebx]
    out dx, al
    inc ebx
    loop .l
    pop edx
    pop ebx
    pop eax
    ret

vga_prog_gr:                        ; ESI = values, ECX = count
    push eax
    push ebx
    push edx
    xor ebx, ebx
.l:
    mov dx, 0x3CE
    mov al, bl
    out dx, al
    inc dx
    mov al, [esi+ebx]
    out dx, al
    inc ebx
    loop .l
    pop edx
    pop ebx
    pop eax
    ret

vga_prog_ar:                        ; ESI = values, ECX = count
    push eax
    push ebx
    push edx
    xor ebx, ebx
.l:
    mov dx, 0x3DA
    in al, dx                       ; reset address/data flip-flop
    mov dx, 0x3C0
    mov al, bl
    or al, 0x20                     ; keep palette address source enabled
    out dx, al
    mov al, [esi+ebx]
    out dx, al
    inc ebx
    loop .l
    mov dx, 0x3DA
    in al, dx
    pop edx
    pop ebx
    pop eax
    ret

; -----------------------------------------------------------------------------
; vga_save_text_state - capture everything that int 10h mode 03h set up.
; -----------------------------------------------------------------------------
vga_save_text_state:
    pushad

    mov dx, 0x3CC
    in al, dx
    mov [vga_misc], al

    xor ebx, ebx
.seq:
    mov dx, 0x3C4
    mov al, bl
    out dx, al
    inc dx
    in al, dx
    mov [vga_seq+ebx], al
    inc ebx
    cmp ebx, 5
    jb .seq

    xor ebx, ebx
.crtc:
    mov dx, 0x3D4
    mov al, bl
    out dx, al
    inc dx
    in al, dx
    mov [vga_crtc+ebx], al
    inc ebx
    cmp ebx, 0x19
    jb .crtc

    xor ebx, ebx
.gr:
    mov dx, 0x3CE
    mov al, bl
    out dx, al
    inc dx
    in al, dx
    mov [vga_gr+ebx], al
    inc ebx
    cmp ebx, 9
    jb .gr

    xor ebx, ebx
.ar:
    mov dx, 0x3DA
    in al, dx
    mov dx, 0x3C0
    mov al, bl
    or al, 0x20
    out dx, al
    mov dx, 0x3C1
    in al, dx
    mov [vga_ar+ebx], al
    inc ebx
    cmp ebx, 0x15
    jb .ar

    ; DAC palette
    mov dx, 0x3C7
    xor al, al
    out dx, al
    mov dx, 0x3C9
    mov edi, vga_pal
    mov ecx, 768
.pal:
    in al, dx
    stosb
    loop .pal

    ; text screen (80x25x2)
    mov esi, 0xB8000
    mov edi, vga_text
    mov ecx, 1000
    rep movsd

    ; font: read 8 KiB from plane 2 at A0000
    mov dx, 0x3CE
    mov al, 4
    out dx, al
    inc dx
    in al, dx
    mov [vga_tmp_gr4], al
    ; select plane 2
    mov al, 2
    out dx, al
    mov dx, 0x3CE
    mov al, 5
    out dx, al
    inc dx
    in al, dx
    mov [vga_tmp_gr5], al
    xor al, al                      ; read mode 0
    out dx, al
    mov dx, 0x3CE
    mov al, 6
    out dx, al
    inc dx
    in al, dx
    mov [vga_tmp_gr6], al
    xor al, al                      ; A0000-BFFFF, odd/even off
    out dx, al

    mov esi, VGA_FB
    mov edi, vga_font
    mov ecx, 2048
    rep movsd

    ; restore the graphics registers we borrowed
    mov dx, 0x3CE
    mov al, 4
    out dx, al
    inc dx
    mov al, [vga_tmp_gr4]
    out dx, al
    mov dx, 0x3CE
    mov al, 5
    out dx, al
    inc dx
    mov al, [vga_tmp_gr5]
    out dx, al
    mov dx, 0x3CE
    mov al, 6
    out dx, al
    inc dx
    mov al, [vga_tmp_gr6]
    out dx, al

    popad
    ret

; -----------------------------------------------------------------------------
; vga_restore_text_state - put the text mode back exactly as it was.
; -----------------------------------------------------------------------------
vga_restore_text_state:
    pushad

    mov dx, 0x3C2
    mov al, [vga_misc]
    out dx, al

    mov esi, vga_seq
    mov ecx, 5
    call vga_prog_seq
    mov esi, vga_crtc
    mov ecx, 0x19
    call vga_prog_crtc
    mov esi, vga_gr
    mov ecx, 9
    call vga_prog_gr
    mov esi, vga_ar
    mov ecx, 0x15
    call vga_prog_ar

    ; restore the text font into plane 2
    mov dx, 0x3C4
    mov al, 2
    out dx, al
    inc dx
    mov al, 4                      ; map mask: plane 2
    out dx, al
    mov dx, 0x3C4
    mov al, 4
    out dx, al
    inc dx
    xor al, al                     ; chain 4 off
    out dx, al
    mov dx, 0x3CE
    mov al, 6
    out dx, al
    inc dx
    xor al, al
    out dx, al
    mov dx, 0x3CE
    mov al, 5
    out dx, al
    inc dx
    xor al, al
    out dx, al
    mov dx, 0x3CE
    mov al, 4
    out dx, al
    inc dx
    mov al, 2                      ; write plane 2
    out dx, al

    mov esi, vga_font
    mov edi, VGA_FB
    mov ecx, 2048
    rep movsd

    ; put the text-mode sequencer/graphics registers back
    mov esi, vga_seq
    mov ecx, 5
    call vga_prog_seq
    mov esi, vga_gr
    mov ecx, 9
    call vga_prog_gr

    ; text screen
    mov esi, vga_text
    mov edi, 0xB8000
    mov ecx, 1000
    rep movsd

    ; palette
    mov dx, 0x3C8
    xor al, al
    out dx, al
    mov dx, 0x3C9
    mov esi, vga_pal
    mov ecx, 768
.pal:
    lodsb
    out dx, al
    loop .pal

    mov byte [vga_graphics_on], 0
    popad
    ret

; -----------------------------------------------------------------------------
; vga_load_pal16 - load the first 16 DAC entries.
; -----------------------------------------------------------------------------
vga_load_pal16:
    push eax
    push ecx
    push edx
    push esi
    mov dx, 0x3C8
    xor al, al
    out dx, al
    mov dx, 0x3C9
    mov esi, pal16
    mov ecx, 48
.l:
    lodsb
    out dx, al
    loop .l
    pop esi
    pop edx
    pop ecx
    pop eax
    ret

; -----------------------------------------------------------------------------
; vga_enter_graphics - 320x200x256 linear framebuffer at A0000.
; -----------------------------------------------------------------------------
vga_enter_graphics:
    cmp byte [vga_graphics_on], 0
    jne .already_gfx
    cmp byte [con_1024_active], 1
    je .from_1024
    call vga_save_text_state
    jmp .prog_m13
.already_gfx:
    cmp byte [vga_mode_1024], 0
    jne .from_1024
    jmp .prog_m13
.from_1024:
    cmp byte [vga_mode_1024], 1
    jne .chk_vbe_leave
    push eax
    push edx
    mov dx, 0x01CE
    mov ax, 4
    out dx, ax
    mov dx, 0x01CF
    xor ax, ax
    out dx, ax
    pop edx
    pop eax
    jmp .prog_m13
.chk_vbe_leave:
    cmp byte [vga_mode_1024], 2
    jne .prog_m13
    call vbe_real_set_text
.prog_m13:
    mov byte [vga_mode_1024], 0

    mov dx, 0x3C2
    mov al, 0x63
    out dx, al

    mov esi, mode13_seq
    mov ecx, 5
    call vga_prog_seq
    mov esi, mode13_crtc
    mov ecx, 0x19
    call vga_prog_crtc
    mov esi, mode13_gr
    mov ecx, 9
    call vga_prog_gr
    mov esi, mode13_ar
    mov ecx, 0x15
    call vga_prog_ar

    ; Reset ALL 256 DAC entries: 0..15 = standard EGA, 16..255 = clean black
    call vga_load_pal16
    push eax
    push ecx
    push edx
    mov dx, 0x3C8
    mov al, 16
    out dx, al
    xor al, al
    out 0x80, al
    mov dx, 0x3C9
    mov ecx, (256 - 16) * 3
.clr_pal:
    xor al, al
    out dx, al
    out 0x80, al
    loop .clr_pal
    pop edx
    pop ecx
    pop eax

    ; clear the framebuffer
    mov edi, VGA_FB
    xor eax, eax
    mov ecx, 16000
    rep stosd

    mov byte [vga_graphics_on], 1
.done:
    ret

; -----------------------------------------------------------------------------
; vga_leave_graphics - restore the text mode captured by vga_enter_graphics.
; -----------------------------------------------------------------------------
vga_leave_graphics:
    cmp byte [vga_graphics_on], 0
    je .done
    cmp byte [con_1024_active], 1
    jne .legacy_leave
    cmp byte [vga_mode_1024], 0
    jne .already_1024
    mov byte [vga_graphics_on], 0
    call vga_enter_1024
    jmp .blit_con
.already_1024:
    call vga_load_pal16
.blit_con:
    push esi
    push edi
    push ecx
    cld
    mov esi, CON_FB_BUF
    mov edi, [vga_lfb_addr]
    mov ecx, (1024 * 768) / 4
    rep movsd
    pop ecx
    pop edi
    pop esi
    mov byte [vga_graphics_on], 0
    call vga_update_cursor
    ret
.legacy_leave:
    cmp byte [vga_mode_1024], 1
    jne .set_text
    push eax
    push edx
    mov dx, 0x01CE
    mov ax, 4
    out dx, ax
    mov dx, 0x01CF
    xor ax, ax                      ; VBE_DISPI_DISABLED
    out dx, ax
    pop edx
    pop eax
.set_text:
    ; Reset full VGA state, palette & 8x16 font cleanly via BIOS int 10h mode 03h
    call vbe_real_set_text
    push esi
    push edi
    push ecx
    cld
    mov esi, vga_text
    mov edi, 0xB8000
    mov ecx, 1000
    rep movsd
    pop ecx
    pop edi
    pop esi
    mov byte [vga_mode_1024], 0
    mov byte [vga_graphics_on], 0
    call vga_update_cursor
.done:
    ret

; -----------------------------------------------------------------------------
; state
; -----------------------------------------------------------------------------
vga_graphics_on db 0
vga_misc        db 0
vga_tmp_gr4     db 0
vga_tmp_gr5     db 0
vga_tmp_gr6     db 0
vga_seq         times 5 db 0
vga_crtc        times 0x19 db 0
vga_gr          times 9 db 0
vga_ar          times 0x15 db 0
vga_pal         times 768 db 0
vga_font        times 8192 db 0
vga_text        times 4000 db 0


; -----------------------------------------------------------------------------
; vga_enter_1024 - 1024x768x8bpp Linear Framebuffer (BGA or VESA VBE)
;                  Returns EAX = LFB physical address (or 0xA0000 fallback).
; -----------------------------------------------------------------------------
vga_enter_1024:
    cmp byte [vga_graphics_on], 0
    jne .already
    cmp byte [con_1024_active], 1
    jne .do_save
    cmp byte [vga_mode_1024], 0
    jne .ok_lfb
    jmp .try_modeset
.do_save:
    call vga_save_text_state
.try_modeset:
    ; 1) Try Bochs VBE BGA (QEMU -vga std / Bochs / VirtualBox)
    call bga_try_1024
    jnc .ok_lfb

    ; 2) Try VESA VBE 0x4105 (1024x768x8bpp LFB) via 16-bit Real Mode thunk
    call vbe_try_1024
    jnc .ok_lfb

    ; 3) Fallback to 320x200x8bpp
    call vga_enter_graphics
    mov dword [vga_lfb_addr], VGA_FB
    mov byte [vga_mode_1024], 0
    mov eax, VGA_FB
    ret

.ok_lfb:
    call vga_load_pal16
    mov edi, [vga_lfb_addr]
    xor eax, eax
    mov ecx, (1024 * 768) / 4
    rep stosd
    mov byte [vga_graphics_on], 1
    mov eax, [vga_lfb_addr]
    ret

.already:
    mov eax, [vga_lfb_addr]
    ret

; --- Bochs VBE BGA ---
bga_try_1024:
    pushad
    mov dx, 0x01CE
    xor ax, ax                      ; VBE_DISPI_INDEX_ID
    out dx, ax
    mov dx, 0x01CF
    in ax, dx
    and ax, 0xFFF0
    cmp ax, 0xB0C0
    jne .fail

    ; Find PCI VGA device BAR0
    mov dword [vga_lfb_addr], 0xE0000000
    xor ebp, ebp
.bus:
    xor ebx, ebx
.dev:
    xor edi, edi
.func:
    mov eax, ebp
    shl eax, 16
    mov edx, ebx
    shl edx, 11
    or eax, edx
    mov edx, edi
    shl edx, 8
    or eax, edx
    or eax, 0x80000000
    mov ecx, eax
    mov dx, 0xCF8
    out dx, eax
    mov dx, 0xCFC
    in eax, dx
    cmp eax, 0xFFFFFFFF
    je .next
    mov eax, ecx
    or eax, 0x08
    mov dx, 0xCF8
    out dx, eax
    mov dx, 0xCFC
    in eax, dx
    shr eax, 16
    cmp ax, 0x0300                  ; Display / VGA compatible
    jne .next
    mov eax, ecx
    or eax, 0x10                    ; BAR0
    mov dx, 0xCF8
    out dx, eax
    mov dx, 0xCFC
    in eax, dx
    test al, 1
    jnz .next
    and eax, 0xFFFFFFF0
    test eax, eax
    jz .next
    mov [vga_lfb_addr], eax
    jmp .bga_prog
.next:
    inc edi
    cmp edi, 8
    jb .func
    inc ebx
    cmp ebx, 32
    jb .dev
    inc ebp
    cmp ebp, 16                     ; VGA is on low buses
    jb .bus

.bga_prog:
    mov ax, 4                       ; ENABLE = 0
    xor bx, bx
    call bga_write
    mov ax, 1                       ; XRES = 1024
    mov bx, 1024
    call bga_write
    mov ax, 2                       ; YRES = 768
    mov bx, 768
    call bga_write
    mov ax, 3                       ; BPP = 8
    mov bx, 8
    call bga_write
    mov ax, 6                       ; VIRT_WIDTH = 1024
    mov bx, 1024
    call bga_write
    mov ax, 7                       ; VIRT_HEIGHT = 768
    mov bx, 768
    call bga_write
    mov ax, 8                       ; X_OFFSET = 0
    xor bx, bx
    call bga_write
    mov ax, 9                       ; Y_OFFSET = 0
    xor bx, bx
    call bga_write
    mov ax, 4                       ; ENABLE = ENABLED | LFB_ENABLED
    mov bx, 0x0041
    call bga_write

    mov byte [vga_mode_1024], 1
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

bga_write:                          ; AX = index, BX = value
    push edx
    mov dx, 0x01CE
    out dx, ax
    mov dx, 0x01CF
    mov ax, bx
    out dx, ax
    pop edx
    ret

; --- VESA VBE 1024x768x8bpp via Real Mode thunk at 0x7000 ---
vbe_try_1024:
    pushad
    mov dword [0x7228], 0           ; clear PhysBasePtr in ModeInfoBlock
    mov word [rm_vbe_op], 1         ; 1 = query & set 0x4105
    call rm_exec_vbe
    cmp word [rm_vbe_status], 0x004F
    jne .fail
    mov eax, [0x7228]               ; PhysBasePtr
    test eax, eax
    jz .fail
    mov [vga_lfb_addr], eax
    mov byte [vga_mode_1024], 2
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

vbe_real_set_text:
    pushad
    mov word [rm_vbe_op], 0         ; 0 = set mode 0x0003
    call rm_exec_vbe
    popad
    ret

rm_exec_vbe:
    cli
    cld
    sgdt [rm_saved_gdtr]
    sidt [rm_saved_idtr]
    mov [rm_saved_esp], esp
    mov word [rm_vbe_status], 0

    ; Copy 16-bit thunk + GDT to 0x7000 (always < 64 KiB)
    mov esi, rm_stub_start
    mov edi, 0x7000
    mov ecx, rm_stub_end - rm_stub_start
    rep movsb

    ; Patch protected-mode return address and low-RAM GDT pointer inside stub
    mov dword [0x7000 + (rm_pm_ret_ptr - rm_stub_start)], rm_pm_return
    mov dword [0x7000 + (rm_stub_gdtr - rm_stub_start) + 2], (0x7000 + (rm_stub_gdt - rm_stub_start))
    mov word [0x7000 + (rm_stub_gdtr - rm_stub_start)], (rm_stub_gdt_end - rm_stub_gdt - 1)
    mov ax, [rm_vbe_op]
    mov [0x7000 + (rm_stub_op - rm_stub_start)], ax

    lgdt [0x7000 + (rm_stub_gdtr - rm_stub_start)]
    jmp 0x18:0x7000

rm_pm_return:
    cld
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov ax, [0x7000 + (rm_stub_status - rm_stub_start)]
    mov [rm_vbe_status], ax
    lgdt [rm_saved_gdtr]
    lidt [rm_saved_idtr]
    mov esp, [rm_saved_esp]
    ret

[BITS 16]
rm_stub_start:
    mov ax, 0x20
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov eax, cr0
    and eax, ~1
    mov cr0, eax
    jmp 0x0000:(0x7000 + (rm_real - rm_stub_start))
rm_real:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov sp, 0x7C00
    lidt [cs:(0x7000 + (rm_ivt_idtr - rm_stub_start))]

    cmp word [cs:(0x7000 + (rm_stub_op - rm_stub_start))], 0
    je .set_text

    ; Query VBE mode 0x4105 (1024x768x8bpp) -> ES:DI = 0000:7200
    mov ax, 0x4F01
    mov cx, 0x4105
    mov di, 0x7200
    int 0x10
    cmp ax, 0x004F
    jne .vbe_done
    mov ax, [0x7200]
    and ax, 0x0091                  ; supported (bit0) + graphics (bit4) + LFB (bit7)
    cmp ax, 0x0091
    jne .vbe_fail

    ; Set VBE mode 0x4105 (with LFB bit 14)
    mov ax, 0x4F02
    mov bx, 0x4105
    int 0x10
    jmp .vbe_done

.vbe_fail:
    xor ax, ax
    jmp .vbe_done

.set_text:
    mov ax, 0x0003
    int 0x10
    mov ax, 0x004F

.vbe_done:
    mov [cs:(0x7000 + (rm_stub_status - rm_stub_start))], ax
    cli
    o32 lgdt [cs:(0x7000 + (rm_stub_gdtr - rm_stub_start))]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    db 0x66, 0xEA                   ; far jmp 0x08:rm_pm_return
rm_pm_ret_ptr:
    dd 0
    dw 0x0008

rm_ivt_idtr:
    dw 0x03FF
    dd 0
rm_stub_gdtr:
    dw 0
    dd 0
rm_stub_op:
    dw 0
rm_stub_status:
    dw 0
rm_stub_gdt:
    dq 0
    dq 0x00CF9A000000FFFF           ; 0x08: 32-bit code
    dq 0x00CF92000000FFFF           ; 0x10: 32-bit data
    dq 0x00009A000000FFFF           ; 0x18: 16-bit code
    dq 0x000092000000FFFF           ; 0x20: 16-bit data
rm_stub_gdt_end:
rm_stub_end:
[BITS 32]

rm_gdt:
    dq 0
    dq 0x00CF9A000000FFFF           ; 0x08: 32-bit code
    dq 0x00CF92000000FFFF           ; 0x10: 32-bit data
    dq 0x00009A000000FFFF           ; 0x18: 16-bit code
    dq 0x000092000000FFFF           ; 0x20: 16-bit data
rm_gdt_end:
rm_gdtr:
    dw rm_gdt_end - rm_gdt - 1
    dd rm_gdt
rm_saved_gdtr   times 6 db 0
rm_saved_idtr   times 6 db 0
rm_saved_esp    dd 0
rm_vbe_op       dw 0
rm_vbe_status   dw 0
vga_mode_1024   db 0
vga_lfb_addr    dd VGA_FB

con_1024_active db 0
