; =============================================================================
; USBDRV.SPH - standalone UHCI / OHCI / EHCI-handoff / xHCI USB HID Boot Mouse
;              driver & test for SpheraOS/32
; NASM: nasm -f bin usbdrv.asm -o usbdrv.bin
;       python tools/mksph.py usbdrv.bin USBDRV.SPH
; =============================================================================
[BITS 32]
[ORG 0x100000]
%include "sdk.inc"

SPH_HEADER
sph_entry:
    cld
    mov esi, banner
    call puts
    call usb_mouse_init
    jc .no_mouse

    mov esi, ctrl_prefix
    call puts
    movzx eax, byte [usb_hc_type]
    cmp al, 1
    je .is_uhci
    cmp al, 2
    je .is_ohci
    mov esi, str_xhci
    jmp .print_ctrl
.is_uhci:
    mov esi, str_uhci
    jmp .print_ctrl
.is_ohci:
    mov esi, str_ohci
.print_ctrl:
    call puts

    mov esi, ready_msg
    call puts
    call newline
    mov dword [last_packets], 0xFFFFFFFF
.loop:
    call usb_mouse_poll
    mov eax, [mouse_pkt_count]
    cmp eax, [last_packets]
    je .idle
    mov [last_packets], eax
    mov esi, report_msg
    call puts
    mov eax, [mouse_x]
    call putdec
    mov al, ' '
    call putc
    mov eax, [mouse_y]
    call putdec
    mov al, ' '
    call putc
    movzx eax, byte [mouse_buttons]
    call putdec
    mov al, ' '
    call putc
    mov eax, [mouse_wheel]
    call putdec
    call newline
.idle:
    mov ebx, 5
    SPH_CALL API_SLEEP
    jmp .loop
.no_mouse:
    mov esi, fail_msg
    call puts
    SPH_EXIT

puts:
    push eax
    push ebx
    push esi
.loop:
    lodsb
    test al, al
    jz .done
    movzx ebx, al
    mov eax, API_PUTC
    int 0x60
    jmp .loop
.done:
    pop esi
    pop ebx
    pop eax
    ret
putc:
    push eax
    push ebx
    movzx ebx, al
    mov eax, API_PUTC
    int 0x60
    pop ebx
    pop eax
    ret
newline:
    mov al, 10
    jmp putc
putdec:
    pushad
    mov ebx, 10
    xor ecx, ecx
    test eax, eax
    jnz .digits
    mov al, '0'
    call putc
    jmp .done
.digits:
    xor edx, edx
    div ebx
    add dl, '0'
    push edx
    inc ecx
    test eax, eax
    jnz .digits
.print:
    pop eax
    call putc
    loop .print
.done:
    popad
    ret

banner      db 10,'SpheraOS standalone USB HID mouse test (UHCI/OHCI/xHCI)',10,0
ctrl_prefix db 'Controller: ',0
str_uhci    db 'UHCI',10,0
str_ohci    db 'OHCI',10,0
str_xhci    db 'xHCI',10,0
ready_msg   db 'Boot mouse initialized. x y buttons wheel:',0
fail_msg    db 'No compatible USB boot mouse found.',10,0
report_msg  db 'MOUSE ',0

last_packets dd 0
mouse_x dd 160
mouse_y dd 100

; =============================================================================
; Shared DMA memory map (0x80000 .. 0x8FFFF, below 1 MiB, identity-mapped)
; =============================================================================
; UHCI
USB_FL          equ 0x80000         ; 1024-entry frame list (4 KiB aligned)
USB_QH_CTL      equ 0x81000         ; control queue head
USB_QH_INT      equ 0x81010         ; interrupt queue head
USB_TD_CTL      equ 0x82000         ; setup + up to 64 data TDs + status TD
USB_TD_INT      equ 0x82430         ; interrupt-IN TD, outside control TD array
USB_SETUP       equ 0x82500         ; 8-byte setup packet
USB_DATA        equ 0x82520         ; generic scratch data
USB_DESC        equ 0x82600         ; device/config prefix scratch
USB_CONFIG      equ 0x82800         ; configuration descriptor (512 bytes)
USB_REPORT      equ 0x82A00         ; HID report (8 bytes)

; OHCI (reuses 0x80000..0x81FFF when OHCI is active)
OHCI_HCCA       equ 0x80000         ; 256-byte HCCA (256-byte aligned)
OHCI_ED_CTL     equ 0x81000         ; 16-byte control ED
OHCI_ED_INT     equ 0x81010         ; 16-byte interrupt ED
OHCI_TD_BASE    equ 0x81100         ; control TDs (16 bytes each)
OHCI_TD_INT     equ 0x81600         ; interrupt IN TD (16 bytes)
OHCI_TD_INT_DUM equ 0x81610         ; dummy tail TD for interrupt ED

; xHCI (reuses 0x80000..0x8FFFF when xHCI is active)
XHCI_DCBAA      equ 0x80000         ; up to 256 * 8 = 2048 bytes (64B aligned)
XHCI_ERST       equ 0x81000         ; 16-byte Event Ring Segment Table
XHCI_CMD_RING   equ 0x81100         ; 64 * 16 = 1024 bytes (64B aligned)
XHCI_EVT_RING   equ 0x81500         ; 64 * 16 = 1024 bytes (64B aligned)
XHCI_EP0_RING   equ 0x83000         ; 64 * 16 = 1024 bytes (64B aligned)
XHCI_INT_RING   equ 0x83400         ; 16 * 16 = 256 bytes (64B aligned)
XHCI_DEV_CTX    equ 0x84000         ; 32 * 64 = 2048 bytes (64B aligned)
XHCI_IN_CTX     equ 0x85000         ; 33 * 64 = 2112 bytes (64B aligned)
XHCI_SCRATCH_AR equ 0x86000         ; scratchpad buffer pointer array (64B aligned)
XHCI_SCRATCH_PG equ 0x87000         ; up to 8 * 4 KiB scratchpad pages (0x87000..0x8EFFF)

; UHCI link-pointer & TD bits
UHCI_TERM       equ 1
UHCI_QH         equ 2
UHCI_TD_ACTLEN  equ 0x000007FF
UHCI_TD_NAK     equ 0x00080000
UHCI_TD_FATAL   equ 0x00760000      ; bitstuff|crc|babble|dberr|stalled
UHCI_TD_ERR     equ 0x007E0000      ; bitstuff|crc|nak|babble|dberr|stalled
UHCI_TD_ACTIVE  equ 0x00800000

; =============================================================================
; PCI configuration space & timing helpers
; =============================================================================
pci_read32:                         ; EAX = config address -> EAX = value
    push edx
    mov dx, 0xCF8
    out dx, eax
    mov dx, 0xCFC
    in eax, dx
    pop edx
    ret

pci_write32:                        ; EAX = config address, EBX = value
    push eax
    push edx
    mov dx, 0xCF8
    out dx, eax
    mov dx, 0xCFC
    mov eax, ebx
    out dx, eax
    pop edx
    pop eax
    ret

; PIT-backed sleep (EBX = ms, uses API_SLEEP; 1 tick ~ 10ms or 1ms depending on kernel)
usb_delay:
    pushad
    test ebx, ebx
    jnz .ok
    mov ebx, 1
.ok:
    SPH_CALL API_SLEEP
    popad
    ret

; =============================================================================
; EHCI companion handoff: release all ports to UHCI/OHCI companion controllers
; =============================================================================
ehci_release_all:
    pushad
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
    mov [usb_pci_addr], eax
    call pci_read32
    cmp eax, 0xFFFFFFFF
    je .next

    mov eax, [usb_pci_addr]
    or eax, 0x80000008
    call pci_read32
    shr eax, 8
    and eax, 0x00FFFFFF
    cmp eax, 0x000C0320             ; USB / EHCI
    jne .next

    ; Read BAR0 MMIO
    mov eax, [usb_pci_addr]
    or eax, 0x80000010
    call pci_read32
    test al, 1
    jnz .next
    and eax, 0xFFFFFFF0
    test eax, eax
    jz .next
    mov esi, eax                    ; ESI = EHCI cap base

    ; Enable Memory Space + Bus Master
    mov eax, [usb_pci_addr]
    or eax, 0x80000004
    call pci_read32
    or ax, 0x0006
    mov ecx, eax
    push ebx
    mov ebx, ecx
    mov eax, [usb_pci_addr]
    or eax, 0x80000004
    call pci_write32
    pop ebx

    ; BIOS-to-OS handoff via EECP (HCCPARAMS bits 15:8)
    mov eax, [esi + 0x08]
    shr eax, 8
    and eax, 0xFF
    cmp eax, 0x40
    jb .no_eecp
    mov ecx, eax
    mov eax, [usb_pci_addr]
    or eax, ecx
    call pci_read32
    test eax, 0x00010000            ; BIOS Owned?
    jz .no_eecp
    or eax, 0x01000000              ; Set OS Owned
    push ebx
    mov ebx, eax
    mov eax, [usb_pci_addr]
    or eax, ecx
    call pci_write32
    pop ebx
    mov edx, 50
.wait_bios:
    mov eax, [usb_pci_addr]
    or eax, ecx
    call pci_read32
    test eax, 0x00010000
    jz .no_eecp
    push ebx
    mov ebx, 10
    call usb_delay
    pop ebx
    dec edx
    jnz .wait_bios
.no_eecp:

    ; op_base = cap_base + CAPLENGTH
    movzx eax, byte [esi]
    add esi, eax
    ; Stop EHCI if running
    mov eax, [esi + 0x00]
    and eax, ~1
    mov [esi + 0x00], eax
    mov edx, 20
.wait_halt:
    test dword [esi + 0x04], (1 << 12)
    jnz .halted
    push ebx
    mov ebx, 5
    call usb_delay
    pop ebx
    dec edx
    jnz .wait_halt
.halted:
    ; CONFIGFLAG = 0 -> route all ports to companion UHCI/OHCI controllers
    mov dword [esi + 0x40], 0
.next:
    inc edi
    cmp edi, 8
    jb .func
    inc ebx
    cmp ebx, 32
    jb .dev
    inc ebp
    cmp ebp, 256
    jb .bus
    popad
    ret

; =============================================================================
; Common HID Boot Mouse descriptor parser (USB_CONFIG, len in usb_config_len)
; =============================================================================
usb_parse_boot_mouse:
    mov edi, USB_CONFIG
    mov esi, USB_CONFIG
    add esi, [usb_config_len]
.parse:
    cmp edi, esi
    jae .parsed
    movzx eax, byte [edi]
    test eax, eax
    jz .fail
    cmp eax, 2
    jb .fail
    mov dl, [edi+1]
    cmp dl, 4                       ; interface descriptor
    jne .not_iface
    mov byte [usb_iface_found], 0
    cmp byte [edi+5], 3             ; HID
    jne .next_desc
    cmp byte [edi+6], 1             ; boot interface
    jne .next_desc
    cmp byte [edi+7], 2             ; mouse protocol
    jne .next_desc
    mov al, [edi+2]
    mov [usb_iface], al
    mov byte [usb_iface_found], 1
    jmp .next_desc
.not_iface:
    cmp dl, 5                       ; endpoint descriptor
    jne .next_desc
    cmp byte [usb_iface_found], 0
    je .next_desc
    mov al, [edi+2]
    test al, 0x80                   ; IN endpoint
    jz .next_desc
    mov dl, [edi+3]
    and dl, 3
    cmp dl, 3                       ; interrupt endpoint
    jne .next_desc
    and al, 0x0F
    mov [usb_ep], al
    mov ax, [edi+4]
    and ax, 0x07FF
    mov [usb_ep_maxpkt], ax
    mov al, [edi+6]
    mov [usb_interval], al
    mov byte [usb_endpoint_found], 1
.next_desc:
    movzx eax, byte [edi]
    add edi, eax
    jmp .parse
.parsed:
    cmp byte [usb_endpoint_found], 0
    je .fail
    clc
    ret
.fail:
    stc
    ret

; Common HID report consumer (len in ECX, data in USB_REPORT)
usb_consume_report:
    cmp ecx, 3
    jb .skip
    mov al, [USB_REPORT]
    mov [mouse_buttons], al
    and byte [mouse_buttons], 0x07

    movsx eax, byte [USB_REPORT+1]
    add [mouse_x], eax
    cmp dword [mouse_x], 0
    jge .dx_min
    mov dword [mouse_x], 0
.dx_min:
    cmp dword [mouse_x], 319
    jle .dy
    mov dword [mouse_x], 319

.dy:
    movsx eax, byte [USB_REPORT+2]
    add [mouse_y], eax
    cmp dword [mouse_y], 0
    jge .dy_min
    mov dword [mouse_y], 0
.dy_min:
    cmp dword [mouse_y], 199
    jle .wheel
    mov dword [mouse_y], 199
.wheel:
    cmp ecx, 4
    jb .packet_done
    movsx eax, byte [USB_REPORT+3]
    add [mouse_wheel], eax
.packet_done:
    inc dword [mouse_pkt_count]
    clc
    ret
.skip:
    stc
    ret

; =============================================================================
;  1) UHCI DRIVER (0x0C0300)
; =============================================================================
uhci_control:
    pushad
    mov al, [usb_req_type]
    mov [USB_SETUP+0], al
    mov al, [usb_req]
    mov [USB_SETUP+1], al
    mov ax, [usb_req_val]
    mov [USB_SETUP+2], ax
    mov ax, [usb_req_idx]
    mov [USB_SETUP+4], ax
    mov ax, [usb_req_len]
    mov [USB_SETUP+6], ax

    mov dword [USB_TD_CTL+0], USB_TD_CTL+16+4
    mov eax, 0x18800000
    cmp byte [usb_low_speed], 0
    je .setup_speed_ok
    or eax, 0x04000000
.setup_speed_ok:
    mov [USB_TD_CTL+4], eax
    mov eax, 0x0000002D
    movzx ecx, byte [usb_addr]
    shl ecx, 8
    or eax, ecx
    or eax, (7 << 21)
    mov [USB_TD_CTL+8], eax
    mov dword [USB_TD_CTL+12], USB_SETUP

    movzx ebp, word [usb_req_len]
    xor esi, esi
    mov edi, USB_TD_CTL+16
    mov ebx, 1
    test ebp, ebp
    jz .build_status
.build_data:
    movzx ecx, byte [usb_ep_max]
    test ecx, ecx
    jnz .maxpkt_ok
    mov ecx, 8
.maxpkt_ok:
    cmp ebp, ecx
    jae .packet_ok
    mov ecx, ebp
.packet_ok:
    mov [usb_td_chunk], cx
    mov eax, edi
    add eax, 16
    or eax, 4
    mov [edi+0], eax
    mov eax, 0x18800000
    cmp byte [usb_low_speed], 0
    je .data_speed_ok
    or eax, 0x04000000
.data_speed_ok:
    mov [edi+4], eax

    mov eax, 0x69
    test byte [usb_req_type], 0x80
    jnz .pid_ready
    mov eax, 0xE1
.pid_ready:
    movzx edx, byte [usb_addr]
    shl edx, 8
    or eax, edx
    mov edx, ebx
    shl edx, 19
    or eax, edx
    movzx edx, word [usb_td_chunk]
    dec edx
    and edx, 0x7FF
    shl edx, 21
    or eax, edx
    mov [edi+8], eax
    mov eax, [usb_req_data]
    add eax, esi
    mov [edi+12], eax

    movzx ecx, word [usb_td_chunk]
    add esi, ecx
    sub ebp, ecx
    xor ebx, 1
    add edi, 16
    test ebp, ebp
    jnz .build_data

.build_status:
    mov dword [edi+0], UHCI_TERM
    mov eax, 0x18800000
    cmp byte [usb_low_speed], 0
    je .status_speed_ok
    or eax, 0x04000000
.status_speed_ok:
    mov [edi+4], eax
    mov eax, 1 << 19
    movzx edx, byte [usb_addr]
    shl edx, 8
    or eax, edx
    or eax, 0xFFE00000
    test byte [usb_req_type], 0x80
    jz .status_in
    or eax, 0xE1
    jmp .status_pid
.status_in:
    or eax, 0x69
.status_pid:
    mov [edi+8], eax
    mov dword [edi+12], 0

    cmp word [usb_req_len], 0
    jne .link_last_data
    mov dword [USB_TD_CTL+0], USB_TD_CTL+16
    jmp .run
.link_last_data:
    movzx eax, word [usb_req_len]
    movzx ecx, byte [usb_ep_max]
    test ecx, ecx
    jnz .count_ok
    mov ecx, 8
.count_ok:
    dec eax
    xor edx, edx
    div ecx
    inc eax
    shl eax, 4
    add eax, USB_TD_CTL+16
    sub eax, 16
    mov edx, edi
    or edx, 4
    mov [eax], edx

.run:
    mov dword [USB_QH_CTL+4], USB_TD_CTL
    mov ecx, 3000000
.wait:
    mov eax, [edi+4]
    test eax, UHCI_TD_ACTIVE
    jz .complete
    pause
    loop .wait
    mov dword [USB_QH_CTL+4], UHCI_TERM
    stc
    jmp .out
.complete:
    mov dword [USB_QH_CTL+4], UHCI_TERM
    test eax, UHCI_TD_FATAL
    jnz .fail
    mov eax, [USB_TD_CTL+4]
    test eax, UHCI_TD_FATAL
    jnz .fail
    movzx ecx, word [usb_req_len]
    test ecx, ecx
    jz .success
    mov edi, USB_TD_CTL+16
.check_data:
    mov eax, [edi+4]
    test eax, UHCI_TD_FATAL
    jnz .fail
    movzx eax, byte [usb_ep_max]
    test eax, eax
    jnz .check_max_ok
    mov eax, 8
.check_max_ok:
    sub ecx, eax
    add edi, 16
    test ecx, ecx
    jg .check_data
.success:
    clc
    jmp .out
.fail:
    stc
.out:
    popad
    ret

uhci_arm_interrupt:
    mov dword [USB_TD_INT+0], UHCI_TERM
    mov eax, 0x18800000
    cmp byte [usb_low_speed], 0
    je .int_speed_ok
    or eax, 0x04000000
.int_speed_ok:
    mov [USB_TD_INT+4], eax
    mov eax, 0x69
    movzx ecx, byte [usb_addr]
    shl ecx, 8
    or eax, ecx
    movzx ecx, byte [usb_ep]
    shl ecx, 15
    or eax, ecx
    mov ecx, [usb_int_toggle]
    shl ecx, 19
    or eax, ecx
    movzx ecx, word [usb_ep_maxpkt]
    test ecx, ecx
    jnz .len_ok
    mov ecx, 8
.len_ok:
    dec ecx
    and ecx, 0x7FF
    shl ecx, 21
    or eax, ecx
    mov [USB_TD_INT+8], eax
    mov dword [USB_TD_INT+12], USB_REPORT
    mov dword [USB_QH_INT+4], USB_TD_INT
    ret

uhci_enumerate:
    pushad
    mov byte [usb_addr], 0
    mov byte [usb_ep_max], 8
    mov byte [usb_iface_found], 0
    mov byte [usb_endpoint_found], 0
    mov dword [usb_int_toggle], 0
    mov byte [usb_mouse_ready], 0

    mov byte [usb_req_type], 0x80
    mov byte [usb_req], 6
    mov word [usb_req_val], 0x0100
    mov word [usb_req_idx], 0
    mov word [usb_req_len], 18
    mov dword [usb_req_data], USB_DESC
    call uhci_control
    jc .fail
    cmp byte [USB_DESC], 18
    jb .fail
    cmp byte [USB_DESC+1], 1
    jne .fail
    mov al, [USB_DESC+7]
    test al, al
    jz .max_ok
    mov [usb_ep_max], al
.max_ok:

    mov byte [usb_req_type], 0x00
    mov byte [usb_req], 5
    mov word [usb_req_val], 1
    mov word [usb_req_idx], 0
    mov word [usb_req_len], 0
    mov dword [usb_req_data], 0
    call uhci_control
    jc .fail
    mov byte [usb_addr], 1
    mov ebx, 15
    call usb_delay

    mov byte [usb_req_type], 0x80
    mov byte [usb_req], 6
    mov word [usb_req_val], 0x0200
    mov word [usb_req_idx], 0
    mov word [usb_req_len], 9
    mov dword [usb_req_data], USB_DESC
    call uhci_control
    jc .fail
    movzx eax, word [USB_DESC+2]
    test eax, eax
    jz .fail
    cmp eax, 512
    jbe .cfg_len_ok
    mov eax, 512
.cfg_len_ok:
    mov [usb_config_len], eax

    mov word [usb_req_len], ax
    mov dword [usb_req_data], USB_CONFIG
    call uhci_control
    jc .fail

    call usb_parse_boot_mouse
    jc .fail

    mov byte [usb_req_type], 0x00
    mov byte [usb_req], 9
    mov word [usb_req_val], 1
    mov word [usb_req_idx], 0
    mov word [usb_req_len], 0
    mov dword [usb_req_data], 0
    call uhci_control
    jc .fail

    mov byte [usb_req_type], 0x21
    mov byte [usb_req], 0x0B
    mov word [usb_req_val], 0
    movzx eax, byte [usb_iface]
    mov [usb_req_idx], ax
    mov word [usb_req_len], 0
    mov dword [usb_req_data], 0
    call uhci_control
    jc .fail

    ; SET_IDLE is optional on some real mice; ignore STALL
    mov byte [usb_req_type], 0x21
    mov byte [usb_req], 0x0A
    mov word [usb_req_val], 0
    movzx eax, byte [usb_iface]
    mov [usb_req_idx], ax
    mov word [usb_req_len], 0
    mov dword [usb_req_data], 0
    call uhci_control

    call uhci_arm_interrupt
    mov byte [usb_mouse_ready], 1
    mov byte [usb_hc_type], 1
    popad
    clc
    ret
.fail:
    mov byte [usb_mouse_ready], 0
    popad
    stc
    ret

uhci_try_controller:                ; [usb_hc_base] set -> CF=0 if mouse found
    pushad
    mov edi, USB_FL
    mov eax, USB_QH_CTL
    or eax, UHCI_QH
    mov ecx, 1024
    rep stosd

    mov edi, USB_QH_CTL
    xor eax, eax
    mov ecx, 0x3000
    rep stosb

    mov eax, USB_QH_INT
    or eax, UHCI_QH
    mov [USB_QH_CTL+0], eax
    mov dword [USB_QH_CTL+4], UHCI_TERM
    mov dword [USB_QH_INT+0], UHCI_TERM
    mov dword [USB_QH_INT+4], UHCI_TERM

    mov dx, [usb_hc_base]
    mov ax, 0x0002
    out dx, ax
    mov ecx, 100000
.rst:
    in ax, dx
    test ax, 2
    jz .rst_done
    pause
    loop .rst
.rst_done:
    xor ax, ax
    out dx, ax
    mov ebx, 20
    call usb_delay

    mov dx, [usb_hc_base]
    add dx, 8
    mov eax, USB_FL
    out dx, eax
    mov dx, [usb_hc_base]
    add dx, 6
    xor ax, ax
    out dx, ax
    mov dx, [usb_hc_base]
    add dx, 0x0C
    mov al, 64
    out dx, al
    mov dx, [usb_hc_base]
    add dx, 2
    mov ax, 0x003F
    out dx, ax
    mov dx, [usb_hc_base]
    mov ax, 0x00C1
    out dx, ax
    mov ebx, 20
    call usb_delay

    mov byte [usb_port], 0
.port:
    movzx eax, byte [usb_port]
    shl eax, 1
    mov dx, [usb_hc_base]
    add dx, 0x10
    add dx, ax
    in ax, dx
    test ax, 1
    jz .next_port
    mov byte [usb_low_speed], 0
    test ax, 0x0100
    jz .speed_known
    mov byte [usb_low_speed], 1
.speed_known:
    or ax, 0x0200
    out dx, ax
    mov ebx, 50
    call usb_delay
    in ax, dx
    and ax, 0xFDFF
    out dx, ax
    mov ebx, 15
    call usb_delay

    in ax, dx
    or ax, 0x000A
    out dx, ax
    in ax, dx
    test ax, 0x0004
    jnz .enabled
    or ax, 0x0004
    out dx, ax
    mov ebx, 15
    call usb_delay
    in ax, dx
    test ax, 0x0004
    jz .next_port
.enabled:
    call uhci_enumerate
    jnc .found
.next_port:
    inc byte [usb_port]
    cmp byte [usb_port], 2
    jb .port
    popad
    stc
    ret
.found:
    popad
    clc
    ret

uhci_scan_all:
    pushad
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
    mov [usb_pci_addr], eax
    call pci_read32
    cmp eax, 0xFFFFFFFF
    je .next
    mov eax, [usb_pci_addr]
    or eax, 0x80000008
    call pci_read32
    shr eax, 8
    and eax, 0x00FFFFFF
    cmp eax, 0x000C0300             ; USB / UHCI
    jne .next

    mov eax, [usb_pci_addr]
    or eax, 0x80000020
    call pci_read32
    test al, 1
    jz .next
    and eax, 0xFFFFFFE0
    test eax, eax
    jz .next
    mov [usb_hc_base], eax

    ; Enable I/O space and bus mastering
    mov eax, [usb_pci_addr]
    or eax, 0x80000004
    call pci_read32
    or ax, 0x0005
    push ebx
    mov ebx, eax
    mov eax, [usb_pci_addr]
    or eax, 0x80000004
    call pci_write32

    ; Clear BIOS Legacy Support (PCI reg 0xC0)
    mov eax, [usb_pci_addr]
    or eax, 0x800000C0
    call pci_read32
    and eax, ~0x8F00
    mov ebx, eax
    mov eax, [usb_pci_addr]
    or eax, 0x800000C0
    call pci_write32
    pop ebx

    call uhci_try_controller
    jnc .found
.next:
    inc edi
    cmp edi, 8
    jb .func
    inc ebx
    cmp ebx, 32
    jb .dev
    inc ebp
    cmp ebp, 256
    jb .bus
    popad
    stc
    ret
.found:
    popad
    clc
    ret

uhci_mouse_poll:
    mov eax, [USB_TD_INT+4]
    test eax, UHCI_TD_ACTIVE
    jnz .ret
    test eax, UHCI_TD_ERR
    jnz .rearm
    mov ecx, eax
    inc ecx
    and ecx, UHCI_TD_ACTLEN
    call usb_consume_report
    jc .rearm
    xor dword [usb_int_toggle], 1
.rearm:
    call uhci_arm_interrupt
.ret:
    ret

; =============================================================================
;  2) OHCI DRIVER (0x0C0310)
; =============================================================================
ohci_control:
    pushad
    mov al, [usb_req_type]
    mov [USB_SETUP+0], al
    mov al, [usb_req]
    mov [USB_SETUP+1], al
    mov ax, [usb_req_val]
    mov [USB_SETUP+2], ax
    mov ax, [usb_req_idx]
    mov [USB_SETUP+4], ax
    mov ax, [usb_req_len]
    mov [USB_SETUP+6], ax

    mov edi, OHCI_TD_BASE
    ; SETUP TD: CC=0xF, EC=0, T=10b (DATA0), DI=111b, DP=00b (SETUP), R=1
    mov dword [edi+0], 0xF2E40000
    mov dword [edi+4], USB_SETUP
    mov eax, edi
    add eax, 16
    mov [edi+8], eax
    mov dword [edi+12], USB_SETUP+7

    add edi, 16
    movzx ebp, word [usb_req_len]
    test ebp, ebp
    jz .status_td

    ; DATA TD: CC=0xF, T=11b (DATA1), DI=111b, DP=10b(IN) or 01b(OUT), R=1
    mov eax, 0xF3E40000
    test byte [usb_req_type], 0x80
    jnz .dp_in
    or eax, (1 << 19)               ; DP = OUT
    jmp .dp_ok
.dp_in:
    or eax, (2 << 19)               ; DP = IN
.dp_ok:
    mov [edi+0], eax
    mov eax, [usb_req_data]
    mov [edi+4], eax
    mov edx, eax
    add edx, ebp
    dec edx
    mov [edi+12], edx
    mov eax, edi
    add eax, 16
    mov [edi+8], eax
    add edi, 16

.status_td:
    ; STATUS TD: CC=0xF, T=11b (DATA1), DI=111b, R=1, opposite DP, 0 bytes
    mov eax, 0xF3E40000
    test byte [usb_req_type], 0x80
    jz .st_in
    or eax, (1 << 19)               ; OUT status
    jmp .st_ok
.st_in:
    or eax, (2 << 19)               ; IN status
.st_ok:
    mov [edi+0], eax
    mov dword [edi+4], 0
    mov eax, edi
    add eax, 16                     ; dummy tail TD
    mov [edi+8], eax
    mov dword [edi+12], 0

    ; Dummy tail TD
    add edi, 16
    mov dword [edi+0], 0xF0000000
    mov dword [edi+4], 0
    mov dword [edi+8], 0
    mov dword [edi+12], 0

    ; Configure OHCI_ED_CTL
    movzx eax, byte [usb_ep_max]
    test eax, eax
    jnz .mps_ok
    mov eax, 8
.mps_ok:
    shl eax, 16
    movzx ecx, byte [usb_addr]
    or eax, ecx
    cmp byte [usb_low_speed], 0
    je .ed_spd_ok
    or eax, (1 << 13)
.ed_spd_ok:
    mov [OHCI_ED_CTL+0], eax
    mov [OHCI_ED_CTL+4], edi        ; TailP = dummy TD
    mov dword [OHCI_ED_CTL+8], OHCI_TD_BASE ; HeadP
    mov dword [OHCI_ED_CTL+12], 0

    mov esi, [usb_hc_base]
    mov dword [esi + 0x20], OHCI_ED_CTL ; HcControlHeadED
    mov dword [esi + 0x24], 0           ; HcControlCurrentED
    or dword [esi + 0x08], 0x02         ; CLF (ControlListFilled)

    mov ecx, 3000000
.wait:
    mov eax, [OHCI_ED_CTL+8]
    test eax, 1                     ; Halted?
    jnz .fail_stop
    and eax, ~0xF
    cmp eax, edi                    ; HeadP == TailP?
    je .done_ok
    pause
    loop .wait
.fail_stop:
    mov dword [esi + 0x20], 0
    popad
    stc
    ret
.done_ok:
    mov dword [esi + 0x20], 0
    ; Check STATUS TD CC (bits 31:28): 0=NoError, 9=DataUnderrun
    mov eax, [edi-16]
    shr eax, 28
    test eax, eax
    jz .ok
    cmp eax, 9
    je .ok
    popad
    stc
    ret
.ok:
    popad
    clc
    ret

ohci_arm_interrupt:
    mov dword [OHCI_TD_INT+0], 0xF0E40000 ; CC=0xF, T=00 (from ED), DI=111, DP=00 (from ED), R=1
    mov dword [OHCI_TD_INT+4], USB_REPORT
    mov dword [OHCI_TD_INT+8], OHCI_TD_INT_DUM
    movzx eax, word [usb_ep_maxpkt]
    test eax, eax
    jnz .len_ok
    mov eax, 8
.len_ok:
    add eax, USB_REPORT - 1
    mov [OHCI_TD_INT+12], eax

    mov dword [OHCI_TD_INT_DUM+0], 0xF0000000
    mov dword [OHCI_TD_INT_DUM+4], 0
    mov dword [OHCI_TD_INT_DUM+8], 0
    mov dword [OHCI_TD_INT_DUM+12], 0

    mov eax, [OHCI_ED_INT+8]
    and eax, 2                      ; preserve toggleCarry
    or eax, OHCI_TD_INT
    mov [OHCI_ED_INT+8], eax
    ret

ohci_enumerate:
    pushad
    mov byte [usb_addr], 0
    mov byte [usb_ep_max], 8
    mov byte [usb_iface_found], 0
    mov byte [usb_endpoint_found], 0
    mov byte [usb_mouse_ready], 0

    mov byte [usb_req_type], 0x80
    mov byte [usb_req], 6
    mov word [usb_req_val], 0x0100
    mov word [usb_req_idx], 0
    mov word [usb_req_len], 18
    mov dword [usb_req_data], USB_DESC
    call ohci_control
    jc .fail
    cmp byte [USB_DESC], 18
    jb .fail
    cmp byte [USB_DESC+1], 1
    jne .fail
    mov al, [USB_DESC+7]
    test al, al
    jz .max_ok
    mov [usb_ep_max], al
.max_ok:

    mov byte [usb_req_type], 0x00
    mov byte [usb_req], 5
    mov word [usb_req_val], 1
    mov word [usb_req_idx], 0
    mov word [usb_req_len], 0
    mov dword [usb_req_data], 0
    call ohci_control
    jc .fail
    mov byte [usb_addr], 1
    mov ebx, 15
    call usb_delay

    mov byte [usb_req_type], 0x80
    mov byte [usb_req], 6
    mov word [usb_req_val], 0x0200
    mov word [usb_req_idx], 0
    mov word [usb_req_len], 9
    mov dword [usb_req_data], USB_DESC
    call ohci_control
    jc .fail
    movzx eax, word [USB_DESC+2]
    test eax, eax
    jz .fail
    cmp eax, 512
    jbe .cfg_len_ok
    mov eax, 512
.cfg_len_ok:
    mov [usb_config_len], eax

    mov word [usb_req_len], ax
    mov dword [usb_req_data], USB_CONFIG
    call ohci_control
    jc .fail

    call usb_parse_boot_mouse
    jc .fail

    mov byte [usb_req_type], 0x00
    mov byte [usb_req], 9
    mov word [usb_req_val], 1
    mov word [usb_req_idx], 0
    mov word [usb_req_len], 0
    mov dword [usb_req_data], 0
    call ohci_control
    jc .fail

    mov byte [usb_req_type], 0x21
    mov byte [usb_req], 0x0B
    mov word [usb_req_val], 0
    movzx eax, byte [usb_iface]
    mov [usb_req_idx], ax
    mov word [usb_req_len], 0
    mov dword [usb_req_data], 0
    call ohci_control
    jc .fail

    mov byte [usb_req_type], 0x21
    mov byte [usb_req], 0x0A
    mov word [usb_req_val], 0
    movzx eax, byte [usb_iface]
    mov [usb_req_idx], ax
    mov word [usb_req_len], 0
    mov dword [usb_req_data], 0
    call ohci_control

    ; Setup OHCI_ED_INT: FA=1, EN=usb_ep, D=10b(IN), S=usb_low_speed, MPS
    movzx eax, word [usb_ep_maxpkt]
    test eax, eax
    jnz .mps_int_ok
    mov eax, 8
.mps_int_ok:
    shl eax, 16
    or eax, (2 << 11)               ; D = IN
    movzx ecx, byte [usb_ep]
    shl ecx, 7
    or eax, ecx
    movzx ecx, byte [usb_addr]
    or eax, ecx
    cmp byte [usb_low_speed], 0
    je .int_spd_ok
    or eax, (1 << 13)
.int_spd_ok:
    mov [OHCI_ED_INT+0], eax
    mov dword [OHCI_ED_INT+4], OHCI_TD_INT_DUM
    mov dword [OHCI_ED_INT+8], OHCI_TD_INT_DUM
    mov dword [OHCI_ED_INT+12], 0

    call ohci_arm_interrupt

    ; Hook OHCI_ED_INT into all 32 HCCA interrupt table entries
    mov edi, OHCI_HCCA
    mov eax, OHCI_ED_INT
    mov ecx, 32
    rep stosd

    mov byte [usb_mouse_ready], 1
    mov byte [usb_hc_type], 2
    popad
    clc
    ret
.fail:
    mov byte [usb_mouse_ready], 0
    popad
    stc
    ret

ohci_try_controller:
    pushad
    mov esi, [usb_hc_base]

    ; SMM/BIOS ownership handoff
    test dword [esi + 0x04], 0x100  ; HcControl.IR
    jz .no_smm
    mov dword [esi + 0x08], 0x08    ; HcCommandStatus.OCR
    mov ecx, 50
.wait_smm:
    test dword [esi + 0x04], 0x100
    jz .no_smm
    mov ebx, 10
    call usb_delay
    dec ecx
    jnz .wait_smm
.no_smm:

    mov dword [esi + 0x14], 0x8000007F ; HcInterruptDisable
    mov dword [esi + 0x08], 1          ; HcCommandStatus.HCR
    mov ecx, 20
.wait_hcr:
    test dword [esi + 0x08], 1
    jz .hcr_done
    mov ebx, 2
    call usb_delay
    dec ecx
    jnz .wait_hcr
.hcr_done:

    mov edi, OHCI_HCCA
    xor eax, eax
    mov ecx, 256
    rep stosb

    mov dword [esi + 0x18], OHCI_HCCA
    mov dword [esi + 0x20], 0
    mov dword [esi + 0x24], 0
    mov dword [esi + 0x34], 0xA7782EDF ; HcFmInterval (FIT + FSMPS + FI=0x2EDF)
    mov dword [esi + 0x40], 0x00002A2F ; HcPeriodicStart
    mov dword [esi + 0x04], 0x00000094 ; HcControl: Operational + CLE + PLE
    mov dword [esi + 0x50], 0x00010000 ; HcRhStatus.LPSC (power ports)
    mov ebx, 25
    call usb_delay

    mov eax, [esi + 0x48]           ; HcRhDescriptorA
    and eax, 0xFF
    cmp eax, 15
    jbe .nports_ok
    mov eax, 15
.nports_ok:
    mov [usb_max_ports], al
    mov byte [usb_port], 0
.port:
    movzx eax, byte [usb_port]
    cmp al, [usb_max_ports]
    jae .fail
    shl eax, 2
    lea edx, [esi + 0x54 + eax]
    mov eax, [edx]
    test eax, 1                     ; CCS
    jz .next_port

    mov dword [edx], 0x00000010     ; PRS (reset port)
    mov ebx, 50
    call usb_delay
    mov dword [edx], 0x001F0000     ; clear change bits
    mov ebx, 15
    call usb_delay

    mov eax, [edx]
    test eax, 1
    jz .next_port
    test eax, 2                     ; PES (enabled?)
    jz .next_port

    mov byte [usb_low_speed], 0
    test eax, 0x0200                ; LSDA
    jz .spd_ok
    mov byte [usb_low_speed], 1
.spd_ok:
    call ohci_enumerate
    jnc .found
.next_port:
    inc byte [usb_port]
    jmp .port
.fail:
    popad
    stc
    ret
.found:
    popad
    clc
    ret

ohci_scan_all:
    pushad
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
    mov [usb_pci_addr], eax
    call pci_read32
    cmp eax, 0xFFFFFFFF
    je .next
    mov eax, [usb_pci_addr]
    or eax, 0x80000008
    call pci_read32
    shr eax, 8
    and eax, 0x00FFFFFF
    cmp eax, 0x000C0310             ; USB / OHCI
    jne .next

    mov eax, [usb_pci_addr]
    or eax, 0x80000010
    call pci_read32
    test al, 1
    jnz .next
    and eax, 0xFFFFFFF0
    test eax, eax
    jz .next
    mov [usb_hc_base], eax

    mov eax, [usb_pci_addr]
    or eax, 0x80000004
    call pci_read32
    or ax, 0x0006                   ; Memory Space + Bus Master
    push ebx
    mov ebx, eax
    mov eax, [usb_pci_addr]
    or eax, 0x80000004
    call pci_write32
    pop ebx

    call ohci_try_controller
    jnc .found
.next:
    inc edi
    cmp edi, 8
    jb .func
    inc ebx
    cmp ebx, 32
    jb .dev
    inc ebp
    cmp ebp, 256
    jb .bus
    popad
    stc
    ret
.found:
    popad
    clc
    ret

ohci_mouse_poll:
    mov eax, [OHCI_ED_INT+8]
    and eax, ~0xF
    cmp eax, OHCI_TD_INT_DUM
    jne .ret

    mov eax, [OHCI_TD_INT+0]
    shr eax, 28
    test eax, eax
    jz .ok
    cmp eax, 9                      ; DataUnderrun (short report)
    jne .rearm
.ok:
    ; actual length = BE - CBP + 1 (if CBP != 0)
    mov ecx, [OHCI_TD_INT+4]
    test ecx, ecx
    jz .full_len
    mov eax, [OHCI_TD_INT+12]
    sub eax, ecx
    inc eax
    movzx ecx, word [usb_ep_maxpkt]
    sub ecx, eax
    jmp .got_len
.full_len:
    movzx ecx, word [usb_ep_maxpkt]
.got_len:
    call usb_consume_report
.rearm:
    call ohci_arm_interrupt
.ret:
    ret

; =============================================================================
;  3) xHCI DRIVER (0x0C0330)
; =============================================================================
xhci_ring_cmd:                      ; EAX=DW0, EBX=DW1, ECX=DW2, EDX=DW3 -> CF=1 on error, EAX=evt_dw2, EDX=evt_dw3
    push esi
    push edi
    mov esi, [xhci_cmd_idx]
    shl esi, 4
    add esi, XHCI_CMD_RING
    mov [esi+0], eax
    mov [esi+4], ebx
    mov [esi+8], ecx
    mov eax, [xhci_cmd_pcs]
    or edx, eax
    mov [esi+12], edx

    inc dword [xhci_cmd_idx]
    cmp dword [xhci_cmd_idx], 63
    jb .no_wrap
    ; Write Link TRB at index 63
    mov edi, XHCI_CMD_RING + 63*16
    mov dword [edi+0], XHCI_CMD_RING
    mov dword [edi+4], 0
    mov dword [edi+8], 0
    mov eax, (6 << 10) | (1 << 1)   ; Link TRB + Toggle Cycle
    or eax, [xhci_cmd_pcs]
    mov [edi+12], eax
    mov dword [xhci_cmd_idx], 0
    xor dword [xhci_cmd_pcs], 1
.no_wrap:
    ; Ring Doorbell 0 (Host Controller)
    mov edi, [xhci_db_base]
    mov dword [edi], 0

    mov al, 33                      ; Command Completion Event
    call xhci_wait_event
    pop edi
    pop esi
    ret

xhci_wait_event:                    ; AL=expected TRB type (32/33) -> CF=1 on error, EAX=DW2, EDX=DW3
    push ebx
    push ecx
    push esi
    push edi
    movzx edi, al
    mov ecx, 4000000
.poll:
    mov esi, [xhci_evt_idx]
    shl esi, 4
    add esi, XHCI_EVT_RING
    mov eax, [esi+12]
    and eax, 1
    cmp eax, [xhci_evt_ccs]
    je .got_evt
    pause
    loop .poll
    pop edi
    pop esi
    pop ecx
    pop ebx
    stc
    ret
.got_evt:
    mov eax, [esi+8]                ; DW2: Completion Code in bits 31:24
    mov edx, [esi+12]               ; DW3: Type in bits 15:10, SlotID in bits 31:24
    push eax

    inc dword [xhci_evt_idx]
    cmp dword [xhci_evt_idx], 64
    jb .evt_no_wrap
    mov dword [xhci_evt_idx], 0
    xor dword [xhci_evt_ccs], 1
.evt_no_wrap:
    mov esi, [xhci_evt_idx]
    shl esi, 4
    add esi, XHCI_EVT_RING
    or esi, 8                       ; Clear Event Handler Busy
    mov ebx, [xhci_rt_base]
    mov [ebx + 0x20 + 0x18], esi
    mov dword [ebx + 0x20 + 0x1C], 0

    pop eax
    ; Check event type (DW3 bits 15:10) - skip unrelated events like Port Status Change (34)
    mov ebx, edx
    shr ebx, 10
    and ebx, 0x3F
    cmp ebx, edi
    jne .poll

    mov ebx, eax
    shr ebx, 24
    cmp bl, 1                       ; 1 = Success
    je .ok
    cmp bl, 13                      ; 13 = Short Packet
    je .ok
    pop edi
    pop esi
    pop ecx
    pop ebx
    stc
    ret
.ok:
    pop edi
    pop esi
    pop ecx
    pop ebx
    clc
    ret

xhci_ep0_push:                      ; EAX=DW0, EBX=DW1, ECX=DW2, EDX=DW3
    push esi
    push edi
    mov esi, [xhci_ep0_idx]
    shl esi, 4
    add esi, XHCI_EP0_RING
    mov [esi+0], eax
    mov [esi+4], ebx
    mov [esi+8], ecx
    or edx, [xhci_ep0_pcs]
    mov [esi+12], edx

    inc dword [xhci_ep0_idx]
    cmp dword [xhci_ep0_idx], 63
    jb .done
    mov edi, XHCI_EP0_RING + 63*16
    mov dword [edi+0], XHCI_EP0_RING
    mov dword [edi+4], 0
    mov dword [edi+8], 0
    mov eax, (6 << 10) | (1 << 1)
    or eax, [xhci_ep0_pcs]
    mov [edi+12], eax
    mov dword [xhci_ep0_idx], 0
    xor dword [xhci_ep0_pcs], 1
.done:
    pop edi
    pop esi
    ret

xhci_control:
    pushad
    ; 1) Setup Stage TRB (type=2, IDT=1)
    movzx eax, byte [usb_req_type]
    movzx ecx, byte [usb_req]
    shl ecx, 8
    or eax, ecx
    movzx ecx, word [usb_req_val]
    shl ecx, 16
    or eax, ecx                     ; DW0: bmRequestType | bRequest | wValue

    movzx ebx, word [usb_req_idx]
    movzx ecx, word [usb_req_len]
    shl ecx, 16
    or ebx, ecx                     ; DW1: wIndex | wLength

    mov ecx, 8                      ; DW2: TRB Transfer Length = 8
    mov edx, (2 << 10) | (1 << 6)   ; Setup Stage + IDT
    cmp word [usb_req_len], 0
    je .no_data_trt
    test byte [usb_req_type], 0x80
    jnz .trt_in
    or edx, (2 << 16)               ; TRT = OUT Data Stage
    jmp .push_setup
.trt_in:
    or edx, (3 << 16)               ; TRT = IN Data Stage
    jmp .push_setup
.no_data_trt:
    ; TRT = 0 (No Data Stage)
.push_setup:
    call xhci_ep0_push

    ; 2) Optional Data Stage TRB (type=3)
    cmp word [usb_req_len], 0
    je .push_status
    mov eax, [usb_req_data]
    xor ebx, ebx
    movzx ecx, word [usb_req_len]
    mov edx, (3 << 10)              ; Data Stage
    test byte [usb_req_type], 0x80
    jz .data_out
    or edx, (1 << 16) | (1 << 2)    ; DIR=IN + ISP
.data_out:
    call xhci_ep0_push

.push_status:
    ; 3) Status Stage TRB (type=4, IOC=1)
    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
    mov edx, (4 << 10) | (1 << 5)   ; Status Stage + IOC
    cmp word [usb_req_len], 0
    je .st_in
    test byte [usb_req_type], 0x80
    jnz .st_out                     ; IN data -> OUT status (DIR=0)
.st_in:
    or edx, (1 << 16)               ; DIR=IN
.st_out:
    call xhci_ep0_push

    ; Ring Slot Doorbell target=1 (EP0)
    movzx eax, byte [xhci_slot_id]
    shl eax, 2
    add eax, [xhci_db_base]
    mov dword [eax], 1

    mov al, 32                      ; Transfer Event
    call xhci_wait_event
    jc .fail
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

xhci_arm_interrupt:
    pushad
    mov esi, [xhci_int_idx]
    shl esi, 4
    add esi, XHCI_INT_RING
    mov dword [esi+0], USB_REPORT
    mov dword [esi+4], 0
    movzx eax, word [usb_ep_maxpkt]
    test eax, eax
    jnz .len_ok
    mov eax, 8
.len_ok:
    mov [esi+8], eax
    mov eax, (1 << 10) | (1 << 5) | (1 << 2) ; Normal TRB + IOC + ISP
    or eax, [xhci_int_pcs]
    mov [esi+12], eax

    inc dword [xhci_int_idx]
    cmp dword [xhci_int_idx], 15
    jb .ring_db
    mov edi, XHCI_INT_RING + 15*16
    mov dword [edi+0], XHCI_INT_RING
    mov dword [edi+4], 0
    mov dword [edi+8], 0
    mov eax, (6 << 10) | (1 << 1)
    or eax, [xhci_int_pcs]
    mov [edi+12], eax
    mov dword [xhci_int_idx], 0
    xor dword [xhci_int_pcs], 1
.ring_db:
    movzx eax, byte [xhci_slot_id]
    shl eax, 2
    add eax, [xhci_db_base]
    movzx ecx, byte [xhci_int_dci]
    mov [eax], ecx
    popad
    ret

xhci_enumerate:
    pushad
    mov byte [usb_iface_found], 0
    mov byte [usb_endpoint_found], 0
    mov byte [usb_mouse_ready], 0

    ; 1) Enable Slot Command (TRB Type 9)
    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
    mov edx, (9 << 10)
    call xhci_ring_cmd
    jc .fail
    shr edx, 24
    test dl, dl
    jz .fail
    mov [xhci_slot_id], dl

    ; Zero Device Context & Input Context
    mov edi, XHCI_DEV_CTX
    xor eax, eax
    mov ecx, 2048
    rep stosb
    mov edi, XHCI_IN_CTX
    mov ecx, 2112
    rep stosb

    ; Point DCBAA[slot_id] -> XHCI_DEV_CTX
    movzx eax, byte [xhci_slot_id]
    shl eax, 3
    mov dword [XHCI_DCBAA + eax], XHCI_DEV_CTX
    mov dword [XHCI_DCBAA + eax + 4], 0

    ; Reset EP0 ring state
    mov edi, XHCI_EP0_RING
    xor eax, eax
    mov ecx, 1024
    rep stosb
    mov dword [xhci_ep0_idx], 0
    mov dword [xhci_ep0_pcs], 1

    ; Build Input Context (Slot + EP0)
    ; Input Control Context at XHCI_IN_CTX + 0: AddFlags = 0x03
    mov dword [XHCI_IN_CTX + 4], 0x00000003

    ; Slot Context at XHCI_IN_CTX + ctx_size
    mov esi, XHCI_IN_CTX
    add esi, [xhci_ctx_size]
    movzx eax, byte [xhci_port_spd]
    shl eax, 20
    or eax, (1 << 27)               ; Context Entries = 1
    mov [esi + 0], eax
    movzx eax, byte [usb_port]
    inc eax                         ; 1-based root hub port
    shl eax, 16
    mov [esi + 4], eax

    ; EP0 Context at XHCI_IN_CTX + 2 * ctx_size
    add esi, [xhci_ctx_size]
    movzx eax, word [xhci_ep0_mps]
    shl eax, 16
    or eax, (4 << 3) | (3 << 1)     ; EPType=4 (Ctrl Bidir), CErr=3
    mov [esi + 4], eax
    mov dword [esi + 8], XHCI_EP0_RING | 1
    mov dword [esi + 12], 0
    mov dword [esi + 16], 8         ; Average TRB Length = 8

    ; 2) Address Device Command (TRB Type 11, BSR=0)
    mov eax, XHCI_IN_CTX
    xor ebx, ebx
    xor ecx, ecx
    movzx edx, byte [xhci_slot_id]
    shl edx, 24
    or edx, (11 << 10)
    call xhci_ring_cmd
    jc .fail
    mov ebx, 15
    call usb_delay

    ; 3) GET_DESCRIPTOR(device, 18)
    mov byte [usb_req_type], 0x80
    mov byte [usb_req], 6
    mov word [usb_req_val], 0x0100
    mov word [usb_req_idx], 0
    mov word [usb_req_len], 18
    mov dword [usb_req_data], USB_DESC
    call xhci_control
    jc .fail
    cmp byte [USB_DESC], 18
    jb .fail
    cmp byte [USB_DESC+1], 1
    jne .fail

    ; 4) GET_DESCRIPTOR(config, 9)
    mov byte [usb_req_type], 0x80
    mov byte [usb_req], 6
    mov word [usb_req_val], 0x0200
    mov word [usb_req_idx], 0
    mov word [usb_req_len], 9
    mov dword [usb_req_data], USB_DESC
    call xhci_control
    jc .fail
    movzx eax, word [USB_DESC+2]
    test eax, eax
    jz .fail
    cmp eax, 512
    jbe .cfg_len_ok
    mov eax, 512
.cfg_len_ok:
    mov [usb_config_len], eax

    ; 5) GET_DESCRIPTOR(config, total)
    mov word [usb_req_len], ax
    mov dword [usb_req_data], USB_CONFIG
    call xhci_control
    jc .fail

    call usb_parse_boot_mouse
    jc .fail

    ; 6) Configure Interrupt IN endpoint in xHCI
    movzx eax, byte [usb_ep]
    shl eax, 1
    inc eax                         ; DCI = ep*2 + 1 (IN)
    mov [xhci_int_dci], al

    mov edi, XHCI_INT_RING
    xor eax, eax
    mov ecx, 256
    rep stosb
    mov dword [xhci_int_idx], 0
    mov dword [xhci_int_pcs], 1

    mov edi, XHCI_IN_CTX
    xor eax, eax
    mov ecx, 2112
    rep stosb

    ; AddFlags = bit 0 (Slot) | bit DCI
    movzx ecx, byte [xhci_int_dci]
    mov eax, 1
    shl eax, cl
    or eax, 1
    mov [XHCI_IN_CTX + 4], eax

    ; Copy Slot Context from XHCI_DEV_CTX and update ContextEntries = DCI
    mov esi, XHCI_DEV_CTX
    mov edi, XHCI_IN_CTX
    add edi, [xhci_ctx_size]
    push ecx
    mov ecx, [xhci_ctx_size]
    rep movsb
    pop ecx

    mov esi, XHCI_IN_CTX
    add esi, [xhci_ctx_size]
    mov eax, [esi + 0]
    and eax, 0x07FFFFFF
    movzx edx, byte [xhci_int_dci]
    shl edx, 27
    or eax, edx
    mov [esi + 0], eax

    ; Populate Interrupt IN Endpoint Context at index (1 + DCI)
    movzx eax, byte [xhci_int_dci]
    inc eax
    imul eax, [xhci_ctx_size]
    add eax, XHCI_IN_CTX
    mov esi, eax

    ; Interval = 6 (2^6 * 125us = 8ms) for LS/FS, or 4 for HS/SS
    mov dword [esi + 0], (6 << 16)
    movzx eax, word [usb_ep_maxpkt]
    test eax, eax
    jnz .mps_int_ok
    mov eax, 8
.mps_int_ok:
    mov ebx, eax
    shl eax, 16
    or eax, (7 << 3) | (3 << 1)     ; EPType=7 (Interrupt IN), CErr=3
    mov [esi + 4], eax
    mov dword [esi + 8], XHCI_INT_RING | 1
    mov dword [esi + 12], 0
    mov eax, ebx
    shl eax, 16
    or eax, ebx                     ; MaxESITPayload | AverageTRBLength
    mov [esi + 16], eax

    ; Configure Endpoint Command (TRB Type 12)
    mov eax, XHCI_IN_CTX
    xor ebx, ebx
    xor ecx, ecx
    movzx edx, byte [xhci_slot_id]
    shl edx, 24
    or edx, (12 << 10)
    call xhci_ring_cmd
    jc .fail

    ; 7) SET_CONFIGURATION(1)
    mov byte [usb_req_type], 0x00
    mov byte [usb_req], 9
    mov word [usb_req_val], 1
    mov word [usb_req_idx], 0
    mov word [usb_req_len], 0
    mov dword [usb_req_data], 0
    call xhci_control
    jc .fail

    ; 8) HID SET_PROTOCOL(boot, iface)
    mov byte [usb_req_type], 0x21
    mov byte [usb_req], 0x0B
    mov word [usb_req_val], 0
    movzx eax, byte [usb_iface]
    mov [usb_req_idx], ax
    mov word [usb_req_len], 0
    mov dword [usb_req_data], 0
    call xhci_control
    jc .fail

    ; 9) HID SET_IDLE(0, iface) - ignore STALL
    mov byte [usb_req_type], 0x21
    mov byte [usb_req], 0x0A
    mov word [usb_req_val], 0
    movzx eax, byte [usb_iface]
    mov [usb_req_idx], ax
    mov word [usb_req_len], 0
    mov dword [usb_req_data], 0
    call xhci_control

    call xhci_arm_interrupt
    mov byte [usb_mouse_ready], 1
    mov byte [usb_hc_type], 3
    popad
    clc
    ret
.fail:
    mov byte [usb_mouse_ready], 0
    popad
    stc
    ret

xhci_try_controller:
    pushad
    mov esi, [usb_hc_base]          ; cap base

    movzx eax, byte [esi + 0]       ; CAPLENGTH
    add eax, esi
    mov [xhci_op_base], eax

    mov eax, [esi + 0x14]           ; DBOFF
    and eax, ~0x3
    add eax, esi
    mov [xhci_db_base], eax

    mov eax, [esi + 0x18]           ; RTSOFF
    and eax, ~0x1F
    add eax, esi
    mov [xhci_rt_base], eax

    mov eax, [esi + 0x04]           ; HCSPARAMS1
    mov edx, eax
    and edx, 0xFF
    mov [xhci_max_slots], dl
    shr eax, 24
    and eax, 0xFF
    mov [usb_max_ports], al

    ; Context size (HCCPARAMS1 bit 2: 0=32B, 1=64B)
    mov eax, [esi + 0x10]
    mov dword [xhci_ctx_size], 32
    test eax, 4
    jz .ctx_ok
    mov dword [xhci_ctx_size], 64
.ctx_ok:

    ; BIOS-to-OS Handoff via Extended Capabilities (HCCPARAMS1 bits 31:16)
    shr eax, 16
    and eax, 0xFFFF
    test eax, eax
    jz .no_leg
    shl eax, 2
    add eax, esi
.ext_loop:
    mov edx, [eax]
    cmp dl, 1                       ; USB Legacy Support
    je .found_leg
    shr edx, 8
    and edx, 0xFF
    test edx, edx
    jz .no_leg
    shl edx, 2
    add eax, edx
    jmp .ext_loop
.found_leg:
    test dword [eax], (1 << 16)
    jz .clear_smi
    or dword [eax], (1 << 24)       ; OS Owned
    mov ecx, 50
.wait_leg:
    test dword [eax], (1 << 16)
    jz .clear_smi
    mov ebx, 10
    call usb_delay
    dec ecx
    jnz .wait_leg
.clear_smi:
    mov dword [eax + 4], 0
.no_leg:

    ; Stop & Reset xHCI
    mov edi, [xhci_op_base]
    and dword [edi + 0x00], ~1
    mov ecx, 50
.wait_halt:
    test dword [edi + 0x04], 1
    jnz .halted
    mov ebx, 5
    call usb_delay
    dec ecx
    jnz .wait_halt
.halted:
    or dword [edi + 0x00], 2        ; HCRST
    mov ecx, 100
.wait_rst:
    test dword [edi + 0x00], 2
    jnz .rst_wait
    test dword [edi + 0x04], (1 << 11) ; CNR
    jz .rst_done
.rst_wait:
    mov ebx, 5
    call usb_delay
    dec ecx
    jnz .wait_rst
    jmp .fail
.rst_done:

    ; Zero DCBAA, Command Ring, Event Ring, ERST
    push edi
    mov edi, XHCI_DCBAA
    xor eax, eax
    mov ecx, 2048
    rep stosb
    mov edi, XHCI_CMD_RING
    mov ecx, 1024
    rep stosb
    mov edi, XHCI_EVT_RING
    mov ecx, 1024
    rep stosb
    mov edi, XHCI_ERST
    mov ecx, 16
    rep stosb
    pop edi

    ; Setup Scratchpad Buffers if HCSPARAMS2 requests any (cap to 8 pages)
    mov eax, [esi + 0x08]           ; HCSPARAMS2
    mov edx, eax
    shr edx, 27
    and edx, 0x1F                   ; low 5 bits
    shr eax, 21
    and eax, 0x1F
    shl eax, 5
    or eax, edx
    test eax, eax
    jz .no_scratch
    cmp eax, 8
    jbe .sc_cnt_ok
    mov eax, 8
.sc_cnt_ok:
    mov ecx, eax
    xor ebx, ebx
.sc_fill:
    mov eax, ebx
    shl eax, 12
    add eax, XHCI_SCRATCH_PG
    mov [XHCI_SCRATCH_AR + ebx*8], eax
    mov dword [XHCI_SCRATCH_AR + ebx*8 + 4], 0
    inc ebx
    loop .sc_fill
    mov dword [XHCI_DCBAA + 0], XHCI_SCRATCH_AR
    mov dword [XHCI_DCBAA + 4], 0
.no_scratch:

    ; MaxSlotsEn
    movzx eax, byte [xhci_max_slots]
    cmp eax, 16
    jbe .slots_ok
    mov eax, 16
.slots_ok:
    mov [edi + 0x38], eax           ; CONFIG

    ; DCBAAP
    mov dword [edi + 0x30], XHCI_DCBAA
    mov dword [edi + 0x34], 0

    ; Command Ring CRCR (RCS=1)
    mov dword [xhci_cmd_idx], 0
    mov dword [xhci_cmd_pcs], 1
    mov dword [edi + 0x18], XHCI_CMD_RING | 1
    mov dword [edi + 0x1C], 0

    ; Event Ring + ERST
    mov dword [xhci_evt_idx], 0
    mov dword [xhci_evt_ccs], 1
    mov dword [XHCI_ERST + 0], XHCI_EVT_RING
    mov dword [XHCI_ERST + 4], 0
    mov dword [XHCI_ERST + 8], 64
    mov dword [XHCI_ERST + 12], 0

    mov ebx, [xhci_rt_base]
    mov dword [ebx + 0x20 + 0x00], 0 ; IMAN (polling)
    mov dword [ebx + 0x20 + 0x08], 1 ; ERSTSZ = 1
    mov dword [ebx + 0x20 + 0x18], XHCI_EVT_RING
    mov dword [ebx + 0x20 + 0x1C], 0
    mov dword [ebx + 0x20 + 0x10], XHCI_ERST
    mov dword [ebx + 0x20 + 0x14], 0

    ; Run xHCI
    mov dword [edi + 0x00], 1
    mov ecx, 50
.wait_run:
    test dword [edi + 0x04], 1
    jz .running
    mov ebx, 5
    call usb_delay
    dec ecx
    jnz .wait_run
    jmp .fail
.running:

    ; Probe all root ports
    mov byte [usb_port], 0
.port:
    movzx eax, byte [usb_port]
    cmp al, [usb_max_ports]
    jae .fail
    shl eax, 4
    lea edx, [edi + 0x400 + eax]    ; PORTSC
    mov eax, [edx]
    test eax, 1                     ; CCS
    jz .next_port

    ; If USB2 (PED=0), issue Port Reset
    test eax, 2                     ; PED
    jnz .port_enabled
    and eax, 0x00000200             ; preserve PP
    or eax, 0x00000010              ; PR
    mov [edx], eax
    mov ecx, 40
.wait_pr:
    mov eax, [edx]
    test eax, 0x10
    jz .pr_done
    mov ebx, 5
    call usb_delay
    dec ecx
    jnz .wait_pr
.pr_done:
    mov eax, [edx]
    test eax, 2
    jz .next_port
.port_enabled:
    shr eax, 10
    and eax, 0xF
    mov [xhci_port_spd], al
    mov word [xhci_ep0_mps], 8
    cmp al, 1                       ; Full Speed
    je .mps_8
    cmp al, 2                       ; Low Speed
    je .mps_8
    cmp al, 3                       ; High Speed
    je .mps_64
    mov word [xhci_ep0_mps], 512    ; SuperSpeed
    jmp .do_enum
.mps_64:
    mov word [xhci_ep0_mps], 64
.mps_8:
.do_enum:
    call xhci_enumerate
    jnc .found
.next_port:
    inc byte [usb_port]
    jmp .port
.fail:
    popad
    stc
    ret
.found:
    popad
    clc
    ret

xhci_scan_all:
    pushad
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
    mov [usb_pci_addr], eax
    call pci_read32
    cmp eax, 0xFFFFFFFF
    je .next
    mov eax, [usb_pci_addr]
    or eax, 0x80000008
    call pci_read32
    shr eax, 8
    and eax, 0x00FFFFFF
    cmp eax, 0x000C0330             ; USB / xHCI
    jne .next

    mov eax, [usb_pci_addr]
    or eax, 0x80000010
    call pci_read32
    test al, 1
    jnz .next
    test al, 4                      ; 64-bit BAR?
    jz .bar32
    push eax
    mov eax, [usb_pci_addr]
    or eax, 0x80000014
    call pci_read32
    test eax, eax
    pop eax
    jnz .next                       ; >4 GiB MMIO unreachable in 32-bit flat mode
.bar32:
    and eax, 0xFFFFFFF0
    test eax, eax
    jz .next
    mov [usb_hc_base], eax

    mov eax, [usb_pci_addr]
    or eax, 0x80000004
    call pci_read32
    or ax, 0x0006
    push ebx
    mov ebx, eax
    mov eax, [usb_pci_addr]
    or eax, 0x80000004
    call pci_write32
    pop ebx

    call xhci_try_controller
    jnc .found
.next:
    inc edi
    cmp edi, 8
    jb .func
    inc ebx
    cmp ebx, 32
    jb .dev
    inc ebp
    cmp ebp, 256
    jb .bus
    popad
    stc
    ret
.found:
    popad
    clc
    ret

xhci_mouse_poll:
    pushad
    mov esi, [xhci_evt_idx]
    shl esi, 4
    add esi, XHCI_EVT_RING
    mov eax, [esi+12]
    and eax, 1
    cmp eax, [xhci_evt_ccs]
    jne .done

    mov eax, [esi+8]
    mov edx, [esi+12]
    inc dword [xhci_evt_idx]
    cmp dword [xhci_evt_idx], 64
    jb .no_wrap
    mov dword [xhci_evt_idx], 0
    xor dword [xhci_evt_ccs], 1
.no_wrap:
    mov edi, [xhci_evt_idx]
    shl edi, 4
    add edi, XHCI_EVT_RING
    or edi, 8
    mov ebx, [xhci_rt_base]
    mov [ebx + 0x20 + 0x18], edi
    mov dword [ebx + 0x20 + 0x1C], 0

    mov ecx, edx
    shr ecx, 10
    and ecx, 0x3F
    cmp ecx, 32                     ; Transfer Event?
    jne .done

    mov ecx, eax
    shr ecx, 24
    cmp cl, 1                       ; Success
    je .xfer_ok
    cmp cl, 13                      ; Short Packet
    jne .rearm
.xfer_ok:
    movzx ecx, word [usb_ep_maxpkt]
    and eax, 0xFFFFFF               ; residual length
    sub ecx, eax
    call usb_consume_report
.rearm:
    call xhci_arm_interrupt
.done:
    popad
    ret

; =============================================================================
; Unified public entry points: usb_mouse_init / usb_mouse_poll
; =============================================================================
usb_mouse_init:
    pushad
    mov byte [usb_mouse_ready], 0
    mov byte [usb_hc_type], 0

    ; 1) Try xHCI first (modern PCs)
    call xhci_scan_all
    jnc .found

    ; 2) Release EHCI ports to companion UHCI/OHCI controllers
    call ehci_release_all

    ; 3) Try all UHCI controllers
    call uhci_scan_all
    jnc .found

    ; 4) Try all OHCI controllers
    call ohci_scan_all
    jnc .found

    popad
    stc
    ret
.found:
    popad
    clc
    ret

usb_mouse_poll:
    cmp byte [usb_mouse_ready], 0
    je .ret
    cmp byte [usb_hc_type], 1
    je uhci_mouse_poll
    cmp byte [usb_hc_type], 2
    je ohci_mouse_poll
    cmp byte [usb_hc_type], 3
    je xhci_mouse_poll
.ret:
    ret

; -----------------------------------------------------------------------------
; USB driver state
; -----------------------------------------------------------------------------
usb_hc_base         dd 0
usb_pci_addr        dd 0
usb_hc_type         db 0            ; 1=UHCI, 2=OHCI, 3=xHCI
usb_low_speed       db 0
usb_mouse_ready     db 0
mouse_buttons       dd 0
mouse_wheel         dd 0
mouse_pkt_count     dd 0
usb_addr            db 0
usb_ep_max          db 8
usb_ep              db 0
usb_ep_maxpkt       dw 8
usb_interval        db 0
usb_iface           db 0
usb_iface_found     db 0
usb_endpoint_found  db 0
usb_port            db 0
usb_max_ports       db 2
usb_config_len      dd 0
usb_int_toggle      dd 0
usb_req_type        db 0
usb_req             db 0
usb_req_val         dw 0
usb_req_idx         dw 0
usb_req_len         dw 0
usb_req_data        dd 0
usb_td_chunk        dw 0

; xHCI state
xhci_op_base        dd 0
xhci_db_base        dd 0
xhci_rt_base        dd 0
xhci_ctx_size       dd 32
xhci_cmd_idx        dd 0
xhci_cmd_pcs        dd 1
xhci_evt_idx        dd 0
xhci_evt_ccs        dd 1
xhci_ep0_idx        dd 0
xhci_ep0_pcs        dd 1
xhci_int_idx        dd 0
xhci_int_pcs        dd 1
xhci_max_slots      db 0
xhci_slot_id        db 0
xhci_port_spd       db 0
xhci_int_dci        db 0
xhci_ep0_mps        dw 8

sph_end:
sph_mem_end:
