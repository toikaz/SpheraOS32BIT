; =============================================================================
;  SpheraOS/32 - init/kernel.asm
;  Master kernel assembly unit (Linux-kernel-style modular layout).
;
;  Assemble from project root:
;      nasm -f bin -I . -I include/sphera init/kernel.asm -o build/kernel.bin
;
;  Load address: 0x08000000 (see arch/x86/boot/stage2.asm)
;  NOTE: Include order is load-bearing — keep extfs_preload.inc inside the
;        first 64 KiB of kernel.bin so 16-bit Real Mode CS=0x1000 works.
; =============================================================================

[BITS 32]
[ORG 0x08000000]

; --- Architecture & Early Entry ---
%include "arch/x86/include/layout.inc"
%include "arch/x86/kernel/head.asm"
%include "arch/x86/kernel/extfs_preload.inc"

; --- Core Console & Input Drivers ---
%include "kernel/console.inc"
%include "drivers/input/ps2.inc"
%include "drivers/video/vga.inc"
%include "kernel/tty.inc"

; --- Core Libraries & Shell ---
%include "lib/string.inc"
%include "shell/shell.inc"
%include "shell/builtins.inc"

; --- Interrupts, Syscalls & Program Loader ---
%include "arch/x86/kernel/traps.inc"
%include "kernel/syscall.inc"
%include "kernel/exec.inc"

; --- Bus & Storage Drivers ---
%include "drivers/pci/pci.inc"
%include "drivers/usb/storage.inc"
%include "drivers/usb/uhci_msd.inc"
%include "drivers/usb/ehci_msd.inc"
%include "drivers/ata/ahci.inc"
%include "drivers/ata/ata_pio.inc"
%include "drivers/block/block.inc"

; --- Filesystems ---
%include "fs/fat32/read.inc"
%include "fs/fat32/write.inc"
%include "fs/basefs.inc"
%include "fs/extfs.inc"

; --- Disk & RTC Shell Commands ---
%include "shell/disk_cmds.inc"
%include "shell/kupdate.inc"
%include "shell/time_cmds.inc"

; --- Static Data & Variables ---
%include "kernel/data.inc"
%include "kernel/bss.inc"

; --- USB Mouse ---
%include "drivers/input/usb_mouse.inc"

; --- Extended Kernel Subsystems (formerly kernel_ext.inc) ---
%include "kernel/printk.inc"
%include "lib/string_ext.inc"
%include "lib/glob.inc"
%include "security/perms.inc"
%include "security/auth.inc"
%include "kernel/autolaunch.inc"
%include "fs/file_util.inc"
%include "shell/ext_cmds.inc"
%include "shell/editor.inc"
%include "kernel/ext_data.inc"
%include "fs/copy.inc"

; --- SP Script Interpreter ---
%include "shell/sp_script/core.inc"
%include "shell/sp_script/helpers.inc"
%include "shell/sp_script/vars.inc"
%include "shell/sp_script/fs_test.inc"
%include "shell/sp_script/cond.inc"
%include "shell/sp_script/scan.inc"
%include "shell/sp_script/funcs.inc"
%include "shell/sp_script/interp.inc"

align 512, db 0

kernel_end:
