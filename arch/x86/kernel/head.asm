; SPDX-License-Identifier: Proprietary
; arch/x86/kernel/head.asm - Kernel 32-bit entry point

; -----------------------------------------------------------------------------
; Entry point
; -----------------------------------------------------------------------------
kernel_start:
    jmp short _start
    nop
    nop
    dd (kernel_end - kernel_start)
_start:
    cli
    cld
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    mov ss, ax
    mov esp, STACK_TOP
    movzx eax, byte [0x0500]
    test eax, eax
    setnz al
    movzx eax, al
    mov [init_sp_enabled], eax
    mov al, [0x0501]
    mov [boot_bios_drv], al

    ; Snapshot clean boot + stage2 + kernel into BOOT_SNAP_BASE (0x30000000)
    ; for zero-USB, zero-FS INSTALL <dst> command.
    mov esi, 0x00007C00         ; boot.asm (512 B)
    mov edi, BOOT_SNAP_BASE
    mov ecx, 128
    rep movsd

    mov esi, 0x00007E00         ; stage2.asm (4096 B = 8 sectors)
    mov edi, BOOT_SNAP_BASE + 0x1000
    mov ecx, 1024
    rep movsd

    mov eax, [kernel_start + 4] ; exact kernel size (bytes)
    cmp eax, 0x07800000         ; cap to 120 MiB (fits 200 MiB gap)
    jbe .snap_ksz_ok
    mov eax, 0x07800000
.snap_ksz_ok:
    mov dword [BOOT_SNAP_BASE + 0x0200], 0x504E5342   ; 'BSNP' magic
    mov [BOOT_SNAP_BASE + 0x0204], eax                ; kernel byte size
    mov ecx, eax
    add ecx, 3
    shr ecx, 2                  ; dwords
    mov esi, kernel_start
    mov edi, BOOT_SNAP_BASE + 0x2000
    rep movsd


    call serial_init
    call vga_clear
    call vga_enter_1024
    cmp byte [vga_mode_1024], 0
    je .keep_text_con
    mov byte [con_1024_active], 1
    mov byte [vga_graphics_on], 0
    call vga_clear
.keep_text_con:
    mov dword [klog_len], 0
    mov byte [KLOG_BUF], 0
    mov esi, kboot_hdr
    call print_string
    mov esi, kboot_cpu
    call klog_ok
    mov esi, kboot_snap
    call klog_info
    mov esi, kboot_serial
    call klog_ok
    cmp byte [vga_mode_1024], 0
    je .klog_vga_text
    mov esi, kboot_lfb
    call klog_ok
    jmp .klog_vga_done
.klog_vga_text:
    mov esi, kboot_vga
    call klog_info
.klog_vga_done:
    call bios_preload_extfs
    mov esi, kboot_extfs
    call klog_ok
    call idt_init
    mov esi, kboot_idt
    call klog_ok
    mov dword [cur_is_admin], 1
    mov esi, tag_info
    mov edi, msg_log_boot
    call dlog_msg
    mov esi, kboot_storage
    call klog_info
    call storage_init
    call log_drives
    mov esi, kboot_storage_ok
    call klog_ok
    call fat_init
    jnc .fat_ok
    mov esi, kboot_fat_warn
    call klog_warn
    jmp .fat_done
.fat_ok:
    mov esi, kboot_fat_ok
    call klog_ok
.fat_done:
    call auth_init
    mov esi, kboot_auth
    call klog_ok
    call mouse_init
    mov esi, kboot_mouse
    call klog_ok
    ; call usb_mouse_init

    call rtc_read
    mov esi, kboot_rtc
    call klog_ok
    mov esi, kboot_target
    call klog_info
    call print_nl
    movzx eax, byte [rtc_hour]
    imul eax, eax, 3600
    movzx ecx, byte [rtc_min]
    imul ecx, ecx, 60
    add eax, ecx
    movzx ecx, byte [rtc_sec]
    add eax, ecx
    mov [boot_sec], eax

    mov esi, banner
    call print_string

    call cmd_bootlog            ; <<< BOOTLOG ПЕРВЫМ (до init.sp)
    call print_nl

    cmp dword [init_sp_enabled], 0
    je .skip_init_sp
    mov esi, init_sp_path
    mov edx, 1
    call sp_run_path            ; <<< INIT.SP запускается ПОСЛЕ bootlog
.skip_init_sp:
    call auth_login             ; Логин
    
    ; === AUTOEXEC.SP: только после логина и только если init включён ===
    cmp dword [init_sp_enabled], 0
    je .skip_autoexec
    mov esi, tag_info
    mov edi, msg_log_autoexec
    call dlog_msg
    mov esi, autoexec_sp_path
    mov edx, 1
    call sp_run_path
.skip_autoexec:
    call shell

.hang:
    cli
    hlt
    jmp .hang


; --- Linux-style Boot Log Strings ---
kboot_hdr:        db 27, '[1;36m=== SpheraOS/32 Native Kernel Boot Sequence ===', 27, '[0m', 10, 0
kboot_cpu:        db 'Started x86-32 protected mode kernel @ 0x08000000 (ring 0)', 0
kboot_snap:       db 'Kernel/boot snapshot saved to 0x30000000 (BSNP)', 0
kboot_serial:     db 'Initialized COM1 serial debug console (115200 8N1)', 0
kboot_lfb:        db 'Initialized 1024x768 linear framebuffer console', 0
kboot_vga:        db 'Using 80x25 VGA text mode console', 0
kboot_extfs:      db 'Preloaded BIOS ExtFS image buffer', 0
kboot_idt:        db 'Loaded IDT exception handlers & int 0x60 syscall gate', 0
kboot_storage:    db 'Probing PCI/ATA/AHCI/USB mass storage controllers...', 0
kboot_storage_ok: db 'Storage subsystem initialized', 0
kboot_fat_ok:     db 'Mounted FAT32 root filesystem', 0
kboot_fat_warn:   db 'FAT32 filesystem not found or invalid (use FORMAT32)', 0
kboot_auth:       db 'Initialized security & user authentication service', 0
kboot_mouse:      db 'Initialized PS/2 input & mouse driver', 0
kboot_rtc:        db 'Synchronized hardware RTC clock', 0
kboot_target:     db 'Reached target: Interactive Shell', 0
