; SPDX-License-Identifier: Proprietary
; drivers/usb/uhci_msd.inc - USB 1.1 UHCI + Bulk-Only Mass Storage

; =============================================================================
;  USB UHCI + Bulk-Only Mass Storage Driver
; =============================================================================

usb_storage_init:
    pushad
    cmp dword [drv_reg_count], DRIVE_COUNT
    jae .done

    xor ebx, ebx
.bus_loop:
    xor bl, bl
.slot_loop:
    xor ecx, ecx
.func_loop:
    mov cl, 0x00
    call storage_pci_make_addr
    call storage_pci_read32
    cmp eax, 0xFFFFFFFF
    je .next_func

    mov cl, 0x08
    call storage_pci_make_addr
    call storage_pci_read32
    shr eax, 8
    and eax, 0x00FFFFFF
    cmp eax, 0x0C0300               ; USB UHCI
    jne .check_mf

    call uhci_try_init_msd
    jc .ok_found

.check_mf:
    test ch, ch
    jnz .next_func
    mov cl, 0x0C
    call storage_pci_make_addr
    call storage_pci_read32
    test eax, 0x00800000
    jz .next_slot
.next_func:
    inc ch
    cmp ch, 8
    jb .func_loop
.next_slot:
    inc bl
    cmp bl, 32
    jb .slot_loop
    inc bh
    jnz .bus_loop
    jmp .done

.ok_found:
    mov ecx, [drv_reg_count]
    mov byte [drv_type + ecx], DRV_TYPE_USB
    mov eax, [usb_msd_sectors]
    mov [drv_sectors + ecx*4], eax
    mov dword [drv_part_lba + ecx*4], 0
    mov dword [usb_msd_present], 1
    inc dword [drv_reg_count]

.done:
    popad
    ret

uhci_try_init_msd:
    push ebx
    push ecx
    push edx
    push esi
    push edi

    push ebx
    mov cl, 0x04
    call storage_pci_make_addr
    push eax
    call storage_pci_read32
    or eax, 0x00000005
    mov ebx, eax
    pop eax
    call storage_pci_write32
    pop ebx

    push ebx
    mov cl, 0xC0
    call storage_pci_make_addr
    push eax
    call storage_pci_read32
    and eax, ~0x8F00
    mov ebx, eax
    pop eax
    call storage_pci_write32
    pop ebx

    mov cl, 0x20
    call storage_pci_make_addr
    call storage_pci_read32
    and eax, 0xFFFFFFE0
    test eax, eax
    jz .fail
    mov [uhci_io], ax

    mov dx, [uhci_io]
    mov ax, 0x0002
    out dx, ax
    mov ecx, 200000
.wait_reset:
    in ax, dx
    test ax, 0x0002
    jz .reset_done
    pause
    loop .wait_reset
.reset_done:
    mov ax, 0x0004
    out dx, ax
    mov ebx, 20
    call pit_sleep_ms
    xor ax, ax
    out dx, ax

    mov edi, UHCI_FL_BASE
    mov ecx, 1024
    xor eax, eax
    rep stosd

    mov edi, UHCI_QH_DUMMY
    mov ecx, 512
    xor eax, eax
    rep stosd

    mov dword [UHCI_QH_DUMMY + 0], 1
    mov dword [UHCI_QH_DUMMY + 4], 1

    mov edi, UHCI_FL_BASE
    mov ecx, 1024
    mov eax, UHCI_QH_DUMMY | 2
.fill_fl:
    stosd
    loop .fill_fl

    mov dx, [uhci_io]
    add dx, 0x08
    mov eax, UHCI_FL_BASE
    out dx, eax

    mov dx, [uhci_io]
    add dx, 0x06
    xor ax, ax
    out dx, ax

    mov dx, [uhci_io]
    add dx, 0x0C
    mov ax, 0x0040                 ; SOFMOD: 64-byte SOF packets
    out dx, ax

    mov dx, [uhci_io]
    add dx, 0x02
    mov ax, 0x003F
    out dx, ax

    mov dx, [uhci_io]
    mov ax, 0x00C1                 ; Run + Configure Flag + 64-byte max packet
    out dx, ax

    mov byte [usb_dev_addr], 0
    mov byte [usb_ep_in], 0
    mov byte [usb_ep_out], 0
    mov word [usb_ep_mps], 64
    mov byte [usb_ep_in_tog], 0
    mov byte [usb_ep_out_tog], 0

    xor esi, esi
.port_loop:
    cmp esi, 2
    jae .fail

    mov dx, [uhci_io]
    add dx, 0x10
    cmp esi, 0
    je .p0
    add dx, 2
.p0:
    mov [uhci_port_reg], dx
    in ax, dx
    test ax, 0x0001
    jz .next_port

    mov dx, [uhci_port_reg]
    mov ax, 0x0200
    out dx, ax
    mov ebx, 50
    call pit_sleep_ms

    mov dx, [uhci_port_reg]
    in ax, dx
    and ax, ~0x0200
    or ax, 0x000A
    out dx, ax
    mov ebx, 15
    call pit_sleep_ms

    mov dx, [uhci_port_reg]
    in ax, dx
    test ax, 0x0001
    jz .next_port
    test ax, 0x0100
    jnz .next_port
    test ax, 0x0004
    jnz .port_ready
    or ax, 0x0004
    out dx, ax
    mov ebx, 10
    call pit_sleep_ms

.port_ready:
    call usb_msd_enumerate
    jc .found_msd

.next_port:
    inc esi
    jmp .port_loop

.found_msd:
    pop edi
    pop esi
    pop edx
    pop ecx
    pop ebx
    stc
    ret

.fail:
    pop edi
    pop esi
    pop edx
    pop ecx
    pop ebx
    clc
    ret

usb_msd_enumerate:
    pushad

    ; Probe: GET_DESCRIPTOR(Device, 8 bytes) at address 0.
    mov byte [usb_dev_addr], 0
    mov dword [USB_SCRATCH + 0], 0x01000680
    mov dword [USB_SCRATCH + 4], 0x00080000
    mov eax, USB_SCRATCH + 64
    mov ebx, 8
    mov ecx, USB_PID_IN
    call usb_ctrl_xfer
    jc .fail

    mov byte [usb_dev_addr], 0
    mov dword [USB_SCRATCH + 0], 0x00010500
    mov dword [USB_SCRATCH + 4], 0x00000000
    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
    call usb_ctrl_xfer
    jc .fail

    mov ebx, 5
    call pit_sleep_ms
    mov byte [usb_dev_addr], 1

    mov dword [USB_SCRATCH + 0], 0x02000680
    mov dword [USB_SCRATCH + 4], 0x00400000
    mov eax, USB_SCRATCH + 64
    mov ebx, 64
    mov ecx, USB_PID_IN
    call usb_ctrl_xfer
    jc .fail

    mov esi, USB_SCRATCH + 64
    movzx edx, word [esi + 2]
    cmp edx, 64
    jbe .len_ok
    mov edx, 64
.len_ok:
    mov byte [usb_cfg_val], 1
    mov al, [esi + 5]
    test al, al
    jz .cfg_v_ok
    mov [usb_cfg_val], al
.cfg_v_ok:
    mov byte [usb_found_msd], 0
    mov byte [usb_ep_in], 0
    mov byte [usb_ep_out], 0

    xor ecx, ecx
.desc_loop:
    cmp ecx, edx
    jae .check_parsed
    movzx eax, byte [esi + ecx + 0]
    test eax, eax
    jz .check_parsed
    mov bl, [esi + ecx + 1]
    cmp bl, 4
    jne .chk_ep
    mov al, [esi + ecx + 5]
    cmp al, 0x08
    jne .not_msd
    mov al, [esi + ecx + 6]
    cmp al, 0x06
    jne .not_msd
    mov al, [esi + ecx + 7]
    cmp al, 0x50
    jne .not_msd
    mov byte [usb_found_msd], 1
    jmp .next_desc
.not_msd:
    mov byte [usb_found_msd], 0
    jmp .next_desc

.chk_ep:
    cmp bl, 5
    jne .next_desc
    cmp byte [usb_found_msd], 1
    jne .next_desc
    mov al, [esi + ecx + 3]
    and al, 0x03
    cmp al, 0x02
    jne .next_desc
    mov al, [esi + ecx + 2]
    movzx ebx, word [esi + ecx + 4]
    and ebx, 0x7FF
    test ebx, ebx
    jz .ep_mps_ok
    mov [usb_ep_mps], bx
.ep_mps_ok:
    test al, 0x80
    jnz .ep_is_in
    and al, 0x0F
    mov [usb_ep_out], al
    jmp .next_desc
.ep_is_in:
    and al, 0x0F
    mov [usb_ep_in], al

.next_desc:
    movzx eax, byte [esi + ecx + 0]
    test eax, eax
    jz .check_parsed
    add ecx, eax
    jmp .desc_loop

.check_parsed:
    cmp byte [usb_found_msd], 1
    jne .fail
    cmp byte [usb_ep_in], 0
    je .fail
    cmp byte [usb_ep_out], 0
    je .fail

    movzx eax, byte [usb_cfg_val]
    shl eax, 16
    or eax, 0x00000900
    mov [USB_SCRATCH + 0], eax
    mov dword [USB_SCRATCH + 4], 0x00000000
    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
    call usb_ctrl_xfer
    jc .fail

    call scsi_read_capacity10
    jc .fail

    popad
    stc
    ret
.fail:
    popad
    clc
    ret

uhci_make_td:
    mov [edi + 0], eax
    mov [edi + 4], ebx
    mov [edi + 8], ecx
    mov [edi + 12], edx
    mov dword [edi + 16], 0
    mov dword [edi + 20], 0
    mov dword [edi + 24], 0
    mov dword [edi + 28], 0
    ret

uhci_run_chain:
    pushad
    mov dword [UHCI_QH_MAIN + 0], 1
    mov dword [UHCI_QH_MAIN + 4], UHCI_TD_POOL

    ; Point every frame at the transfer QH so it is serviced every frame,
    ; not just when the frame counter happens to select entry 0.
    mov edi, UHCI_FL_BASE
    mov ecx, 1024
    mov eax, UHCI_QH_MAIN | 2
    rep stosd

    mov ecx, 2500000
.poll:
    mov esi, UHCI_TD_POOL
    xor ebp, ebp
.check_td:
    mov eax, [esi + 4]
    test eax, TD_CTRL_ACTIVE
    jz .not_active
    mov ebp, 1
.not_active:
    test eax, TD_CTRL_ERR_ANY
    jnz .err
    mov eax, [esi + 0]
    test eax, 1
    jnz .chain_end
    and eax, ~0x0F
    mov esi, eax
    jmp .check_td

.chain_end:
    test ebp, ebp
    jz .ok
    pause
    loop .poll
    jmp .err

.ok:
    mov edi, UHCI_FL_BASE
    mov ecx, 1024
    mov eax, UHCI_QH_DUMMY | 2
    rep stosd
    popad
    clc
    ret
.err:
    mov edi, UHCI_FL_BASE
    mov ecx, 1024
    mov eax, UHCI_QH_DUMMY | 2
    rep stosd
    popad
    stc
    ret

usb_ctrl_xfer:
    pushad
    mov [uctrl_buf], eax
    mov [uctrl_len], ebx
    mov [uctrl_pid], ecx

    ; Clamp the data stage to one 64-byte packet.
    mov eax, ebx
    cmp eax, 64
    jbe .len_ok
    mov eax, 64
.len_ok:
    mov [uctrl_dlen], eax

    ; --- SETUP TD (8 bytes, DATA0) ---
    ; Chain: setup -> data (if any) -> status.
    cmp dword [uctrl_dlen], 0
    je .setup_to_status
    mov eax, UHCI_TD_POOL + 32
    jmp .setup_next
.setup_to_status:
    mov eax, UHCI_TD_POOL + 64
.setup_next:
    movzx ecx, byte [usb_dev_addr]
    shl ecx, 8
    or ecx, USB_PID_SETUP
    or ecx, (7 << 21)
    mov ebx, TD_CTRL_ACTIVE | TD_CTRL_ERR3
    mov edx, USB_SCRATCH
    mov edi, UHCI_TD_POOL
    call uhci_make_td

    ; --- DATA TD (optional, DATA1) ---
    cmp dword [uctrl_dlen], 0
    je .status_stage

    mov ecx, [uctrl_dlen]
    dec ecx
    and ecx, 0x7FF
    shl ecx, 21
    movzx eax, byte [usb_dev_addr]
    shl eax, 8
    or ecx, eax
    movzx eax, byte [uctrl_pid]
    or ecx, eax
    or ecx, (1 << 19)

    mov eax, UHCI_TD_POOL + 64
    mov ebx, TD_CTRL_ACTIVE | TD_CTRL_ERR3
    mov edx, [uctrl_buf]
    mov edi, UHCI_TD_POOL + 32
    call uhci_make_td

.status_stage:
    ; --- STATUS TD (zero length, DATA1) ---
    mov al, USB_PID_IN
    cmp dword [uctrl_len], 0
    je .st_pid_ok
    cmp byte [uctrl_pid], USB_PID_IN
    jne .st_pid_ok
    mov al, USB_PID_OUT
.st_pid_ok:
    movzx ecx, byte [usb_dev_addr]
    shl ecx, 8
    movzx eax, al
    or ecx, eax
    or ecx, (1 << 19)
    or ecx, (0x7FF << 21)

    mov eax, 1
    mov ebx, TD_CTRL_ACTIVE | TD_CTRL_ERR3 | 0x7FF
    xor edx, edx
    mov edi, UHCI_TD_POOL + 64
    call uhci_make_td

    call uhci_run_chain
    jc .fail
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

usb_bulk_xfer:
    pushad
    mov [ublk_buf], eax
    mov [ublk_rem], ebx
    mov [ublk_pid], ecx

    test ebx, ebx
    jz .ok

    movzx ebp, word [usb_ep_mps]
    test ebp, ebp
    jnz .mps_ok
    mov ebp, 64
.mps_ok:
    mov [ublk_mps], ebp

    xor eax, eax
    mov [ublk_off], eax
    mov edi, UHCI_TD_POOL

.pkt_loop:
    mov eax, [ublk_rem]
    test eax, eax
    jz .submit

    cmp edi, USB_SCRATCH - 32
    jae .fail

    cmp eax, [ublk_mps]
    jbe .p_len_ok
    mov eax, [ublk_mps]
.p_len_ok:
    mov [ublk_plen], eax

    movzx ecx, byte [usb_dev_addr]
    shl ecx, 8
    movzx edx, byte [ublk_pid]
    or ecx, edx

    movzx edx, byte [usb_ep_out]
    cmp byte [ublk_pid], USB_PID_OUT
    je .ep_ok
    movzx edx, byte [usb_ep_in]
.ep_ok:
    shl edx, 15
    or ecx, edx

    cmp byte [ublk_pid], USB_PID_OUT
    je .tog_out
    mov dl, [usb_ep_in_tog]
    xor byte [usb_ep_in_tog], 1
    jmp .tog_set
.tog_out:
    mov dl, [usb_ep_out_tog]
    xor byte [usb_ep_out_tog], 1
.tog_set:
    test dl, 1
    jz .tog_0
    or ecx, (1 << 19)
.tog_0:
    mov eax, [ublk_plen]
    dec eax
    and eax, 0x7FF
    shl eax, 21
    or ecx, eax

    mov eax, edi
    add eax, 32
    mov edx, [ublk_rem]
    sub edx, [ublk_plen]
    jnz .not_last
    mov eax, 1
.not_last:
    mov ebx, TD_CTRL_ACTIVE | TD_CTRL_ERR3
    mov edx, [ublk_plen]
    dec edx
    or ebx, edx

    mov edx, [ublk_buf]
    add edx, [ublk_off]
    call uhci_make_td

    mov eax, [ublk_plen]
    add [ublk_off], eax
    sub [ublk_rem], eax
    add edi, 32
    jmp .pkt_loop

.submit:
    call uhci_run_chain
    jc .fail

.ok:
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

usb_bot_cmd:
    pushad
    mov [bot_cdb], esi
    mov [bot_buf], eax
    mov [bot_len], ebx
    mov [bot_flags], ecx

    mov edi, USB_SCRATCH
    mov ecx, 31
    xor al, al
    rep stosb

    mov dword [USB_SCRATCH + 0], 0x43425355
    inc dword [usb_cbw_tag]
    mov eax, [usb_cbw_tag]
    mov [USB_SCRATCH + 4], eax
    mov eax, [bot_len]
    mov [USB_SCRATCH + 8], eax
    mov al, byte [bot_flags]
    mov [USB_SCRATCH + 12], al
    mov byte [USB_SCRATCH + 13], 0
    mov byte [USB_SCRATCH + 14], 10

    mov esi, [bot_cdb]
    mov edi, USB_SCRATCH + 15
    mov ecx, 10
    rep movsb

    mov eax, USB_SCRATCH
    mov ebx, 31
    mov ecx, USB_PID_OUT
    call usb_bulk_xfer
    jc .fail

    cmp dword [bot_len], 0
    je .csw_stage

    mov ecx, USB_PID_OUT
    test byte [bot_flags], 0x80
    jz .d_dir_ok
    mov ecx, USB_PID_IN
.d_dir_ok:
    mov eax, [bot_buf]
    mov ebx, [bot_len]
    call usb_bulk_xfer
    jc .fail

.csw_stage:
    mov dword [USB_SCRATCH + 64], 0
    mov eax, USB_SCRATCH + 64
    mov ebx, 13
    mov ecx, USB_PID_IN
    call usb_bulk_xfer
    jc .fail

    cmp dword [USB_SCRATCH + 64], 0x53425355
    jne .fail
    cmp byte [USB_SCRATCH + 64 + 12], 0
    jne .fail

    popad
    clc
    ret
.fail:
    popad
    stc
    ret

scsi_clear_cdb:
    push eax
    push ecx
    push edi
    mov edi, scsi_cdb_buf
    mov ecx, 12
    xor al, al
    rep stosb
    pop edi
    pop ecx
    pop eax
    ret

scsi_read_capacity10:
    pushad
    call scsi_clear_cdb
    mov byte [scsi_cdb_buf + 0], 0x25

    mov esi, scsi_cdb_buf
    mov eax, USB_SCRATCH + 128
    mov ebx, 8
    mov ecx, 0x80
    call usb_bot_cmd
    jc .fail

    mov eax, [USB_SCRATCH + 128]
    bswap eax
    inc eax
    test eax, eax
    jnz .sec_ok
    mov eax, 1
.sec_ok:
    mov [usb_msd_sectors], eax
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

usb_msd_read_sector:
    pushad
    mov [usb_io_lba], eax
    mov [usb_io_buf], edi

    call scsi_clear_cdb
    mov byte [scsi_cdb_buf + 0], 0x28
    mov eax, [usb_io_lba]
    bswap eax
    mov [scsi_cdb_buf + 2], eax
    mov byte [scsi_cdb_buf + 8], 1

    mov esi, scsi_cdb_buf
    mov eax, USB_SCRATCH + 256
    mov ebx, 512
    mov ecx, 0x80
    call usb_bot_cmd
    jc .fail

    mov esi, USB_SCRATCH + 256
    mov edi, [usb_io_buf]
    mov ecx, 512
    call memcpy
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

usb_msd_write_sector:
    pushad
    mov [usb_io_lba], eax

    mov esi, edi
    mov edi, USB_SCRATCH + 256
    mov ecx, 512
    call memcpy

    call scsi_clear_cdb
    mov byte [scsi_cdb_buf + 0], 0x2A
    mov eax, [usb_io_lba]
    bswap eax
    mov [scsi_cdb_buf + 2], eax
    mov byte [scsi_cdb_buf + 8], 1

    mov esi, scsi_cdb_buf
    mov eax, USB_SCRATCH + 256
    mov ebx, 512
    mov ecx, 0x00
    call usb_bot_cmd
    jc .fail

    popad
    clc
    ret
.fail:
    popad
    stc
    ret

