; =============================================================================
;  kupdate.inc - In-OS Kernel Updater for SpheraOS/32
;  Finds the exact starting LBA of the installed kernel on <drive> and writes
;  the new kernel.bin starting at that exact same sector (no backup needed).
;
;  Usage:
;    KUPDATE <drive> -find           - locate kernel start LBA (read-only)
;    KUPDATE <drive> <kernel.bin>    - verify & flash new kernel in place
;
;  Add to init/kernel.asm (after %include "shell/disk_cmds.inc"):
;    %include "shell/kupdate.inc"
;
;  Add to bss.inc command table (next to cmd_installboot):
;    dd cmd_kupdate_name, cmd_kupdate
;  And strings section:
;    cmd_kupdate_name: db 'KUPDATE', 0
; =============================================================================

KUPD_BUF        equ 0x1C000000      ; 448 MiB (above default 64 MiB INITFS)
KUPD_MAX        equ 0x04000000      ; 64 MiB max new kernel.bin size
KUPD_SCAN_MAX   equ 4096            ; scan LBA 1..4095 for kernel start
KUPD_X0_LBA     equ 409600          ; 200 MiB boundary (do not overwrite X0)

; -----------------------------------------------------------------------------
; kupd_match_snap - compare SECTOR_BUF (512 B) with BOOT_SNAP_BASE + 0x2000
; Returns ZF=1 if exact match, ZF=0 otherwise.
; -----------------------------------------------------------------------------
kupd_match_snap:
    push esi
    push edi
    push ecx
    mov esi, SECTOR_BUF
    mov edi, BOOT_SNAP_BASE + 0x2000
    mov ecx, 128
    repe cmpsd
    pop ecx
    pop edi
    pop esi
    ret

; -----------------------------------------------------------------------------
; kupd_match_hdr - check if SECTOR_BUF starts with SpheraOS head.asm header:
;   +0: 0xEB (jmp short _start)
;   +2: 0x90 (nop)
;   +3: 0x90 (nop)
;   +4: kernel byte size (64 KiB .. 120 MiB)
; Returns CF=0 if valid header, CF=1 otherwise.
; -----------------------------------------------------------------------------
kupd_match_hdr:
    cmp byte [SECTOR_BUF + 0], 0xEB
    jne .no
    cmp byte [SECTOR_BUF + 2], 0x90
    jne .no
    cmp byte [SECTOR_BUF + 3], 0x90
    jne .no
    mov eax, [SECTOR_BUF + 4]
    cmp eax, 0x00010000             ; >= 64 KiB
    jb .no
    cmp eax, 0x07800000             ; <= 120 MiB
    ja .no
    clc
    ret
.no:
    stc
    ret

; -----------------------------------------------------------------------------
; kupd_find_lba - locate kernel start LBA on drive EBX
; Output: CF=0, EAX=start_lba, EDX=method (1=exact snap, 2=header match)
;         CF=1 if not found
; -----------------------------------------------------------------------------
kupd_find_lba:
    push ebx
    push ecx
    push esi
    push edi

    mov [kupd_drv], ebx

    ; Pass 1: exact 512-byte match against running kernel snapshot (if valid)
    cmp dword [BOOT_SNAP_BASE + 0x0200], 0x504E5342   ; 'BSNP'
    jne .pass2

    ; Fast path: check LBA 16 first
    mov eax, 16
    mov ebx, [kupd_drv]
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    jc .pass2
    call kupd_match_snap
    je .found_exact_16

    ; Full scan LBA 1..KUPD_SCAN_MAX-1
    mov ecx, 1
.scan_exact:
    cmp ecx, KUPD_SCAN_MAX
    jae .pass2
    cmp ecx, 16
    je .next_exact
    mov eax, ecx
    mov ebx, [kupd_drv]
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    jc .next_exact
    call kupd_match_snap
    je .found_exact_ecx
.next_exact:
    inc ecx
    jmp .scan_exact

.found_exact_16:
    mov eax, 16
    mov edx, 1
    clc
    jmp .out
.found_exact_ecx:
    mov eax, ecx
    mov edx, 1
    clc
    jmp .out

    ; Pass 2: header signature match (useful when updating an older build)
.pass2:
    mov eax, 16
    mov ebx, [kupd_drv]
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    jc .p2_loop_init
    call kupd_match_hdr
    jnc .found_hdr_16

.p2_loop_init:
    mov ecx, 1
.scan_hdr:
    cmp ecx, KUPD_SCAN_MAX
    jae .not_found
    cmp ecx, 16
    je .next_hdr
    mov eax, ecx
    mov ebx, [kupd_drv]
    mov edi, SECTOR_BUF
    call disk_read_sector_raw
    jc .next_hdr
    call kupd_match_hdr
    jnc .found_hdr_ecx
.next_hdr:
    inc ecx
    jmp .scan_hdr

.found_hdr_16:
    mov eax, 16
    mov edx, 2
    clc
    jmp .out
.found_hdr_ecx:
    mov eax, ecx
    mov edx, 2
    clc
    jmp .out

.not_found:
    stc
.out:
    pop edi
    pop esi
    pop ecx
    pop ebx
    ret

; -----------------------------------------------------------------------------
; cmd_kupdate - shell command handler
; -----------------------------------------------------------------------------
cmd_kupdate:
    pushad
    cmp dword [argc], 3
    jb .usage

    ; Parse destination drive
    mov esi, [argv + 4]
    call parse_drive_arg
    jc .usage
    mov [kupd_drv], eax

    mov ebx, eax
    cmp byte [drv_type + ebx], DRV_TYPE_NONE
    je .no_drive

    ; Locate kernel start sector on drive
    mov esi, msg_kupd_scan
    call print_string
    mov ebx, [kupd_drv]
    call kupd_find_lba
    jc .not_found

    mov [kupd_lba], eax
    mov [kupd_match_mode], edx

    ; Print found LBA and installed kernel size from SECTOR_BUF+4
    mov esi, msg_kupd_found
    call print_string
    mov eax, [kupd_lba]
    call print_u32
    cmp dword [kupd_match_mode], 1
    jne .print_hdr_tag
    mov esi, msg_kupd_exact
    call print_string
    jmp .print_cur_sz
.print_hdr_tag:
    mov esi, msg_kupd_hdr
    call print_string
.print_cur_sz:
    mov eax, [SECTOR_BUF + 4]
    call print_u32
    mov esi, msg_kupd_bytes
    call print_string

    ; Check if second arg is "-find" (read-only)
    mov esi, [argv + 8]
    cmp byte [esi + 0], '-'
    jne .do_flash
    mov al, [esi + 1]
    or al, 0x20
    cmp al, 'f'
    jne .do_flash
    jmp .done

.do_flash:
    ; Load new kernel.bin into KUPD_BUF via api_read_file
    mov ebx, [argv + 8]
    mov ecx, KUPD_BUF
    mov edx, KUPD_MAX
    call api_read_file
    cmp eax, -1
    je .err_open
    mov [kupd_size], eax

    ; Validate size & head.asm header
    cmp eax, 0x00010000             ; >= 64 KiB
    jb .err_bad_kern
    cmp eax, KUPD_MAX
    ja .err_bad_kern
    cmp byte [KUPD_BUF + 0], 0xEB
    jne .err_bad_kern
    cmp byte [KUPD_BUF + 2], 0x90
    jne .err_bad_kern
    cmp byte [KUPD_BUF + 3], 0x90
    jne .err_bad_kern

    mov ebx, [KUPD_BUF + 4]         ; kernel_end - kernel_start
    cmp ebx, 0x00010000
    jb .err_bad_kern
    cmp ebx, eax
    ja .err_bad_kern

    ; Compute sector count & verify it fits before X0 (LBA 409600)
    add eax, 511
    shr eax, 9
    mov [kupd_secs], eax

    mov ebx, [kupd_lba]
    add ebx, eax
    cmp ebx, KUPD_X0_LBA
    ja .err_too_big

    ; Print write info
    mov esi, msg_kupd_write
    call print_string
    mov eax, [kupd_secs]
    call print_u32
    mov esi, msg_kupd_at_lba
    call print_string
    mov eax, [kupd_lba]
    call print_u32
    mov al, 10
    call print_char

    ; Write sectors starting at kupd_lba
    xor ecx, ecx
.wr_loop:
    cmp ecx, [kupd_secs]
    jae .wr_done

    test ecx, 2047
    jnz .wr_nodot
    mov al, '.'
    call print_char
.wr_nodot:

    mov esi, ecx
    shl esi, 9
    add esi, KUPD_BUF
    mov edi, SECTOR_BUF
    push ecx
    mov ecx, 128
    rep movsd
    pop ecx

    mov eax, [kupd_lba]
    add eax, ecx
    mov ebx, [kupd_drv]
    mov edi, SECTOR_BUF
    call disk_write_sector_raw
    jc .io_err

    inc ecx
    jmp .wr_loop

.wr_done:
    mov ebx, [kupd_drv]
    call disk_flush_drive

    mov esi, msg_kupd_done
    call print_string
    jmp .done

.usage:
    mov esi, msg_kupd_usage
    call print_string
    jmp .done
.no_drive:
    mov esi, msg_drive_missing
    call print_string
    jmp .done
.not_found:
    mov esi, msg_kupd_notfound
    call print_string
    jmp .done
.err_open:
    mov esi, msg_kupd_open_err
    call print_string
    jmp .done
.err_bad_kern:
    mov esi, msg_kupd_bad_kern
    call print_string
    jmp .done
.err_too_big:
    mov esi, msg_kupd_too_big
    call print_string
    jmp .done
.io_err:
    mov esi, msg_io_error
    call print_string
.done:
    popad
    ret

; --- Data ---
kupd_drv:        dd 0
kupd_lba:        dd 0
kupd_match_mode: dd 0
kupd_size:       dd 0
kupd_secs:       dd 0

msg_kupd_usage:    db 'Usage: KUPDATE <drive> <kernel.bin | -find>', 10, 0
msg_kupd_scan:     db 'Scanning drive for kernel sector...', 10, 0
msg_kupd_found:    db 'Kernel found at LBA ', 0
msg_kupd_exact:    db ' (exact match), size=', 0
msg_kupd_hdr:      db ' (header match), size=', 0
msg_kupd_bytes:    db ' bytes', 10, 0
msg_kupd_notfound: db 'ERR: kernel sector not found on drive (scanned LBA 1..4095)', 10, 0
msg_kupd_open_err: db 'ERR: cannot read kernel file', 10, 0
msg_kupd_bad_kern: db 'ERR: invalid kernel.bin (bad head.asm header or size)', 10, 0
msg_kupd_too_big:  db 'ERR: new kernel overlaps X0 partition (LBA 409600)', 10, 0
msg_kupd_write:    db 'Writing ', 0
msg_kupd_at_lba:   db ' sectors at LBA ', 0
msg_kupd_done:     db 10, 'OK: kernel updated. Reboot to apply.', 10, 0
