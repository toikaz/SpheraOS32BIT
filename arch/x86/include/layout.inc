; SPDX-License-Identifier: Proprietary
; arch/x86/include/layout.inc - Fixed memory layout & constants

; -----------------------------------------------------------------------------
; Fixed memory layout
; -----------------------------------------------------------------------------
SECTOR_BUF      equ 0x200000        ; 512 byte scratch sector
SECTOR_BUF2     equ 0x200200        ; second 512 byte sector
CLUSTER_BUF     equ 0x201000        ; one cluster, max 32 KiB
; Буфер копирования вынесен выше образа ядра: BaseFS может увеличить kernel.bin.
COPY_BUF        equ 0x400000        ; file copy buffer (320 KiB)
COPY_MAX        equ 0x50000
LINE_BUF        equ 0x380000        ; shell input line (above 544K kernel image)
TEXT_BUF        equ 0x380400        ; joined command arguments
PATH_TMP        equ 0x381400        ; path resolver scratch
SPLIT_BUF       equ 0x381500        ; split_path scratch
NAME_STR        equ 0x381600        ; one path component / file name
NAME83          equ 0x381640        ; 11 byte FAT name + spare
ENTRY_OUT       equ 0x381660        ; directory entry search result
STACK_TOP       equ 0x3A0000

; Persistent buffers above the program stack (never touched by sector I/O)
KLOG_BUF        equ 0x210000        ; kernel log ring text (32 KiB)
KLOG_SIZE       equ 0x8000
AUTH_BUF        equ 0x218000        ; /SYS/USERS.CFG / SYSTEM.CFG scratch (16 KiB)
AUTH_MAX        equ 0x4000
FILE_BUF        equ 0x220000        ; whole-file buffer for HEAD/TAIL/STAT (256 KiB)
FILE_MAX        equ 0x40000
EDIT_BUF        equ 0x260000        ; PULSAR/EDIT text buffer (64 KiB)
EDIT_MAX        equ 0x10000
CON_FONT_ADDR   equ 0x5000
CON_FB_BUF      equ 0x460000
CON_COLS        equ 128
CON_ROWS        equ 48

; Sphera program (.sph) memory layout
PROG_LOAD       equ 0x1000000       ; high programs are loaded at 16 MiB
PROG_LOAD_LOW   equ 0x100000        ; legacy programs are loaded at 1 MiB
PROG_LOW_MAX    equ 0x100000        ; max 1 MiB for 0x100000 programs (below 0x210000)
PROG_MAX        equ 0x40000000      ; maximum program file / memory (1 GiB)
PROG_STACK_TOP  equ 0x2100000       ; legacy fallback (prog_execute places ESP above PH_MEMSIZE)
PROG_STACK_SIZE equ 0x10000         ; 64 KiB of stack

; AHCI DMA structures memory pool (above 2 MiB, safe from programs)
AHCI_MEM_BASE   equ 0x280000        ; +0=CLB(1K), +0x400=FB(256B), +0x500=CTBA(256B)
AHCI_PORT_STRIDE equ 0x800          ; 2048 bytes aligned per drive slot

; UHCI & USB Mass Storage structures (above AHCI pool)
UHCI_FL_BASE    equ 0x290000        ; 4 KiB aligned 1024-dword frame list
UHCI_QH_DUMMY   equ 0x291000        ; dummy terminating QH
UHCI_QH_MAIN    equ 0x291020        ; active transfer QH
UHCI_TD_POOL    equ 0x291100        ; TD pool (32 bytes each, up to 0x294000)
USB_SCRATCH     equ 0x294000        ; descriptors / CBW / CSW / chunk staging

; EHCI & USB 2.0 Mass Storage structures (above UHCI pool)
EHCI_FL_BASE    equ 0x2A0000        ; 4 KiB aligned 1024-dword periodic frame list
EHCI_QH_ASYNC   equ 0x2A1000        ; 32-byte aligned async queue head
EHCI_QTD_POOL   equ 0x2A1100        ; 32-byte aligned qTD pool
EHCI_SCRATCH    equ 0x2A4000        ; setup / CBW / CSW / sector buffer

; .sph header (32 bytes, part of the loaded image)
PH_MAGIC        equ 0
PH_VERSION      equ 4
PH_HDRSIZE      equ 6
PH_ENTRY        equ 8
PH_LOAD         equ 12
PH_IMGSIZE      equ 16
PH_MEMSIZE      equ 20
PH_FLAGS        equ 24
PH_CHKSUM       equ 28
PH_SIZE         equ 32
PH_MAGIC_VALUE  equ 0x31504853      ; 'SPH1' little-endian

; Directory entry search result layout (ENTRY_OUT)
E_LBA           equ 0
E_OFF           equ 4
E_CLUSTER       equ 8
E_SIZE          equ 12
E_ATTR          equ 16
E_SECTOR        equ 20

; Drive slots: 0=A, 1=B, 2=C, 3=D, 4=E
DRIVE_COUNT     equ 5
DRV_TYPE_NONE   equ 0
DRV_TYPE_ATA    equ 1
DRV_TYPE_AHCI   equ 2
DRV_TYPE_USB    equ 3

; INITFS / RAM disk physical address (192 MiB; above kernel/EXTFS/SPHPKG)
BOOT_SNAP_BASE  equ 0x30000000      ; 128 MiB boot+stage2+kernel snapshot (768 MiB, clear of SPWM/MUSL)

; USB PIDs & UHCI TD bits
USB_PID_OUT     equ 0xE1
USB_PID_IN      equ 0x69
USB_PID_SETUP   equ 0x2D

TD_CTRL_ACTLEN_MASK equ 0x7FF
TD_CTRL_BITSTUFF    equ (1 << 17)
TD_CTRL_CRC_TO      equ (1 << 18)
TD_CTRL_NAK         equ (1 << 19)
TD_CTRL_BABBLE      equ (1 << 20)
TD_CTRL_DBUFERR     equ (1 << 21)
TD_CTRL_STALLED     equ (1 << 22)
TD_CTRL_ACTIVE      equ (1 << 23)
TD_CTRL_IOC         equ (1 << 24)
TD_CTRL_IOS         equ (1 << 25)
TD_CTRL_LS          equ (1 << 26)
TD_CTRL_ERR3        equ (3 << 27)
TD_CTRL_SPD         equ (1 << 29)
TD_CTRL_ERR_ANY     equ (TD_CTRL_BITSTUFF | TD_CTRL_CRC_TO | TD_CTRL_BABBLE | TD_CTRL_DBUFERR | TD_CTRL_STALLED)

