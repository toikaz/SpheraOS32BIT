; =============================================================================
;  SpheraOS/32 Stage 2 Bootloader (Unix/BSD-style boot log + TAB disk selector)
;  Fits in 8 sectors (4096 bytes) at LBA 8..15, loaded at 0x7E00
;  Stores selected Drive A in E820 header area:
;    [0x6008] = selected BIOS drive (0x80..0x87)
;    [0x600C] = selected disk index (0..7) -> ready for kernel cur_drive
; =============================================================================
[BITS 16]
[ORG 0x7E00]

KERNEL_LBA   equ 16
KERNEL_LOAD  equ 0x08000000          ; 128 MiB
BOUNCE_SEG   equ 0x1000              ; 0x10000..0x18000 (32 KiB)
BOUNCE_ADDR  equ 0x10000
EDP_ADDR     equ 0x6800              ; INT 13h AH=48h drive params buffer
DRV_LIST     equ 0x6900              ; 8 entries x 8 bytes: drv(1), fs_id(1), pad(2), mib(4)
CFG_LBA      equ 15                  ; Last sector of stage2 area (ensure stage2 <= 3584 B)
CFG_SIG      equ 0x4453              ; 'SD' saved disk config signature

stage2_entry:
    cli
    cld
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov sp, 0x7C00
    sti
    mov [drv], dl
    mov [boot_drv], dl

    ; Try BIOS A20 (INT 15h AX=0x2401) first for older laptops (e.g. Lenovo B570e)
    mov ax, 0x2401
    int 0x15
    ; Also ensure Fast A20 via port 0x92 (without touching bit 0 reset)
    in al, 0x92
    test al, 2
    jnz .a20_ok
    or al, 2
    and al, 0xFE
    out 0x92, al
.a20_ok:

    ; Mode 3: 80x25 color text, clear screen
    mov ax, 0x0003
    int 0x10

    ; Copy 8x16 BIOS ROM font (4096 bytes) to 0x5000 for 1024x768 console
    push es
    push ds
    mov ax, 0x1130
    mov bh, 0x06
    int 0x10                         ; ES:BP = 8x16 font
    mov ax, es
    mov ds, ax
    mov si, bp
    xor ax, ax
    mov es, ax
    mov di, 0x5000
    mov cx, 2048
    cld
    rep movsw
    pop ds
    pop es

    ; Query BIOS INT 15h, E820 memory map -> 0x6000
    call collect_e820

    ; Default Drive A = boot disk (index 0), then override from saved config if present
    movzx eax, byte [boot_drv]
    mov [0x6008], eax
    mov dword [0x600C], 0
    mov byte [sel_idx], 0
    call load_boot_cfg

    ; Draw boot screen and give ~1.5s window to press TAB for disk selector
    call draw_boot_header

    mov si, m_tab_hint
    mov bl, 0x08
    call puts_col

    call wait_tab_key
    jz .proceed_boot

    ; User pressed TAB -> open disk selector menu
    call disk_menu

    ; Redraw boot screen cleanly after menu closes
    mov ax, 0x0003
    int 0x10
    call draw_boot_header

.proceed_boot:
    ; Ensure kernel.bin is always read from actual boot_drv
    mov al, [boot_drv]
    mov [drv], al

    ; Read 1st kernel sector (LBA 16) to get kernel size (+4)
    mov word [dap_cnt], 1
    mov word [dap_off], 0
    mov word [dap_seg], BOUNCE_SEG
    mov dword [dap_lba], KERNEL_LBA
    mov dword [dap_lba+4], 0
    call rd13

    mov ax, BOUNCE_SEG
    mov es, ax
    mov eax, [es:4]                  ; kernel_end - kernel_start
    xor bx, bx
    mov es, bx

    test eax, eax
    jz .bad_hdr
    mov [kern_bytes], eax
    add eax, 511
    shr eax, 9                       ; eax = total sectors
    mov [sec_total], eax
    mov [sec_left], eax

    mov dword [cur_lba], KERNEL_LBA
    mov dword [dst_addr], KERNEL_LOAD
    mov dword [log_cnt], 0

    ; Print initial kernel loading line (row 24 updates in-place)
    mov ah, 0x02
    xor bh, bh
    mov dx, 0x1800                   ; row 24, col 0
    int 0x10

    mov si, m_kload
    mov bl, 0x07
    call puts_col
    mov eax, [kern_bytes]
    shr eax, 10
    call put_dec
    mov si, m_kb
    mov bl, 0x07
    call puts_col

    ; Save cursor column of live progress indicator (row, col)
    mov ah, 0x03
    xor bh, bh
    int 0x10
    mov [prog_pos], dx

.load_loop:
    mov eax, [sec_left]
    test eax, eax
    jz .boot_kernel

    cmp eax, 16
    jbe .chunk_ok
    mov eax, 16
.chunk_ok:
    mov [chunk_sec], ax
    mov [dap_cnt], ax
    mov word [dap_off], 0
    mov word [dap_seg], BOUNCE_SEG
    mov eax, [cur_lba]
    mov [dap_lba], eax
    mov dword [dap_lba+4], 0
    call rd13

    ; Temporary switch to 32-bit PM to copy 32 KiB to 0x08000000+
    cli
    lgdt [gdtr]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp 0x08:.pm_copy

[BITS 32]
.pm_copy:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov esi, BOUNCE_ADDR
    mov edi, [dst_addr]
    movzx ecx, word [chunk_sec]
    shl ecx, 7                       ; (sectors * 512) / 4 dword
    cld
    rep movsd
    mov [dst_addr], edi
    jmp 0x18:.pm16

[BITS 16]
.pm16:
    mov ax, 0x20
    mov ds, ax
    mov es, ax
    mov ss, ax
    mov eax, cr0
    and eax, 0xFFFFFFFE
    mov cr0, eax
    jmp 0x0000:.rm_back

.rm_back:
    xor ax, ax
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    lidt [rm_idtr]
    sti

    movzx eax, word [chunk_sec]
    add [cur_lba], eax
    sub [sec_left], eax

    ; Update Unix-style progress readout every 8 chunks (256 KiB) or on completion
    inc dword [log_cnt]
    cmp dword [sec_left], 0
    je .upd_prog
    test dword [log_cnt], 7
    jnz .load_loop

.upd_prog:
    mov ah, 0x02
    xor bh, bh
    mov dx, [prog_pos]
    int 0x10

    mov eax, [sec_total]
    sub eax, [sec_left]
    shr eax, 1                       ; sectors / 2 = KiB loaded
    call put_dec
    mov si, m_slash
    mov bl, 0x08
    call puts_col
    mov eax, [kern_bytes]
    shr eax, 10
    call put_dec
    mov si, m_kb_end
    mov bl, 0x07
    call puts_col
    jmp .load_loop

.boot_kernel:
    ; Finish kernel load line with [ OK ]
    call put_ok
    mov si, m_go
    mov bl, 0x0B
    call puts_col

    cli
    lgdt [gdtr]
    mov eax, cr0
    or eax, 1
    mov cr0, eax
    jmp 0x08:.pm_final

[BITS 32]
.pm_final:
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, 0x90000

    ; Enable SSE / SSE2 safely if CPU supports it (CPUID EAX=1, EDX bits 25+26)
    pushfd
    pop eax
    mov ecx, eax
    xor eax, (1 << 21)               ; toggle EFLAGS.ID
    push eax
    popfd
    pushfd
    pop eax
    push ecx
    popfd
    xor eax, ecx
    jz .no_sse                       ; CPUID not supported

    mov eax, 1
    cpuid
    test edx, (1 << 25)              ; SSE
    jz .no_sse
    test edx, (1 << 26)              ; SSE2
    jz .no_sse

    mov eax, cr0
    and eax, ~((1 << 2) | (1 << 3))  ; clear EM (bit 2), TS (bit 3)
    or  eax, (1 << 1)                ; set MP (bit 1)
    mov cr0, eax

    mov eax, cr4
    or  eax, (1 << 9) | (1 << 10)    ; set OSFXSR (bit 9), OSXMMEXCPT (bit 10)
    mov cr4, eax

.no_sse:
    jmp 0x08:KERNEL_LOAD

[BITS 16]
.bad_hdr:
    mov si, m_hdr
    mov bl, 0x0C
    call puts_col
    cli
    hlt
    jmp $



rm_idtr:
    dw 0x03FF
    dd 0x00000000

%include "arch/x86/boot/menu.inc"
%include "arch/x86/boot/disk.inc"
%include "arch/x86/boot/e820.inc"
