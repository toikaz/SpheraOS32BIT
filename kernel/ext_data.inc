; SPDX-License-Identifier: Proprietary
; kernel/ext_data.inc - Extension module static data & buffers

; =============================================================================
;  Data for the extension module
; =============================================================================
empty_str       db 0

tag_info        db 'INFO', 0
tag_warn        db 'WARN', 0
tag_err         db 'ERR', 0
tag_kern        db 'KERN', 0
tag_pci         db 'PCI', 0
tag_disk        db 'DISK', 0
tag_fat32       db 'FAT32', 0
tag_auth        db 'AUTH', 0

msg_log_boot        db 'SpheraOS/32 kernel boot', 0
msg_log_ctrl        db 'storage controllers=', 0
msg_log_sectors     db 'sectors=', 0
msg_log_fat_mount   db 'FAT32 volume mounted', 0
msg_log_empty       db '(kernel log is empty)', 10, 0
msg_bootlog_title   db 'Kernel boot log (/TMP/BOOT.LOG):', 10, 0
msg_bootlog_hdr     db 'SpheraOS/32 boot log', 10, 0
msg_log_login       db 'login: ', 0
msg_log_logout      db 'logout: ', 0
msg_sph_start       db '.sph program start', 0
msg_sph_exit        db '.sph program exit', 0
msg_edit_start      db '.sph editor start', 0
msg_edit_exit       db '.sph editor exit', 0

str_ata_short       db 'ATA', 0
str_ahci_short      db 'AHCI', 0
str_usb_short       db 'USB', 0

default_user        db 'root', 0
default_pass        db 'root', 0
default_host        db 'sphera32', 0
role_admin_str      db 'admin', 0
sys_name_str        db 'SYS', 0
host_key            db 'HOSTNAME=', 0
opt_dash_a          db '-a', 0

sys_path            db '/SYS', 0
tmp_path            db '/TMP', 0
users_path          db '/SYS/USERS.CFG', 0
sys_cfg_path        db '/SYS/SYSTEM.CFG', 0
users_name83        db 'USERS   CFG', 0
boot_name83         db 'BOOT    LOG', 0
default_users_cfg   db 'root:root:admin::', 13, 10, 0
sph_dir_prefix      db '/SPH/', 0
sph_suffix          db '.SPH', 0

msg_login_prompt    db 'Login: ', 0
msg_password_prompt db 'Password: ', 0
msg_login_incorrect db 'Login incorrect.', 10, 0
msg_login_ok        db 'Logged in.', 10, 0
msg_default_root    db 'No USERS.CFG, defaulting to root.', 10, 0
msg_permission_denied db 'Permission denied.', 10, 0

msg_mem_hdr         db 'Memory map:', 10, 0
msg_mem_kernel      db '  kernel image : ', 0
msg_mem_prog        db '  program load : ', 0
msg_mem_pstack      db '  program stack: ', 0
msg_mem_klog        db '  kernel log   : ', 0
msg_mem_file        db '  file buffer  : ', 0
msg_mem_edit        db '  edit buffer  : ', 0
msg_mem_ahci        db '  AHCI/USB pool: ', 0

msg_uname           db 'SpheraOS/32', 10, 0
msg_uname_a         db 'SpheraOS/32 sphera32 0.3 i386', 10, 0

msg_uptime          db 'up ', 0
msg_d               db 'd ', 0
msg_h               db 'h ', 0
msg_m               db 'm ', 0
msg_s               db 's', 10, 0

msg_lsdev_hdr       db 'Devices:', 10, 0
msg_lsdev_sec       db ' sectors=', 0
msg_lsdev_kbd       db '  input: PS/2 keyboard', 10, 0
msg_mouse_ps2       db '  mouse: PS/2', 10, 0
msg_mouse_usb       db '  mouse: USB HID', 10, 0
msg_mouse_none      db '  mouse: none', 10, 0

msg_stat_name       db 'Name      : ', 0
msg_stat_size       db 'Size      : ', 0
msg_stat_cluster    db 'Cluster   : ', 0
msg_stat_attr       db 'Attribute : 0x', 0
msg_stat_dir        db '(directory)', 10, 0

msg_hex_pad         db '   ', 0
msg_wc_lines        db '', 0

msg_usage_stat      db 'Usage: STAT file', 10, 0
msg_usage_head      db 'Usage: HEAD file [lines]', 10, 0
msg_usage_tail      db 'Usage: TAIL file [lines]', 10, 0
msg_usage_wc        db 'Usage: WC file', 10, 0
msg_usage_hexdump   db 'Usage: HEXDUMP file', 10, 0
msg_usage_sec       db 'Usage: SEC lba', 10, 0
msg_usage_edit      db 'Usage: EDIT file', 10, 0

msg_sec_hdr         db 'Sector ', 0
msg_sec_drive       db ' drive ', 0

msg_fsck_ok         db 'FSCK: basic FAT32 checks passed.', 10, 0
msg_fsck_badfat     db 'FSCK: FAT boot entries look invalid.', 10, 0
msg_fsck_bad        db 'FSCK: boot sector or root cluster is invalid.', 10, 0

msg_id_user         db 'user=', 0
msg_id_role         db ' role=', 0
msg_role_admin      db 'admin', 10, 0
msg_role_user       db 'user', 10, 0
msg_id_run          db '  run=', 0
msg_id_hide         db '  hide=', 0

msg_edit_keys       db '^S Save  ^Q Quit', 0
msg_edit_saved      db 'SAVED', 0
msg_edit_saveerr    db 'SAVE ERROR', 0
msg_edit_nofs       db 'NO FILESYSTEM', 0
msg_edit_unsaved    db 'UNSAVED Y=save N=quit', 0
msg_edit_done       db 'Editor closed.', 10, 0

; ---- runtime state ----
klog_len            dd 0
boot_sec            dd 0
cur_is_admin        dd 1
cur_user            times 32 db 0
cur_run_globs       times 256 db 0
cur_hide_globs      times 256 db 0
sys_dir_cluster     dd 0
tmp_dir_cluster     dd 0
users_present       dd 0
users_size          dd 0
host_name           times 64 db 0

dm_tag              dd 0
dm_msg              dd 0
au_user             dd 0
au_pass             dd 0
auth_fields         times 5 dd 0
auth_line           times 256 db 0
auth_user_in        times 64 db 0
auth_pass_in        times 64 db 0
auth_msg            times 128 db 0
al_prefix           dd 0
al_name             dd 0
arf_dest            dd 0
arf_max             dd 0
arf_result          dd 0

gl_name             dd 0
gl_list             dd 0
glob_buf            times 64 db 0
perm_name_buf       times 16 db 0

file_size           dd 0
file_real_size      dd 0
line_n              dd 0
head_last           db 0
hd_ptr              dd 0
hd_len              dd 0
sec_lba             dd 0

up_sec              dd 0
up_days             dd 0
up_hours            dd 0
up_mins             dd 0
up_secs             dd 0

prog_argc           dd 0
sph_arg_base        dd 0
prog_argv           times 10 dd 0
prog_argbuf         times 256 db 0
prog_cmdline        times 256 db 0

esp_path            dd 0
auto_path           times 64 db 0
auto_name           times 16 db 0

edit_len            dd 0
edit_pos            dd 0
edit_top            dd 0
edit_dirty          db 0
edit_msg            db 0
edit_crow           dd 0
edit_ccol           dd 0
edit_parent         dd 0
edit_name83         times 12 db 0
edit_name           times 64 db 0
edit_char           db 0

