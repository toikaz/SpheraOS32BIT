; SPDX-License-Identifier: Proprietary
; kernel/data.inc - Kernel static read-only data

; =============================================================================
;  Data
; =============================================================================
banner:
    db 27, '[1;36mSpheraOS/32 v0.3', 27, '[0m - ', 27, '[1;37m32-bit Native Kernel', 27, '[0m', 10
    db 'Type ', 27, '[1;33mHELP', 27, '[0m for a list of commands.  Logs: ', 27, '[1;36mDMESG', 27, '[0m', 10, 10, 0

prompt_drive:   db 'A:', 0
prompt_end:     db '> ', 0
msg_unknown:    db 27, '[1;33mUnknown command. Type HELP.', 27, '[0m', 10, 0
msg_exception:  db 27, '[1;31m*** CPU exception ', 0
msg_exc_err:    db '  error=', 0
msg_exc_eip:    db '  EIP=', 0
hex_prefix:     db '0x', 0

msg_help:
    db 'Commands:', 10
    db '  HELP    VER       ECHO    CLS', 10
    db '  PWD     CD        LS/DIR  CAT/TYPE', 10
    db '  WRITE   APPEND    TOUCH   MKDIR/MD', 10
    db '  RMDIR   DEL/RM    REN     CP/COPY', 10
    db '  MOVE/MV RUN/EXEC  SP', 10
    db '  SYNC    FREE/DF   DISK    DISKS', 10
    db '  PCI     DRIVE     FORMAT32 DATE/TIME', 10
    db '  REBOOT  HALT      DMESG   BOOTLOG', 10
    db '  MEM     UNAME     HOSTNAME UPTIME', 10
    db '  LSDEV   STAT      HEAD    TAIL', 10
    db '  WC      HD/HEXDUMP SEC    FSCK', 10
    db '  POWEROFF WHOAMI UNPACK-BASEFS ID SU', 10
    db '  LOGOUT  PULSAR/EDIT RES 320x200 RES 1024x768', 10
    db '  FDISK   INSTALL   INSTALLBOOT KUPDATE', 10, 0

msg_version:
    db 'SpheraOS/32 v0.3', 10
    db '32-bit protected mode.', 10
    db '.sph program loader with int 0x60 API.', 10, 0

msg_fat_fail:       db 'WARNING: FAT32 filesystem not found or invalid.', 10, 0
msg_not_fat32_drv:  db 'Active drive is not FAT32 (use FORMAT32 X:\ or DRIVE).', 10, 0
msg_path_error:     db 'Path not found.', 10, 0
msg_file_not_found: db 'File not found.', 10, 0
msg_is_dir:         db 'This is a directory.', 10, 0
msg_usage_cat:      db 'Usage: CAT file', 10, 0
msg_empty_dir:      db '  (empty)', 10, 0
str_dir_marker:     db '<DIR>', 0

msg_free:           db 'Free clusters: ', 0
msg_clusters_bytes: db ' (', 0
msg_bytes:          db ' bytes)', 10, 0
msg_bytes_nl:       db ' bytes', 10, 0
msg_disk_total:     db 'Volume size : ', 0
msg_kib:            db ' KiB', 10, 0
msg_disk_cluster:   db 'Cluster size: ', 0
msg_disk_fat:       db 'FAT start   : ', 0
msg_disk_data:      db 10, '  data start: ', 0
msg_disk_clusters:  db 'Clusters    : ', 0
msg_ok:             db 'OK', 10, 0
msg_exists:         db 'Already exists.', 10, 0
msg_not_empty:      db 'Directory is not empty.', 10, 0
msg_not_dir:        db 'Not a directory.', 10, 0
msg_root_op:        db 'Operation is not allowed on this directory.', 10, 0
msg_in_use:         db 'Directory is in use.', 10, 0
msg_no_space:       db 'No free cluster left on the volume.', 10, 0
msg_cannot_create:  db 'Cannot create the file.', 10, 0
msg_io_error:       db 'Disk I/O error.', 10, 0
msg_text_long:      db 'Text is too long (max 4000 bytes).', 10, 0
msg_bad_name:       db 'Invalid 8.3 file name.', 10, 0
msg_too_large:      db 'File is too large (max 256 KiB).', 10, 0
msg_usage_write:    db 'Usage: WRITE file [text]', 10, 0
msg_usage_touch:    db 'Usage: TOUCH file', 10, 0
msg_usage_mkdir:    db 'Usage: MKDIR path', 10, 0
msg_usage_rmdir:    db 'Usage: RMDIR path', 10, 0
msg_usage_del:      db 'Usage: DEL file', 10, 0
msg_usage_ren:      db 'Usage: REN old new', 10, 0
msg_usage_cp:       db 'Usage: CP source destination', 10, 0
msg_usage_run:      db 'Usage: RUN file.sph', 10, 0
msg_bad_sph:        db 'Not a valid Sphera .sph program.', 10, 0
msg_prog_too_large: db 'Program is too large (max 3GB).', 10, 0
msg_run:            db 'Running ', 0
msg_run_size:       db ' (', 0
msg_run_exit:       db 'Program exited.', 10, 0

; Disk & PCI commands strings
msg_pci_hdr:            db 'PCI Storage Controllers:', 10, 0
msg_pci_none:           db '  No PCI mass storage controllers found.', 10, 0
msg_two_sp:             db '  ', 0
msg_pci_type:           db ' [', 0
msg_pci_ahci:           db 'SATA/AHCI]', 0
msg_pci_ide:            db 'IDE]', 0
msg_pci_nvme:           db 'NVMe]', 0
msg_pci_other:          db 'OTHER]', 0
msg_pci_id:             db ' dev=', 0
msg_pci_bar:            db ' bar=', 0

msg_disks_hdr:          db 'Detected drives:', 10, 0
msg_no_disks:           db '  No AHCI/SATA, ATA or USB drives detected.', 10, 0
msg_bus_ahci:           db '[SATA] ', 0
msg_bus_ata:            db '[IDE]  ', 0
msg_bus_usb:            db '[USB]  ', 0
msg_fat32_tag:          db ' [FAT32: ', 0
msg_yes:                db 'YES', 0
msg_no:                 db 'NO', 0
msg_size_tag:           db '] size=', 0
msg_kib_sp:             db ' KiB', 0
msg_mib_sp:             db ' MiB', 0
msg_label_tag:          db ' label=', 0
msg_none_lbl:           db '<NONE>', 0
str_no_name:            db 'NO NAME', 0
fs_name_fat32:          db 'FAT32', 0
fs_name_fat16:          db 'FAT16', 0
fs_name_fat12:          db 'FAT12', 0
fs_name_ntfs:           db 'NTFS', 0
fs_name_raw:            db 'RAW/OTHER', 0

msg_usage_drive:        db 'Usage: DRIVE X:\', 10, 0
msg_bad_drive:          db 'Invalid drive specification.', 10, 0
msg_drive_missing:      db 'Drive is not available.', 10, 0
msg_drive_switched:     db 'Switched to drive ', 0
msg_drive_warn_nofat32: db ': (not FAT32)', 10, 0
msg_colon_nl:           db ':', 10, 0

msg_extfs_ram:       db 'ExtFS: using preloaded SBF1 from RAM.', 10, 0
msg_pre_ok:          db '[ExtFS] Preloaded into RAM via BIOS.', 10, 0
msg_pre_drv:         db '[ExtFS] Skip BIOS preload (drv < 0x80).', 10, 0
msg_pre_ram:         db '[ExtFS] Skip BIOS preload (RAM < 96 MiB).', 10, 0
msg_pre_i13:         db '[ExtFS] BIOS int 13h read error.', 10, 0
msg_pre_mag:         db '[ExtFS] No SBF1 signature at LBA 1104.', 10, 0
msg_extfs_found:     db 'ExtFS: reading SBF1 from drive ', 0
msg_extfs_none:      db 'ExtFS: no SBF1 image at LBA 1104.', 10, 0
msg_extfs_diag:      db '  BIOS preload status=', 0
msg_extfs_drv:       db ' drv=', 0
msg_extfs_err:       db ' ah=', 0
msg_extfs_mag:       db ' magic=', 0
msg_basefs_bad:      db 'BaseFS: invalid SBF1 image.', 10, 0
msg_basefs_too_large: db 'BaseFS: image exceeds target disk size.', 10, 0
msg_basefs_result:   db 'BaseFS: installed=', 0
msg_basefs_skipped:  db ', skipped=', 0
msg_basefs_skip:     db 'BaseFS: skipped entry', 10, 0

str_yes_word:       db 'YES', 0

align 4
; Установщик использует те же boot.bin и kernel.bin, из которых запущено ядро.
; boot.bin встраивается отдельно, kernel.bin копируется из адреса 0x10000.
    align 16
embedded_boot_image:
    incbin "build/boot.bin"
embedded_boot_image_end:

; Встроенный образ BaseFS; pack_basefs.py создаёт build/basefs.bin.
    align 16
basefs_image:
    incbin "build/basefs.bin"
basefs_image_end:

unpack_img_ptr      dd basefs_image
unpack_img_max      dd 0
extfs_base_lba      dd 0
extfs_total_sectors dd 0
unpack_count        dd 0
unpack_entry        dd 0
unpack_record       dd 0
unpack_ok           dd 0
unpack_skipped      dd 0


msg_usage_format32:     db 'Usage: FORMAT32 X: [reserved_sectors]', 10, 0
msg_fmt_ok:             db 'Formatted FAT32 on drive ', 0

dotdot_name83:
    db '..'
    times 9 db ' '



; ---- FDISK & DRIVE X0..X3 strings ----
msg_usage_drive_part:   db 'Usage: DRIVE X[0-3]: (e.g. DRIVE C or DRIVE C0)', 10, 0
msg_usage_fdisk:        db 'Usage: FDISK X [LIST|INIT|AUTO [osMB]|ADD <0-3> <hex> <MB>|ADDLBA <0-3> <hex> <lba> <sec>|DEL <0-3>|ACTIVE <0-3>]', 10, 0
msg_fdisk_hdr:          db 'MBR partitions on ', 0
msg_fdisk_cols:         db 'Slot Act Type Name   StartLBA   Sectors    SizeMB', 10, 0
msg_fdisk_no_mbr:       db 'No valid MBR (0xAA55). Use: FDISK X INIT', 10, 0
msg_fdisk_init_ok:      db 'MBR initialized (empty table).', 10, 0
msg_fdisk_add_ok:       db 'Partition saved. Run FORMAT32 Xn or DRIVE Xn.', 10, 0
msg_fdisk_del_ok:       db 'Partition deleted.', 10, 0
msg_fdisk_act_ok:       db 'Bootable flag updated.', 10, 0
msg_fdisk_bad_slot:     db 'Invalid slot (must be 0..3).', 10, 0
msg_fdisk_bad_type:     db 'Invalid hex type (e.g. 0C, 0B, 83, 07, 06).', 10, 0
msg_fdisk_bad_size:     db 'Invalid size or out of disk space.', 10, 0
msg_fdisk_empty:        db '(empty)', 10, 0
msg_fdisk_t_fat32:      db 'FAT32 ', 0
msg_fdisk_t_fat16:      db 'FAT16 ', 0
msg_fdisk_t_ntfs:       db 'NTFS  ', 0
msg_fdisk_t_ext:        db 'Linux ', 0
msg_fdisk_t_gpt:        db 'GPT   ', 0
msg_fdisk_t_ex:         db 'Extend', 0
msg_fdisk_t_unk:        db 'Other ', 0
msg_part_missing:       db 'Partition not found or invalid MBR.', 10, 0
msg_part_fmt_ok:        db 'Partition formatted as FAT32.', 10, 0

msg_fdisk_auto_ok:      db 'Auto layout OK: 0..200MB reserved for boot+stage2+kernel, X0=OS (active *), X1=DATA.', 10, 'Next: FORMAT32 X0, FORMAT32 X1, DRIVE X0', 10, 0

; ---- INITFS / RAM disk strings ----
msg_initfs_ok:          db 'INITFS: RAM disk ready as ', 0
msg_initfs_mb:          db ': (', 0
msg_initfs_end:         db ' MiB @ 0x18000000)', 10, 0
msg_initfs_no_slot:     db 'INITFS: no free drive slot (A..E full).', 10, 0
msg_initfs_usage:       db 'Usage: INITFS [sizeMB] | INITFS MOUNT [sizeMB] | INITFS BOOT [sizeMB]', 10, 0
msg_initfs_unpack:      db 'INITFS: unpacking BaseFS into RAM disk...', 10, 0
msg_ram_tag:            db '[RAM] ', 0

; ---- INSTALL / INSTALLBOOT strings ----
msg_inst_usage:         db 'Usage: INSTALL <dst> [src_usb] [end_lba] (e.g. INSTALL B or INSTALL B C)', 10, 0
msg_inst_no_usb:        db 'INSTALL: no USB drive found (check DISKS).', 10, 0
msg_inst_auto_src:      db 'INSTALL: auto-selected USB drive ', 0
msg_inst_no_ram:        db 'INSTALL: source/dest cannot be a RAM disk (INITFS).', 10, 0
msg_inst_same:          db 'INSTALL: source and destination must be different drives.', 10, 0
msg_inst_bad_src_mbr:   db 'INSTALL: source LBA 0 has no 0xAA55 boot signature.', 10, 0
msg_inst_copying:       db 'INSTALL: copying boot + stage2 + kernel', 0
msg_inst_ok:            db 10, 'INSTALL OK! Partition table preserved on ', 0
msg_inst_snap:          db 'INSTALL: using RAM snapshot of boot+stage2+kernel (', 0
msg_inst_snap_sec:      db ' kernel sectors).', 10, 0
msg_inst_no_snap:       db 'INSTALL: RAM boot snapshot invalid (BSNP missing).', 10, 0
