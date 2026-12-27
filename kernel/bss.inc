; SPDX-License-Identifier: Proprietary
; kernel/bss.inc - Kernel mutable variables & command names

; -----------------------------------------------------------------------------
; Variables
; -----------------------------------------------------------------------------
align 4
vga_row         dd 0
vga_col         dd 0
vga_attr        db 0x07
serial_skip_lf  db 0
kbd_shift       db 0
kbd_caps        db 0
kbd_extended    db 0
kbd_skip        db 0
kbd_ctrl        db 0
kbd_alt         db 0
align 4
kbd_head        dd 0
kbd_tail        dd 0
kbd_queue       times 32 dd 0
argc            dd 0
argv            times 10 dd 0

; PCI & Storage Subsystem State
pci_ctrl_count          dd 0
pci_tmp_ven_dev         dd 0
pci_tmp_class           dd 0
pci_ctrl_bus            times 16 db 0
pci_ctrl_slot           times 16 db 0
pci_ctrl_func           times 16 db 0
pci_ctrl_sub            times 16 db 0
pci_ctrl_pif            times 16 db 0
pci_ctrl_vendev         times 16 dd 0
pci_ctrl_bar            times 16 dd 0

ahci_abar               dd 0
ahci_pi                 dd 0
ahci_io_lba             dd 0
ahci_io_buf             dd 0
ahci_io_dir             db 0, 0, 0, 0

ide_pri_cmd             dw 0x1F0
ide_pri_ctrl            dw 0x3F6
ide_sec_cmd             dw 0x170
ide_sec_ctrl            dw 0x376
probe_base              dw 0
probe_dev               db 0, 0

; USB UHCI + BOT state
uhci_io                 dw 0
uhci_port_reg           dw 0
usb_dev_addr            db 0
usb_ep_in               db 0
usb_ep_out              db 0
usb_ep_in_tog           db 0
usb_ep_out_tog          db 0
usb_ep_mps              dw 64
usb_cfg_val             db 1
usb_found_msd           db 0, 0, 0
usb_msd_present         dd 0
usb_msd_sectors         dd 0
usb_cbw_tag             dd 0
usb_io_lba              dd 0
usb_io_buf              dd 0
uhci_next_td            dd 0
uhci_tog                dd 0
uctrl_buf               dd 0
uctrl_len               dd 0
uctrl_pid               dd 0
uctrl_dlen              dd 0
ublk_buf                dd 0
ublk_rem                dd 0
ublk_pid                dd 0
ublk_mps                dd 64
ublk_off                dd 0
ublk_plen               dd 0
bot_cdb                 dd 0
bot_buf                 dd 0
bot_len                 dd 0
bot_flags               dd 0
scsi_cdb_buf            times 12 db 0

; USB 2.0 EHCI + BOT state
ehci_base               dd 0
ehci_op                 dd 0
ehci_n_ports            dd 0
ehci_port_reg           dd 0
ehci_dev_addr           db 0
ehci_ep_in              db 0
ehci_ep_out             db 0
ehci_ep_in_tog          db 0
ehci_ep_out_tog         db 0
ehci_ep_mps             dw 64
ehci_cfg_val            db 1
ehci_found_msd          db 0, 0
ehci_msd_present        dd 0
ehci_msd_sectors        dd 0
ehci_cbw_tag            dd 0
ehci_io_lba             dd 0
ehci_io_buf             dd 0
ehci_next_qtd           dd 0
ehci_data_tog           dd 0
ectrl_buf               dd 0
ectrl_len               dd 0
ectrl_pid               dd 0
eblk_buf                dd 0
eblk_rem                dd 0
eblk_pid                dd 0
eblk_mps                dd 512
eblk_off                dd 0
eblk_clen               dd 0
ebot_cdb                dd 0
ebot_buf                dd 0
ebot_len                dd 0
ebot_flags              dd 0

cur_drive               dd 0
fat_mounted             db 0, 0, 0
drv_reg_count           dd 0
drv_type                times 8 db 0
drv_sectors             times 8 dd 0
drv_part_lba            times 8 dd 0
drv_part_idx            times 8 db 0xFF
fmt_base_lba            dd 0
fmt_part_req            dd 0xFFFFFFFF
fdisk_drive             dd 0
fdisk_slot              dd 0
fdisk_type              db 0
fdisk_start             dd 0
fdisk_count             dd 0
fdisk_has_mbr           db 0
inst_dst                dd 0
inst_src                dd 0
inst_end_lba            dd 0
drv_ata_base            times 8 dw 0
drv_ata_dev             times 8 db 0
drv_ahci_port           times 8 db 0
drv_ahci_mmio           times 8 dd 0
drv_ahci_mem            times 8 dd 0

io_lba                  dd 0
io_buf                  dd 0
io_base                 dd 0
io_dev                  db 0, 0, 0, 0
insp_part_lba           dd 0
insp_sectors            dd 0

drv_has_fat32           dd 0
drv_fs_type             dd 0
drv_label               times 16 db 0

fmt_drive               dd 0
fmt_total_sec           dd 0
fmt_spc                 dd 0
fmt_reserved            dd 0
fmt_num_fats            dd 0
fmt_fat_sz              dd 0
fmt_root_cl             dd 0

; Current working directory / FAT state
cur_path        times 256 db 0
cur_dir_cluster dd 0
path_depth      dd 0
path_stack      times 32*11 db 0

; FAT32 BPB values
bs_sectors_per_cluster  dd 0
bs_reserved             dd 0
bs_num_fats             dd 0
bs_fat_size             dd 0
bs_total_sectors        dd 0
bs_root_cluster         dd 0
fat_start               dd 0
data_start              dd 0
fat_entries_lba         dd 0
max_cluster             dd 0
cluster_size            dd 0
next_free               dd 2

; Generic find/parse results
fat_entry_off           dd 0
fat_sec_index           dd 0
fat_new_value           dd 0
df_cluster              dd 0
df_out                  dd 0
df_name                 dd 0

rp_cluster              dd 0
rp_depth                dd 0
rp_stack                dd 0
rp_cursor               dd 0
sp_parent               dd 0
sp_name                 dd 0
ld_cluster              dd 0
cat_last_nl             db 0

rtc_sec                 db 0
rtc_min                 db 0
rtc_hour                db 0
rtc_day                 db 0
rtc_month               db 0
rtc_year                dw 0
rtc_century             db 0

; write support state
da_cluster              dd 0
da_new                  dd 0
slot_lba                dd 0
slot_off                dd 0
dos_time                dw 0
dos_date                dw 0
fe_name                 dd 0
fe_attr                 dd 0
fe_cluster              dd 0
fe_size                 dd 0
new_entry               times 32 db 0
ue_lba                  dd 0
ue_off                  dd 0
ue_src                  dd 0
ucs_lba                 dd 0
ucs_off                 dd 0
ucs_cluster             dd 0
ucs_size                dd 0
ae_parent               dd 0
ae_name                 dd 0
ae_attr                 dd 0
ae_cluster              dd 0
ae_size                 dd 0
ae_lba                  dd 0
ae_off                  dd 0
fo_parent               dd 0
fo_name                 dd 0
fo_append               dd 0
fw_active               db 0
fw_dir_lba              dd 0
fw_dir_off              dd 0
fw_first                dd 0
fw_cur                  dd 0
fw_bytes                dd 0
fw_len                  dd 0
fw_src                  dd 0
fw_n                    dd 0
fw_new                  dd 0
fw_lba                  dd 0
fw_offsec               dd 0
die_cluster             dd 0
anc_target              dd 0
rf_cluster              dd 0
rf_size                 dd 0
rf_dest                 dd 0
rf_copied               dd 0
write_append            dd 0
write_len               dd 0
new_dir_cluster         dd 0
dot_lba                 dd 0
rmd_target              dd 0
rmd_lba                 dd 0
rmd_off                 dd 0
cp_size                 dd 0
old_name83              times 11 db 0

init_sp_enabled dd 1

; .sph program state
prog_file_size          dd 0
prog_entry              dd 0
prog_load_base          dd PROG_LOAD
prog_exec_esp           dd PROG_STACK_TOP
prog_kernel_esp         dd 0
prog_active             dd 0
api_fn                  dd 0
api_a                   dd 0
api_b                   dd 0
api_c                   dd 0
api_len                 dd 0
shell_cap_ptr           dd 0
shell_cap_len           dd 0
shell_cap_max           dd 0
shell_no_auto           db 0
ad_index                dd 0
ad_buf                  dd 0
ad_cluster              dd 0
ad_result               dd 0
ar_name                 dd 0
ar_buf                  dd 0
ar_max                  dd 0
ar_result               dd 0
aw_buf                  dd 0
aw_len                  dd 0
aw_result               dd 0
sleep_target            dd 0
sleep_last              dd 0

; PS/2 / USB mouse state
mouse_present           db 0
mouse_pkt_n             db 0
mouse_buttons           db 0
mouse_pkt               times 3 db 0
align 4
mouse_x                 dd 160
mouse_y                 dd 100
mouse_wheel             dd 0
mouse_type              dd 0
mouse_pkt_count         dd 0

dot_name83:
    db '.'
    times 10 db ' '

align 8
idt_table       times 256*8 db 0
idt_desc        dw 256*8-1
                dd idt_table
isr_table:
    dd isr0,  isr1,  isr2,  isr3,  isr4,  isr5,  isr6,  isr7
    dd isr8,  isr9,  isr10, isr11, isr12, isr13, isr14, isr15
    dd isr16, isr17, isr18, isr19, isr20, isr21, isr22, isr23
    dd isr24, isr25, isr26, isr27, isr28, isr29, isr30, isr31

kbd_map:
    db 0,27,'1','2','3','4','5','6','7','8','9','0','-','=',8,9
    db 'q','w','e','r','t','y','u','i','o','p','[',']',10,0,'a','s'
    db 'd','f','g','h','j','k','l',';',39,'`',0,92,'z','x','c','v'
    db 'b','n','m',',','.','/',0,'*',0,' ',0,0,0,0,0,0
    db 0,0,0,0,0,0,0,'7','8','9','-','4','5','6','+','1'
    db '2','3','0','.',0,0,0,0,0,0,0,0,0,0,0,0
    db 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
    db 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0

kbd_map_shift:
    db 0,27,'!','@','#','$','%','^','&','*','(',')','_','+',8,9
    db 'Q','W','E','R','T','Y','U','I','O','P','{','}',10,0,'A','S'
    db 'D','F','G','H','J','K','L',':','"','~',0,92,'Z','X','C','V'
    db 'B','N','M','<','>','?',0,'*',0,' ',0,0,0,0,0,0
    db 0,0,0,0,0,0,0,'7','8','9','-','4','5','6','+','1'
    db '2','3','0','.',0,0,0,0,0,0,0,0,0,0,0,0
    db 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
    db 0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0

command_table:
    dd cmd_help_name, cmd_help
    dd cmd_ver_name, cmd_ver
    dd cmd_echo_name, cmd_echo
    dd cmd_cls_name, cmd_cls
    dd cmd_res_name, cmd_res
    dd cmd_pwd_name, cmd_pwd
    dd cmd_cd_name, cmd_cd
    dd cmd_ls_name, cmd_ls
    dd cmd_dir_name, cmd_ls
    dd cmd_cat_name, cmd_cat
    dd cmd_type_name, cmd_cat
    dd cmd_write_name, cmd_write
    dd cmd_append_name, cmd_append
    dd cmd_touch_name, cmd_touch
    dd cmd_mkdir_name, cmd_mkdir
    dd cmd_md_name, cmd_mkdir
    dd cmd_rmdir_name, cmd_rmdir
    dd cmd_rd_name, cmd_rmdir
    dd cmd_del_name, cmd_del
    dd cmd_rm_name, cmd_del
    dd cmd_ren_name, cmd_ren
    dd cmd_rename_name, cmd_ren
    dd cmd_cp_name, cmd_copy_path
    dd cmd_copy_name, cmd_copy_path
    dd cmd_move_name, cmd_move_path
    dd cmd_mv_name, cmd_move_path
    dd cmd_run_name, cmd_run
    dd cmd_exec_name, cmd_run
    dd cmd_sync_name, cmd_sync
    dd cmd_free_name, cmd_free
    dd cmd_df_name, cmd_free
    dd cmd_disk_name, cmd_disk
    dd cmd_disks_name, cmd_disks
    dd cmd_pci_name, cmd_pci
    dd cmd_drive_name, cmd_drive
    dd cmd_format32_name, cmd_format32
    dd cmd_fdisk_name, cmd_fdisk
    dd cmd_install_name, cmd_installboot
    dd cmd_installboot_name, cmd_installboot
    dd cmd_unpack_basefs_name, cmd_unpack_basefs
    dd cmd_date_name, cmd_date
    dd cmd_time_name, cmd_time
    dd cmd_reboot_name, cmd_reboot
    dd cmd_halt_name, cmd_halt
    dd cmd_dmesg_name, cmd_dmesg
    dd cmd_bootlog_name, cmd_bootlog
    dd cmd_mem_name, cmd_mem
    dd cmd_uname_name, cmd_uname
    dd cmd_hostname_name, cmd_hostname
    dd cmd_uptime_name, cmd_uptime
    dd cmd_lsdev_name, cmd_lsdev
    dd cmd_stat_name, cmd_stat
    dd cmd_head_name, cmd_head
    dd cmd_tail_name, cmd_tail
    dd cmd_wc_name, cmd_wc
    dd cmd_hexdump_name, cmd_hexdump
    dd cmd_hd_name, cmd_hexdump
    dd cmd_sec_name, cmd_sec
    dd cmd_fsck_name, cmd_fsck
    dd cmd_poweroff_name, cmd_poweroff
    dd cmd_shutdown_name, cmd_poweroff
    dd cmd_whoami_name, cmd_whoami
    dd cmd_id_name, cmd_id
    dd cmd_su_name, cmd_su
    dd cmd_logout_name, cmd_logout
    dd cmd_pulsar_name, cmd_edit
    dd cmd_edit_name, cmd_edit
    dd cmd_sp_name, cmd_sp
    dd cmd_kupdate_name, cmd_kupdate
    dd 0

cmd_help_name:     db 'HELP', 0
cmd_ver_name:      db 'VER', 0
cmd_echo_name:     db 'ECHO', 0
cmd_cls_name:      db 'CLS', 0
cmd_res_name:      db 'RES', 0
cmd_pwd_name:      db 'PWD', 0
cmd_cd_name:       db 'CD', 0
cmd_ls_name:       db 'LS', 0
cmd_dir_name:      db 'DIR', 0
cmd_cat_name:      db 'CAT', 0
cmd_type_name:     db 'TYPE', 0
cmd_write_name:    db 'WRITE', 0
cmd_append_name:   db 'APPEND', 0
cmd_touch_name:    db 'TOUCH', 0
cmd_mkdir_name:    db 'MKDIR', 0
cmd_md_name:       db 'MD', 0
cmd_rmdir_name:    db 'RMDIR', 0
cmd_rd_name:       db 'RD', 0
cmd_del_name:      db 'DEL', 0
cmd_rm_name:       db 'RM', 0
cmd_ren_name:      db 'REN', 0
cmd_rename_name:   db 'RENAME', 0
cmd_cp_name:       db 'CP', 0
cmd_copy_name:     db 'COPY', 0
cmd_move_name:     db 'MOVE', 0
cmd_mv_name:       db 'MV', 0
cmd_run_name:      db 'RUN', 0
cmd_exec_name:     db 'EXEC', 0
cmd_sync_name:     db 'SYNC', 0
cmd_free_name:     db 'FREE', 0
cmd_df_name:       db 'DF', 0
cmd_disk_name:     db 'DISK', 0
cmd_disks_name:    db 'DISKS', 0
cmd_pci_name:      db 'PCI', 0
cmd_drive_name:    db 'DRIVE', 0
cmd_format32_name: db 'FORMAT32', 0
cmd_fdisk_name:    db 'FDISK', 0
cmd_install_name:     db 'INSTALL', 0
cmd_installboot_name: db 'INSTALLBOOT', 0
cmd_kupdate_name: db 'KUPDATE', 0
cmd_unpack_basefs_name: db 'UNPACK-BASEFS', 0
cmd_date_name:     db 'DATE', 0
cmd_time_name:     db 'TIME', 0
cmd_reboot_name:   db 'REBOOT', 0
cmd_halt_name:     db 'HALT', 0
cmd_dmesg_name:    db 'DMESG', 0
cmd_bootlog_name:  db 'BOOTLOG', 0
cmd_mem_name:      db 'MEM', 0
cmd_uname_name:    db 'UNAME', 0
cmd_hostname_name: db 'HOSTNAME', 0
cmd_uptime_name:   db 'UPTIME', 0
cmd_lsdev_name:    db 'LSDEV', 0
cmd_stat_name:     db 'STAT', 0
cmd_head_name:     db 'HEAD', 0
cmd_tail_name:     db 'TAIL', 0
cmd_wc_name:       db 'WC', 0
cmd_hexdump_name:  db 'HEXDUMP', 0
cmd_hd_name:       db 'HD', 0
cmd_sec_name:      db 'SEC', 0
cmd_fsck_name:     db 'FSCK', 0
cmd_poweroff_name: db 'POWEROFF', 0
cmd_shutdown_name: db 'SHUTDOWN', 0
cmd_whoami_name:   db 'WHOAMI', 0
cmd_id_name:       db 'ID', 0
cmd_su_name:       db 'SU', 0
cmd_logout_name:   db 'LOGOUT', 0
cmd_pulsar_name:   db 'PULSAR', 0
cmd_edit_name:     db 'EDIT', 0
cmd_sp_name:       db 'SP', 0


; --- ANSI Escape Parser State (added for Linux-style console colors) ---
ansi_state:     db 0
ansi_val:       db 0
ansi_bold:      db 0
ansi_has_val:   db 0
