; SPDX-License-Identifier: Proprietary
; drivers/usb/ehci_msd.inc - USB 2.0 EHCI + Bulk-Only Mass Storage

; =============================================================================
;  USB 2.0 EHCI + Bulk-Only Mass Storage Driver
; =============================================================================
EHCI_CMD_RUN        equ (1 << 0)
EHCI_CMD_HCRESET    equ (1 << 1)
EHCI_CMD_ASYNC_EN   equ (1 << 5)

EHCI_STS_HCHALTED   equ (1 << 12)
EHCI_STS_ASYNC_RUN  equ (1 << 15)

EHCI_PORT_CCS       equ (1 << 0)
EHCI_PORT_CSC       equ (1 << 1)
EHCI_PORT_PE        equ (1 << 2)
EHCI_PORT_PEC       equ (1 << 3)
EHCI_PORT_RESET     equ (1 << 8)
EHCI_PORT_OWNER     equ (1 << 13)

QTD_TOK_ACTIVE      equ (1 << 7)
QTD_TOK_HALTED      equ (1 << 6)
QTD_TOK_DBUFERR     equ (1 << 5)
QTD_TOK_BABBLE      equ (1 << 4)
QTD_TOK_XACTERR     equ (1 << 3)
QTD_TOK_ERR_ANY     equ (QTD_TOK_HALTED | QTD_TOK_DBUFERR | QTD_TOK_BABBLE | QTD_TOK_XACTERR)
QTD_TOK_PID_OUT     equ (0 << 8)
QTD_TOK_PID_IN      equ (1 << 8)
QTD_TOK_PID_SETUP   equ (2 << 8)
QTD_TOK_TOGGLE      equ (1 << 31)

ehci_storage_init:
    pushad
    xor ebx, ebx
.bus_loop:
    cmp dword [drv_reg_count], DRIVE_COUNT
    jae .done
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
    cmp eax, 0x0C0320               ; USB 2.0 EHCI
    jne .check_mf

    call ehci_try_init_msd
    jnc .next_func

    mov edx, [drv_reg_count]
    mov byte [drv_type + edx], DRV_TYPE_USB
    mov eax, [ehci_msd_sectors]
    mov [drv_sectors + edx*4], eax
    mov dword [drv_part_lba + edx*4], 0
    mov dword [usb_msd_present], 1
    mov dword [ehci_msd_present], 1
    inc dword [drv_reg_count]
    jmp .done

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
.done:
    popad
    ret

ehci_try_init_msd:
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
    or eax, 0x00000006
    mov ebx, eax
    pop eax
    call storage_pci_write32
    pop ebx

    mov cl, 0x10
    call storage_pci_make_addr
    call storage_pci_read32
    and eax, 0xFFFFFFF0
    test eax, eax
    jz .fail
    mov [ehci_base], eax

    movzx edx, byte [eax + 0x00]
    add eax, edx
    mov [ehci_op], eax

    ; Stop controller if running
    mov esi, [ehci_op]
    mov eax, [esi + 0x00]
    and eax, ~EHCI_CMD_RUN
    mov [esi + 0x00], eax

    mov ecx, 200000
.wait_halt:
    mov eax, [esi + 0x04]
    test eax, EHCI_STS_HCHALTED
    jnz .halted
    pause
    loop .wait_halt

.halted:
    ; Reset EHCI
    mov eax, [esi + 0x00]
    or eax, EHCI_CMD_HCRESET
    mov [esi + 0x00], eax
    mov ecx, 200000
.wait_reset:
    mov eax, [esi + 0x00]
    test eax, EHCI_CMD_HCRESET
    jz .reset_done
    pause
    loop .wait_reset
.reset_done:
    mov dword [esi + 0x08], 0        ; clear USBINTR
    mov dword [esi + 0x04], 0x3F     ; clear USBSTS

    ; Periodic frame list (terminate all entries)
    mov edi, EHCI_FL_BASE
    mov ecx, 1024
    mov eax, 1
    rep stosd

    ; Async Queue Head pointing to itself
    mov edi, EHCI_QH_ASYNC
    mov ecx, 16
    xor eax, eax
    rep stosd

    mov dword [EHCI_QH_ASYNC + 0], EHCI_QH_ASYNC | 2 ; horiz link -> self (type=QH)
    mov dword [EHCI_QH_ASYNC + 4], 0x0840E000        ; MPS=64, C=1, H=1, DTC=1, EPS=HighSpeed
    mov dword [EHCI_QH_ASYNC + 8], 0                 ; endpoint capabilities (not a hub)
    mov dword [EHCI_QH_ASYNC + 12], 0                ; current qTD (HC managed)
    mov dword [EHCI_QH_ASYNC + 16], 1                ; next qTD = invalid
    mov dword [EHCI_QH_ASYNC + 20], 1                ; alt next qTD = invalid
    mov dword [EHCI_QH_ASYNC + 24], QTD_TOK_HALTED   ; token halted until populated

    mov dword [esi + 0x14], EHCI_FL_BASE
    mov dword [esi + 0x18], EHCI_QH_ASYNC
    mov dword [esi + 0x40], 1                        ; CONFIGFLAG = 1 (route ports to EHCI)

    ; Start controller + enable async schedule
    mov dword [esi + 0x00], EHCI_CMD_RUN | EHCI_CMD_ASYNC_EN
    mov ebx, 20
    call pit_sleep_ms

    mov byte [ehci_dev_addr], 0
    mov byte [ehci_ep_in], 0
    mov byte [ehci_ep_out], 0
    mov word [ehci_ep_mps], 64
    mov byte [ehci_ep_in_tog], 0
    mov byte [ehci_ep_out_tog], 0

    mov eax, [ehci_base]
    mov eax, [eax + 0x04]
    and eax, 0x0F
    mov [ehci_n_ports], eax

    xor ebp, ebp
.port_loop:
    cmp ebp, [ehci_n_ports]
    jae .fail

    lea edx, [esi + 0x44 + ebp*4]
    mov [ehci_port_reg], edx
    mov eax, [edx]
    test eax, EHCI_PORT_CCS
    jz .next_port

    ; Clear status changes, assert port reset
    or eax, EHCI_PORT_CSC | EHCI_PORT_PEC | EHCI_PORT_RESET
    and eax, ~EHCI_PORT_PE
    mov [edx], eax
    mov ebx, 50
    call pit_sleep_ms

    ; Deassert port reset
    mov eax, [edx]
    and eax, ~EHCI_PORT_RESET
    mov [edx], eax
    mov ebx, 20
    call pit_sleep_ms

    mov eax, [edx]
    test eax, EHCI_PORT_PE
    jnz .port_ready

    ; If not high-speed enabled by EHCI, hand off to companion controller
    or eax, EHCI_PORT_OWNER
    mov [edx], eax
    jmp .next_port

.port_ready:
    call ehci_msd_enumerate
    jc .found_msd

.next_port:
    inc ebp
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

ehci_msd_enumerate:
    pushad

    ; SET_ADDRESS = 2
    mov byte [ehci_dev_addr], 0
    mov word [ehci_ep_mps], 64
    mov dword [EHCI_SCRATCH + 0], 0x00020500
    mov dword [EHCI_SCRATCH + 4], 0x00000000
    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
    call ehci_ctrl_xfer
    jc .fail

    mov ebx, 10
    call pit_sleep_ms
    mov byte [ehci_dev_addr], 2

    ; GET_DESCRIPTOR (Configuration, 64 bytes)
    mov dword [EHCI_SCRATCH + 0], 0x02000680
    mov dword [EHCI_SCRATCH + 4], 0x00400000
    mov eax, EHCI_SCRATCH + 64
    mov ebx, 64
    mov ecx, QTD_TOK_PID_IN
    call ehci_ctrl_xfer
    jc .fail

    mov esi, EHCI_SCRATCH + 64
    movzx edx, word [esi + 2]
    cmp edx, 64
    jbe .len_ok
    mov edx, 64
.len_ok:
    mov byte [ehci_cfg_val], 1
    mov al, [esi + 5]
    test al, al
    jz .cfg_ok
    mov [ehci_cfg_val], al
.cfg_ok:
    mov byte [ehci_found_msd], 0
    mov byte [ehci_ep_in], 0
    mov byte [ehci_ep_out], 0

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
    cmp byte [esi + ecx + 5], 0x08
    jne .not_msd
    cmp byte [esi + ecx + 6], 0x06
    jne .not_msd
    cmp byte [esi + ecx + 7], 0x50
    jne .not_msd
    mov byte [ehci_found_msd], 1
    jmp .next_desc
.not_msd:
    mov byte [ehci_found_msd], 0
    jmp .next_desc

.chk_ep:
    cmp bl, 5
    jne .next_desc
    cmp byte [ehci_found_msd], 1
    jne .next_desc
    mov al, [esi + ecx + 3]
    and al, 0x03
    cmp al, 0x02
    jne .next_desc
    mov al, [esi + ecx + 2]
    movzx ebx, word [esi + ecx + 4]
    and ebx, 0x7FF
    test ebx, ebx
    jz .mps_done
    mov [ehci_ep_mps], bx
.mps_done:
    test al, 0x80
    jnz .ep_in
    and al, 0x0F
    mov [ehci_ep_out], al
    jmp .next_desc
.ep_in:
    and al, 0x0F
    mov [ehci_ep_in], al

.next_desc:
    movzx eax, byte [esi + ecx + 0]
    test eax, eax
    jz .check_parsed
    add ecx, eax
    jmp .desc_loop

.check_parsed:
    cmp byte [ehci_found_msd], 1
    jne .fail
    cmp byte [ehci_ep_in], 0
    je .fail
    cmp byte [ehci_ep_out], 0
    je .fail

    ; SET_CONFIGURATION
    movzx eax, byte [ehci_cfg_val]
    shl eax, 16
    or eax, 0x00000900
    mov dword [EHCI_SCRATCH + 0], eax
    mov dword [EHCI_SCRATCH + 4], 0x00000000
    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
    call ehci_ctrl_xfer
    jc .fail

    call ehci_scsi_read_capacity10
    jc .fail

    popad
    stc
    ret
.fail:
    popad
    clc
    ret

; EDI = qTD addr, EAX = next qTD, EBX = token, EDX = data buf, ECX = byte len
ehci_fill_qtd:
    push eax
    push ecx
    push edx
    mov [edi + 0], eax
    mov dword [edi + 4], 1
    mov [edi + 8], ebx
    mov [edi + 12], edx
    mov dword [edi + 16], 0
    mov dword [edi + 20], 0
    mov dword [edi + 24], 0
    mov dword [edi + 28], 0

    test ecx, ecx
    jz .done
    ; Page 1..4 pointers aligned to 4 KiB
    mov eax, edx
    and eax, 0xFFFFF000
    add eax, 0x1000
    mov [edi + 16], eax
    add eax, 0x1000
    mov [edi + 20], eax
    add eax, 0x1000
    mov [edi + 24], eax
    add eax, 0x1000
    mov [edi + 28], eax
.done:
    pop edx
    pop ecx
    pop eax
    ret

ehci_run_qtds:
    pushad
    mov esi, [ehci_op]
    mov dword [EHCI_QH_ASYNC + 12], 0                ; current qTD (cleared)
    mov dword [EHCI_QH_ASYNC + 16], EHCI_QTD_POOL    ; next qTD -> first qTD
    mov dword [EHCI_QH_ASYNC + 20], 1                ; alt next qTD = invalid
    mov dword [EHCI_QH_ASYNC + 24], 0                ; clear token (HALT/ACTIVE)

    ; Doorbell / make sure async is enabled
    mov eax, [esi + 0x00]
    or eax, EHCI_CMD_RUN | EHCI_CMD_ASYNC_EN
    mov [esi + 0x00], eax

    mov ecx, 3000000
.poll:
    mov ebx, EHCI_QTD_POOL
    xor ebp, ebp
.walk:
    mov eax, [ebx + 8]
    test eax, QTD_TOK_ACTIVE
    jz .chk_err
    mov ebp, 1
.chk_err:
    test eax, QTD_TOK_ERR_ANY
    jnz .err
    mov eax, [ebx + 0]
    test eax, 1
    jnz .end_chain
    and eax, ~0x1F
    mov ebx, eax
    jmp .walk

.end_chain:
    test ebp, ebp
    jz .ok
    pause
    loop .poll
    jmp .err

.ok:
    popad
    clc
    ret
.err:
    popad
    stc
    ret

; EAX = data buf, EBX = len, ECX = PID (QTD_TOK_PID_IN / QTD_TOK_PID_OUT)
ehci_ctrl_xfer:
    pushad
    mov [ectrl_buf], eax
    mov [ectrl_len], ebx
    mov [ectrl_pid], ecx

    movzx eax, word [ehci_ep_mps]
    shl eax, 16
    or eax, 0x0800E000            ; C=1, H=1, DTC=1, EPS=HighSpeed(2)
    movzx edx, byte [ehci_dev_addr]
    or eax, edx
    mov [EHCI_QH_ASYNC + 4], eax

    ; Setup qTD (8 bytes, data0)
    mov edi, EHCI_QTD_POOL
    mov eax, EHCI_QTD_POOL + 32
    mov ebx, (8 << 16) | QTD_TOK_PID_SETUP | (3 << 10) | QTD_TOK_ACTIVE
    mov edx, EHCI_SCRATCH
    mov ecx, 8
    call ehci_fill_qtd

    mov dword [ehci_next_qtd], EHCI_QTD_POOL + 32
    mov dword [ehci_data_tog], QTD_TOK_TOGGLE

    cmp dword [ectrl_len], 0
    je .status_stage

    mov ecx, [ectrl_len]
    cmp ecx, 64
    jbe .len_ok
    mov ecx, 64
.len_ok:
    mov edi, [ehci_next_qtd]
    mov eax, edi
    add eax, 32
    mov ebx, ecx
    shl ebx, 16
    or ebx, [ectrl_pid]
    or ebx, [ehci_data_tog]
    or ebx, (3 << 10) | QTD_TOK_ACTIVE
    mov edx, [ectrl_buf]
    call ehci_fill_qtd
    add dword [ehci_next_qtd], 32

.status_stage:
    mov ecx, QTD_TOK_PID_IN
    cmp dword [ectrl_len], 0
    je .st_ok
    cmp dword [ectrl_pid], QTD_TOK_PID_IN
    jne .st_ok
    mov ecx, QTD_TOK_PID_OUT
.st_ok:
    mov edi, [ehci_next_qtd]
    mov eax, 1
    mov ebx, QTD_TOK_TOGGLE | (3 << 10) | QTD_TOK_ACTIVE
    or ebx, ecx
    xor edx, edx
    xor ecx, ecx
    call ehci_fill_qtd

    call ehci_run_qtds
    jc .fail
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

; EAX = buf, EBX = total bytes, ECX = PID (QTD_TOK_PID_IN / QTD_TOK_PID_OUT)
ehci_bulk_xfer:
    pushad
    mov [eblk_buf], eax
    mov [eblk_rem], ebx
    mov [eblk_pid], ecx

    test ebx, ebx
    jz .ok

    movzx eax, word [ehci_ep_mps]
    test eax, eax
    jnz .mps_ok
    mov eax, 512
.mps_ok:
    mov [eblk_mps], eax

    mov dl, [ehci_ep_out]
    cmp dword [eblk_pid], QTD_TOK_PID_OUT
    je .ep_ok
    mov dl, [ehci_ep_in]
.ep_ok:
    movzx eax, dl
    shl eax, 8
    movzx edx, word [ehci_ep_mps]
    shl edx, 16
    or eax, edx
    or eax, 0x0000E000            ; H=1, DTC=1, EPS=HighSpeed(2)
    movzx edx, byte [ehci_dev_addr]
    or eax, edx
    mov [EHCI_QH_ASYNC + 4], eax

    xor eax, eax
    mov [eblk_off], eax
    mov edi, EHCI_QTD_POOL

.chunk_loop:
    mov eax, [eblk_rem]
    test eax, eax
    jz .submit

    cmp edi, EHCI_SCRATCH - 32
    jae .fail

    ; Up to 16384 bytes per qTD (within 4x 4KB pages)
    cmp eax, 16384
    jbe .clen_ok
    mov eax, 16384
.clen_ok:
    mov [eblk_clen], eax

    mov ebx, eax
    shl ebx, 16
    or ebx, [eblk_pid]
    or ebx, (3 << 10) | QTD_TOK_ACTIVE

    cmp dword [eblk_pid], QTD_TOK_PID_OUT
    je .tog_out
    cmp byte [ehci_ep_in_tog], 0
    je .tog_done
    or ebx, QTD_TOK_TOGGLE
    jmp .tog_done
.tog_out:
    cmp byte [ehci_ep_out_tog], 0
    je .tog_done
    or ebx, QTD_TOK_TOGGLE
.tog_done:

    mov eax, edi
    add eax, 32
    mov edx, [eblk_rem]
    sub edx, [eblk_clen]
    jnz .has_next
    mov eax, 1
.has_next:
    mov edx, [eblk_buf]
    add edx, [eblk_off]
    mov ecx, [eblk_clen]
    call ehci_fill_qtd

    ; Update toggle bit if odd number of packets in this qTD
    mov eax, [eblk_clen]
    xor edx, edx
    div dword [eblk_mps]
    test edx, edx
    jz .even_pkts
    inc eax
.even_pkts:
    test eax, 1
    jz .no_flip
    cmp dword [eblk_pid], QTD_TOK_PID_OUT
    je .flip_out
    xor byte [ehci_ep_in_tog], 1
    jmp .no_flip
.flip_out:
    xor byte [ehci_ep_out_tog], 1
.no_flip:

    mov eax, [eblk_clen]
    add [eblk_off], eax
    sub [eblk_rem], eax
    add edi, 32
    jmp .chunk_loop

.submit:
    call ehci_run_qtds
    jc .fail
.ok:
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

ehci_bot_cmd:
    pushad
    mov [ebot_cdb], esi
    mov [ebot_buf], eax
    mov [ebot_len], ebx
    mov [ebot_flags], ecx

    mov edi, EHCI_SCRATCH
    mov ecx, 31
    xor al, al
    rep stosb

    mov dword [EHCI_SCRATCH + 0], 0x43425355
    inc dword [ehci_cbw_tag]
    mov eax, [ehci_cbw_tag]
    mov [EHCI_SCRATCH + 4], eax
    mov eax, [ebot_len]
    mov [EHCI_SCRATCH + 8], eax
    mov al, byte [ebot_flags]
    mov [EHCI_SCRATCH + 12], al
    mov byte [EHCI_SCRATCH + 13], 0
    mov byte [EHCI_SCRATCH + 14], 10

    mov esi, [ebot_cdb]
    mov edi, EHCI_SCRATCH + 15
    mov ecx, 10
    rep movsb

    mov eax, EHCI_SCRATCH
    mov ebx, 31
    mov ecx, QTD_TOK_PID_OUT
    call ehci_bulk_xfer
    jc .fail

    cmp dword [ebot_len], 0
    je .csw

    mov ecx, QTD_TOK_PID_OUT
    test byte [ebot_flags], 0x80
    jz .dir_ok
    mov ecx, QTD_TOK_PID_IN
.dir_ok:
    mov eax, [ebot_buf]
    mov ebx, [ebot_len]
    call ehci_bulk_xfer
    jc .fail

.csw:
    mov dword [EHCI_SCRATCH + 64], 0
    mov eax, EHCI_SCRATCH + 64
    mov ebx, 13
    mov ecx, QTD_TOK_PID_IN
    call ehci_bulk_xfer
    jc .fail

    cmp dword [EHCI_SCRATCH + 64], 0x53425355
    jne .fail
    cmp byte [EHCI_SCRATCH + 64 + 12], 0
    jne .fail

    popad
    clc
    ret
.fail:
    popad
    stc
    ret

ehci_scsi_read_capacity10:
    pushad
    call scsi_clear_cdb
    mov byte [scsi_cdb_buf + 0], 0x25

    mov esi, scsi_cdb_buf
    mov eax, EHCI_SCRATCH + 128
    mov ebx, 8
    mov ecx, 0x80
    call ehci_bot_cmd
    jc .fail

    mov eax, [EHCI_SCRATCH + 128]
    bswap eax
    inc eax
    test eax, eax
    jnz .ok_sec
    mov eax, 1
.ok_sec:
    mov [ehci_msd_sectors], eax
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

ehci_msd_read_sector:
    pushad
    mov [ehci_io_lba], eax
    mov [ehci_io_buf], edi
    call scsi_clear_cdb
    mov byte [scsi_cdb_buf + 0], 0x28
    mov eax, [ehci_io_lba]
    bswap eax
    mov [scsi_cdb_buf + 2], eax
    mov byte [scsi_cdb_buf + 8], 1
    mov esi, scsi_cdb_buf
    mov eax, EHCI_SCRATCH + 256
    mov ebx, 512
    mov ecx, 0x80
    call ehci_bot_cmd
    jc .fail
    mov esi, EHCI_SCRATCH + 256
    mov edi, [ehci_io_buf]
    mov ecx, 512
    call memcpy
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

ehci_msd_write_sector:
    pushad
    mov [ehci_io_lba], eax
    mov esi, edi
    mov edi, EHCI_SCRATCH + 256
    mov ecx, 512
    call memcpy
    call scsi_clear_cdb
    mov byte [scsi_cdb_buf + 0], 0x2A
    mov eax, [ehci_io_lba]
    bswap eax
    mov [scsi_cdb_buf + 2], eax
    mov byte [scsi_cdb_buf + 8], 1
    mov esi, scsi_cdb_buf
    mov eax, EHCI_SCRATCH + 256
    mov ebx, 512
    mov ecx, 0x00
    call ehci_bot_cmd
    jc .fail
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

