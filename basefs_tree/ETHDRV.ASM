; =============================================================================
; ETHDRV.ASM - Realtek RTL8139 Ethernet Driver for SpheraOS/32
; Loaded at 0x00800000 by BROWSER.APP (or any network app)
;
; Build (FASM / FASM.SPG):
;   run fasm.spg ethdrv.asm ethdrv.bin
;
; QEMU emulation:
;   -netdev user,id=n0 -device rtl8139,netdev=n0
;
; Driver ABI Header at 0x00800000 ('ETH1'):
;   +0   dd 'ETH1'
;   +4   dd drv_init     () -> EAX = 0 (OK) / -1 (no NIC)
;   +8   dd drv_send     (ESI = buf, ECX = len) -> EAX = 0 / -1
;   +12  dd drv_recv     (EDI = buf, ECX = max) -> EAX = len (0 if empty)
;   +16  dd drv_get_mac  (EDI = 6-byte buffer)
;   +20  dd drv_link_up  () -> EAX = 1 / 0
;   +24  dd drv_name     () -> EAX = ptr to ASCIIZ name
; =============================================================================

        format  binary
        use32
        org     800000h

        db      'ETH1'
        dd      drv_init
        dd      drv_send
        dd      drv_recv
        dd      drv_get_mac
        dd      drv_link_up
        dd      drv_name

RX_BUF          equ 810000h             ; 8 KB + 16 + 1500 bytes
TX_BUF_BASE     equ 814000h             ; 4 * 2048 bytes (814000..816000)

; RTL8139 registers (offset from io_base)
REG_IDR0        equ 00h
REG_TSD0        equ 10h
REG_TSAD0       equ 20h
REG_RBSTART     equ 30h
REG_CR          equ 37h
REG_CAPR        equ 38h
REG_IMR         equ 3Ch
REG_ISR         equ 3Eh
REG_TCR         equ 40h
REG_RCR         equ 44h
REG_CONFIG1     equ 52h
REG_MSR         equ 58h

; =============================================================================
; drv_init() -> EAX = 0 on success, -1 if RTL8139 not found
; =============================================================================
drv_init:
        pushad
        ; Scan PCI bus 0..255, dev 0..31, func 0 for Vendor 10EC / Device 8139
        xor     ebx, ebx                ; bus
.bus_loop:
        xor     ecx, ecx                ; dev
.dev_loop:
        mov     eax, 80000000h
        mov     edx, ebx
        shl     edx, 16
        or      eax, edx
        mov     edx, ecx
        shl     edx, 11
        or      eax, edx                ; reg = 0 (Vendor/Device)
        mov     dx, 0CF8h
        out     dx, eax
        mov     dx, 0CFCh
        in      eax, dx
        cmp     eax, 813910ECh
        je      .found_nic

        inc     ecx
        cmp     ecx, 32
        jb      .dev_loop
        inc     ebx
        cmp     ebx, 8                  ; scan buses 0..7 (fast)
        jb      .bus_loop

        popad
        mov     eax, -1
        ret

.found_nic:
        ; Save PCI bus/dev base address in EBP
        mov     ebp, 80000000h
        mov     edx, ebx
        shl     edx, 16
        or      ebp, edx
        mov     edx, ecx
        shl     edx, 11
        or      ebp, edx

        ; Enable Bus Master (bit 2) & I/O Space (bit 0) in PCI Command (reg 04h)
        lea     eax, [ebp + 04h]
        mov     dx, 0CF8h
        out     dx, eax
        mov     dx, 0CFCh
        in      eax, dx
        or      eax, 05h
        push    eax
        lea     eax, [ebp + 04h]
        mov     dx, 0CF8h
        out     dx, eax
        pop     eax
        mov     dx, 0CFCh
        out     dx, eax

        ; Read BAR0 (reg 10h)
        lea     eax, [ebp + 10h]
        mov     dx, 0CF8h
        out     dx, eax
        mov     dx, 0CFCh
        in      eax, dx
        and     eax, 0FFFCh
        mov     [io_base], eax

        ; Power on (CONFIG1 = 0)
        mov     edx, eax
        add     edx, REG_CONFIG1
        xor     al, al
        out     dx, al

        ; Software reset (CR = 0x10)
        mov     edx, [io_base]
        add     edx, REG_CR
        mov     al, 10h
        out     dx, al
        mov     ecx, 100000
.wait_rst:
        in      al, dx
        test    al, 10h
        jz      .rst_done
        dec     ecx
        jnz     .wait_rst
.rst_done:
        ; Zero RX buffer (12 KB)
        mov     edi, RX_BUF
        mov     ecx, 3072
        xor     eax, eax
        rep     stosd

        ; Read 6-byte MAC from IDR0..IDR5
        mov     edx, [io_base]
        xor     ecx, ecx
.read_mac:
        in      al, dx
        mov     [mac_addr + ecx], al
        inc     edx
        inc     ecx
        cmp     ecx, 6
        jb      .read_mac

        ; Set RBSTART = RX_BUF
        mov     edx, [io_base]
        add     edx, REG_RBSTART
        mov     eax, RX_BUF
        out     dx, eax

        ; Clear IMR (polling mode) and ISR
        mov     edx, [io_base]
        add     edx, REG_IMR
        xor     ax, ax
        out     dx, ax
        mov     edx, [io_base]
        add     edx, REG_ISR
        mov     ax, 0FFFFh
        out     dx, ax

        ; Enable RX + TX (CR = 0x0C)
        mov     edx, [io_base]
        add     edx, REG_CR
        mov     al, 0Ch
        out     dx, al

        ; RCR: Accept Broadcast + Multicast + MyPhys + Wrap (0x8E)
        mov     edx, [io_base]
        add     edx, REG_RCR
        mov     eax, 8Eh
        out     dx, eax

        ; TCR: normal IFG + max DMA burst
        mov     edx, [io_base]
        add     edx, REG_TCR
        mov     eax, 03000700h
        out     dx, eax

        mov     dword [rx_off], 0
        mov     dword [tx_cur], 0
        mov     byte [nic_ready], 1

        popad
        xor     eax, eax
        ret

; =============================================================================
; drv_send(ESI = pkt, ECX = len) -> EAX = 0 / -1
; =============================================================================
drv_send:
        cmp     byte [nic_ready], 0
        je      .err
        cmp     ecx, 1514
        ja      .err
        test    ecx, ecx
        jz      .err

        pushad
        mov     ebx, [tx_cur]
        mov     edi, ebx
        shl     edi, 11                 ; * 2048
        add     edi, TX_BUF_BASE
        push    edi
        push    ecx
        rep     movsb
        pop     ecx
        cmp     ecx, 60
        jae     .len_ok
        ; Pad short Ethernet frames to 60 bytes
        mov     edx, 60
        sub     edx, ecx
        push    ecx
        mov     ecx, edx
        xor     al, al
        rep     stosb
        pop     ecx
        mov     ecx, 60
.len_ok:
        pop     eax                     ; TX buffer phys addr

        ; Write TSADn
        mov     edx, [io_base]
        add     edx, REG_TSAD0
        lea     edx, [edx + ebx*4]
        out     dx, eax

        ; Write TSDn (length in bits 0..12)
        mov     edx, [io_base]
        add     edx, REG_TSD0
        lea     edx, [edx + ebx*4]
        mov     eax, ecx
        out     dx, eax

        inc     ebx
        and     ebx, 3
        mov     [tx_cur], ebx

        popad
        xor     eax, eax
        ret
.err:
        mov     eax, -1
        ret

; =============================================================================
; drv_recv(EDI = buf, ECX = max_len) -> EAX = bytes received (0 if none)
; =============================================================================
drv_recv:
        cmp     byte [nic_ready], 0
        je      .empty

        mov     edx, [io_base]
        add     edx, REG_CR
        in      al, dx
        test    al, 01h                 ; BUFE (Buffer Empty)
        jnz     .empty

        push    ebx
        push    esi
        push    edi
        push    ecx

        mov     ebx, [rx_off]
        lea     esi, [RX_BUF + ebx]
        mov     ax, [esi]               ; RX status
        movzx   edx, word [esi + 2]     ; packet length (including 4-byte CRC)
        test    ax, 01h                 ; ROK (Receive OK)
        jz      .bad_pkt
        cmp     edx, 64
        jb      .bad_pkt
        cmp     edx, 1522
        ja      .bad_pkt

        ; Copy (len - 4) bytes (strip Ethernet FCS/CRC)
        mov     eax, edx
        sub     eax, 4
        pop     ecx                     ; max_len
        push    eax                     ; save real_len
        cmp     eax, ecx
        jbe     .cp_ok
        mov     eax, ecx
.cp_ok:
        mov     ecx, eax
        add     esi, 4
        rep     movsb
        pop     eax                     ; real_len

        ; Advance rx_off = (rx_off + pkt_len + 4 + 3) & ~3, wrap at 8192
        add     ebx, edx
        add     ebx, 4 + 3
        and     ebx, 0FFFFFFFCh
        and     ebx, 1FFFh
        mov     [rx_off], ebx

        ; Update CAPR = (rx_off - 16)
        push    eax
        mov     eax, ebx
        sub     eax, 16
        mov     edx, [io_base]
        add     edx, REG_CAPR
        out     dx, ax

        ; Ack ISR
        mov     edx, [io_base]
        add     edx, REG_ISR
        mov     ax, 0FFFFh
        out     dx, ax
        pop     eax

        pop     edi
        pop     esi
        pop     ebx
        ret

.bad_pkt:
        ; Reset RX offset if corrupt
        pop     ecx
        pop     edi
        pop     esi
        pop     ebx
.empty:
        xor     eax, eax
        ret

; =============================================================================
; drv_get_mac(EDI = 6-byte buffer)
; =============================================================================
drv_get_mac:
        push    esi
        push    edi
        push    ecx
        mov     esi, mac_addr
        mov     ecx, 6
        rep     movsb
        pop     ecx
        pop     edi
        pop     esi
        ret

; =============================================================================
; drv_link_up() -> EAX = 1 / 0
; =============================================================================
drv_link_up:
        cmp     byte [nic_ready], 0
        je      .down
        mov     edx, [io_base]
        add     edx, REG_MSR
        in      al, dx
        test    al, 04h                 ; Link status bit (active low on real HW, 0 in QEMU)
        mov     eax, 1
        ret
.down:
        xor     eax, eax
        ret

; =============================================================================
; drv_name() -> EAX = ptr
; =============================================================================
drv_name:
        mov     eax, str_name
        ret

; =============================================================================
; Data
; =============================================================================
str_name        db 'RTL8139', 0
nic_ready       db 0
mac_addr        rb 6
                align 4
io_base         dd 0
rx_off          dd 0
tx_cur          dd 0
