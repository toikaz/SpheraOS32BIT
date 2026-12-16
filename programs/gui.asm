; =============================================================================
;  SpheraOS/32 Sphera 95 Desktop Shell  -  programs/gui.asm
; =============================================================================
[BITS 32]
[ORG 0x100000]

%include "sdk.inc"

SPH_HEADER

SCR_W           equ 1024
SCR_H           equ 768
TASKBAR_H       equ 14
DESKTOP_H       equ SCR_H - TASKBAR_H
TITLE_H         equ 11
BORDER_W        equ 2
CHAR_W          equ 6
ROW_H           equ 12

MAX_WIN         equ 8
WIN_SIZE        equ 44
W_TYPE          equ 0
W_X             equ 4
W_Y             equ 8
W_W             equ 12
W_H             equ 16
W_FLAGS         equ 20          ; bit 0 = maximized
W_SX            equ 24
W_SY            equ 28
W_SW            equ 32
W_SH            equ 36
W_APP           equ 40          ; .APP slot index (-1 = none)

T_NONE          equ 0
T_FILES         equ 1
T_CLOCK         equ 2
T_NOTES         equ 3
T_SETUP         equ 4
T_PAINT         equ 5
T_TERM          equ 6
T_APP           equ 7

APP_MAX_SIZE    equ 0x40000000  ; 1 GiB max .app image
WALL_BUF        equ 0xD00000    ; 1024x768 custom wallpaper buffer (768 KiB)
WALL_FILE_BUF   equ 0xE00000    ; raw .BMP file buffer (up to 1 MiB)
MAX_DOCK        equ 8
APP_FN_INIT     equ 0
APP_FN_KEY      equ 1
APP_FN_DRAW     equ 2

; Multiple .APP instances: every running app owns one slot with its own
; code image and 320x200 back buffer, allocated in high memory above the
; 1024x768 shell back buffer.
MAX_APP         equ 6
APP_SLOT_BASE   equ 0x02000000  ; 32 MiB: slot backbufs & metadata
APP_SLOT_STRIDE equ 0x11000     ; 64 KiB backbuf + metadata per slot
APP_HEAP_BASE   equ 0x18000000  ; 160 MiB: dynamic .app code/data heap (above kernel)
AS_BACK         equ 0x00000     ; 320*200 = 0xFA00 bytes
AS_SIZE         equ 0x10000     ; dword: image size (0 = free slot)
AS_W            equ 0x10004     ; dword: last draw width
AS_H            equ 0x10008     ; dword: last draw height
AS_CODE         equ 0x1000C     ; dword: pointer to loaded .app image in heap
AS_TITLE        equ 0x10010     ; 16-byte window title

MAX_ENT         equ 64
ENT_SIZE        equ 16
NOTES_MAX       equ 16384
PAINT_MAX_W     equ 320
PAINT_MAX_H     equ 200
PAINT_DEF_W     equ 128
PAINT_DEF_H     equ 84

TERM_MAX_COLS   equ 176
TERM_MAX_ROWS   equ 96
TERM_LINES      equ 128
TERM_MIN_COLS   equ 20
TERM_MIN_ROWS   equ 4
TERM_IN_MAX     equ 64
TERM_HIST_MAX   equ 8
CAT_BUF_MAX     equ 256

C_BLACK         equ 0
C_NAVY          equ 1
C_GREEN         equ 2
C_TEAL          equ 3
C_MAROON        equ 4
C_PURPLE        equ 5
C_OLIVE         equ 6
C_SILVER        equ 7
C_GRAY          equ 8
C_BLUE          equ 9
C_LGREEN        equ 10
C_LCYAN         equ 11
C_RED           equ 12
C_MAGENTA       equ 13
C_YELLOW        equ 14
C_WHITE         equ 15

; =============================================================================
;  Точка входа и главный цикл
; =============================================================================
sph_entry:
    cld
    call boot_prompt_init
.boot_loop:
    call poll_boot_choice
    cmp dword [boot_done], 0
    jne .start_desktop
    cmp dword [dirty], 0
    je .boot_sleep
    call draw_boot_screen
    mov dword [dirty], 0
.boot_sleep:
    mov ebx, 4
    SPH_CALL API_SLEEP
    jmp .boot_loop

.start_desktop:
    call gui_init
.main:
    call drain_keys
    cmp dword [mouse_enabled], 0
    je .no_mouse
    call poll_mouse
.no_mouse:
    call animate_clock
    call animate_active_app
    cmp dword [dirty], 0
    je .idle
    call redraw
    mov dword [dirty], 0
.idle:
    mov ebx, 4
    SPH_CALL API_SLEEP
    jmp .main

; -----------------------------------------------------------------------------
; Экран выбора PS/2 мыши при запуске
; -----------------------------------------------------------------------------
boot_prompt_init:
    pushad
    mov ebx, 2
    SPH_CALL API_VIDEO
    test eax, eax
    jnz .got_fb
    mov eax, 0xA0000
.got_fb:
    mov [fb_addr], eax
    call load_theme_cfg
    call load_winpos_cfg
    call palette_set
    mov dword [clip_l], 0
    mov dword [clip_t], 0
    mov dword [clip_r], SCR_W
    mov dword [clip_b], SCR_H
    mov dword [boot_done], 0
    mov dword [boot_sel], 0
    mov dword [dirty], 1
    popad
    ret

poll_boot_choice:
    pushad
.kloop:
    SPH_CALL API_KEY
    cmp eax, -1
    je .done
    test eax, eax
    jz .kloop

    cmp eax, '1'
    je .pick_ps2
    cmp eax, '2'
    je .pick_usb
    cmp eax, '3'
    je .pick_no
    cmp eax, 0x148
    je .prev_opt
    cmp eax, 0x150
    je .next_opt
    cmp eax, 9
    je .next_opt
    cmp eax, 13
    je .confirm
    cmp eax, 10
    je .confirm
    cmp eax, 27
    je .exit_console
    jmp .kloop

.prev_opt:
    mov eax, [boot_sel]
    test eax, eax
    jnz .prev_dec
    mov eax, 3
.prev_dec:
    dec eax
    mov [boot_sel], eax
    mov dword [dirty], 1
    jmp .kloop

.next_opt:
    mov eax, [boot_sel]
    inc eax
    cmp eax, 3
    jb .next_set
    xor eax, eax
.next_set:
    mov [boot_sel], eax
    mov dword [dirty], 1
    jmp .kloop

.confirm:
    cmp dword [boot_sel], 0
    je .pick_ps2
    cmp dword [boot_sel], 1
    je .pick_usb
    jmp .pick_no

.pick_ps2:
    mov dword [mouse_mode], 1
    mov dword [mouse_enabled], 1
    mov dword [mouse_x], SCR_W / 2
    mov dword [mouse_y], SCR_H / 2
    mov dword [prev_btn], 0
    mov dword [dragging_win], -1
    mov eax, [resizing_win]
    cmp eax, -1
    je .no_save_term_sz
    call win_ptr
    cmp dword [edi+W_TYPE], T_TERM
    jne .no_save_term_sz
    call save_term_size_from_edi
.no_save_term_sz:
    mov dword [resizing_win], -1
    mov dword [boot_done], 1
    jmp .done

.pick_usb:
    call usb_mouse_init
    jc .pick_no
    mov dword [mouse_mode], 2
    mov dword [mouse_enabled], 1
    mov dword [mouse_x], SCR_W / 2
    mov dword [mouse_y], SCR_H / 2
    mov dword [usb_mx], SCR_W / 2
    mov dword [usb_my], SCR_H / 2
    mov dword [usb_last_pkt], 0
    mov dword [prev_btn], 0
    mov dword [dragging_win], -1
    mov dword [resizing_win], -1
    mov dword [boot_done], 1
    jmp .done

.pick_no:
    mov dword [mouse_mode], 0
    mov dword [mouse_enabled], 0
    mov dword [dragging_win], -1
    mov dword [resizing_win], -1
    mov dword [boot_done], 1
    jmp .done

.exit_console:
    call gui_exit

.done:
    popad
    ret

draw_boot_screen:
    pushad
    xor eax, eax
    xor ebx, ebx
    mov ecx, SCR_W
    mov edx, SCR_H
    mov esi, C_TEAL
    call fill_rect

    mov eax, 386
    mov ebx, 317
    mov ecx, 252
    mov edx, 134
    mov esi, C_SILVER
    call fill_rect
    mov eax, 386
    mov ebx, 317
    mov ecx, 252
    mov edx, 134
    call draw_bevel_raised

    mov eax, 389
    mov ebx, 320
    mov ecx, 246
    mov edx, 11
    mov esi, C_BLUE
    call fill_rect
    mov eax, 392
    mov ebx, 322
    mov esi, str_boot_title
    mov edx, C_WHITE
    call draw_string

    mov eax, 396
    mov ebx, 339
    mov esi, str_boot_q1
    mov edx, C_BLACK
    call draw_string
    mov eax, 396
    mov ebx, 349
    mov esi, str_boot_q2
    mov edx, C_BLACK
    call draw_string

    mov eax, 396
    mov ebx, 365
    mov ecx, 232
    mov edx, 14
    mov esi, C_BLUE
    cmp dword [boot_sel], 0
    je .opt1_hi
    mov esi, C_SILVER
.opt1_hi:
    call fill_rect
    mov eax, 400
    mov ebx, 368
    mov esi, str_opt_yes
    mov edx, C_WHITE
    cmp dword [boot_sel], 0
    je .opt1_txt
    mov edx, C_BLACK
.opt1_txt:
    call draw_string

    mov eax, 396
    mov ebx, 382
    mov ecx, 232
    mov edx, 14
    mov esi, C_BLUE
    cmp dword [boot_sel], 1
    je .opt2_hi
    mov esi, C_SILVER
.opt2_hi:
    call fill_rect
    mov eax, 400
    mov ebx, 385
    mov esi, str_opt_usb
    mov edx, C_WHITE
    cmp dword [boot_sel], 1
    je .opt2_txt
    mov edx, C_BLACK
.opt2_txt:
    call draw_string

    mov eax, 396
    mov ebx, 399
    mov ecx, 232
    mov edx, 14
    mov esi, C_BLUE
    cmp dword [boot_sel], 2
    je .opt3_hi
    mov esi, C_SILVER
.opt3_hi:
    call fill_rect
    mov eax, 400
    mov ebx, 402
    mov esi, str_opt_no
    mov edx, C_WHITE
    cmp dword [boot_sel], 2
    je .opt3_txt
    mov edx, C_BLACK
.opt3_txt:
    call draw_string

    mov eax, 396
    mov ebx, 423
    mov esi, str_boot_hint
    mov edx, C_GRAY
    call draw_string

    mov esi, backbuf
    mov edi, [fb_addr]
    mov ecx, (SCR_W*SCR_H)/4
    cld
    rep movsd
    popad
    ret

; -----------------------------------------------------------------------------
; Инициализация рабочего стола
; -----------------------------------------------------------------------------
gui_init:
    pushad
    mov dword [clip_l], 0
    mov dword [clip_t], 0
    mov dword [clip_r], SCR_W
    mov dword [clip_b], SCR_H

    mov dword [nwin], 0
    mov dword [start_open], 0
    mov dword [start_sel], 0
    mov dword [dirty], 1
    mov dword [clock_div], 0
    mov dword [last_sec], -1
    mov dword [ctrl_held], 0

    mov dword [notes_loaded], 0
    mov dword [notes_len], 0
    mov dword [notes_cur], 0
    mov dword [notes_scroll], 0
    mov dword [notes_xoff], 0
    mov dword [notes_modified], 0

    mov esi, notes_path
    mov edi, notes_cur_file
.cp_init_name:
    lodsb
    stosb
    test al, al
    jnz .cp_init_name

    mov dword [files_nent], 0
    mov dword [files_sel], 0
    mov dword [files_scroll], 0
    mov dword [raw_dir_idx], 0

    ; Initialise the terminal path before term_init prints its first prompt.
    mov byte [path], '/'
    mov byte [path+1], 0

    call paint_init
    call term_init
    call desktop_load_shortcuts
    call load_wall_cfg
    call load_dock_cfg
    call load_term_cfg

    mov ebx, root_path
    SPH_CALL API_CHDIR

    call load_autostart_cfg
    test dword [autostart_mask], 2    ; Clock
    jz .as_no_clock
    mov eax, T_CLOCK
    call show_window
.as_no_clock:
    test dword [autostart_mask], 1    ; Files
    jz .as_no_files
    mov eax, T_FILES
    call show_window
.as_no_files:
    test dword [autostart_mask], 4    ; Pad
    jz .as_no_notes
    mov eax, T_NOTES
    call show_window
.as_no_notes:
    test dword [autostart_mask], 8    ; Paint
    jz .as_no_paint
    mov eax, T_PAINT
    call show_window
.as_no_paint:
    test dword [autostart_mask], 16   ; Term
    jz .as_no_term
    mov eax, T_TERM
    call show_window
.as_no_term:
    test dword [autostart_mask], 32   ; Control
    jz .as_no_setup
    mov eax, T_SETUP
    call show_window
.as_no_setup:

    call update_clock
    mov dword [dirty], 1
    popad
    ret

; -----------------------------------------------------------------------------
; Опрос PS/2 мыши
; -----------------------------------------------------------------------------
poll_mouse:
    pushad
    cmp dword [mouse_mode], 2
    je .poll_usb

    SPH_CALL API_MOUSE
    cmp eax, -1
    je .done
    test eax, 0x00010000
    jz .done

    mov ecx, eax
    and ecx, 7
    mov [m_tmp_btn], ecx

    SPH_CALL API_MOUSEPOS
    mov edx, eax
    and edx, 0xFFFF
    shr eax, 16
    and eax, 0xFFFF
    jmp .mx_lo

.poll_usb:
    call usb_mouse_poll
    mov eax, [usb_pkt_count]
    cmp eax, [usb_last_pkt]
    je .done
    mov [usb_last_pkt], eax
    mov ecx, [usb_mbtn]
    and ecx, 7
    mov [m_tmp_btn], ecx
    mov edx, [usb_mx]
    mov eax, [usb_my]

    cmp edx, 0
    jge .mx_lo
    xor edx, edx
.mx_lo:
    cmp edx, SCR_W - 1
    jle .mx_hi
    mov edx, SCR_W - 1
.mx_hi:
    cmp eax, 0
    jge .my_lo
    xor eax, eax
.my_lo:
    cmp eax, SCR_H - 1
    jle .my_hi
    mov eax, SCR_H - 1
.my_hi:

    cmp edx, [mouse_x]
    jne .m_moved
    cmp eax, [mouse_y]
    jne .m_moved
    jmp .check_btn

.m_moved:
    mov [mouse_x], edx
    mov [mouse_y], eax
    mov dword [dirty], 1

    cmp dword [resizing_win], -1
    je .check_drag
    push eax
    mov eax, [resizing_win]
    call win_ptr
    test dword [edi+W_FLAGS], 1
    jnz .pop_check_btn
    ; width = mouse_x - win_x + resize_off_x
    mov eax, [mouse_x]
    sub eax, [edi+W_X]
    add eax, [resize_off_x]
    cmp eax, 120
    jge .rw_min
    mov eax, 120
.rw_min:
    mov ecx, SCR_W
    sub ecx, [edi+W_X]
    cmp eax, ecx
    jle .rw_max
    mov eax, ecx
.rw_max:
    mov [edi+W_W], eax

    pop ebx
    sub ebx, [edi+W_Y]
    add ebx, [resize_off_y]
    cmp ebx, 60
    jge .rh_min
    mov ebx, 60
.rh_min:
    mov ecx, DESKTOP_H
    sub ecx, [edi+W_Y]
    cmp ebx, ecx
    jle .rh_max
    mov ebx, ecx
.rh_max:
    mov [edi+W_H], ebx
    mov dword [dirty], 1
    jmp .check_btn

.check_drag:
    cmp dword [dragging_win], -1
    je .check_paint_drag
    push eax
    mov eax, [dragging_win]
    call win_ptr
    test dword [edi+W_FLAGS], 1
    jnz .pop_check_btn
    mov eax, [mouse_x]
    sub eax, [drag_off_x]
    cmp eax, 0
    jge .dx_ok
    xor eax, eax
.dx_ok:
    mov ecx, SCR_W
    sub ecx, [edi+W_W]
    cmp eax, ecx
    jle .dx_hi
    mov eax, ecx
.dx_hi:
    mov [edi+W_X], eax

    pop ebx
    sub ebx, [drag_off_y]
    xor ecx, ecx
    cmp dword [theme_idx], 8
    jne .dy_min_chk
    mov ecx, TASKBAR_H
.dy_min_chk:
    cmp ebx, ecx
    jge .dy_ok
    mov ebx, ecx
.dy_ok:
    mov ecx, DESKTOP_H
    sub ecx, [edi+W_H]
    cmp ebx, ecx
    jle .dy_hi
    mov ebx, ecx
.dy_hi:
    mov [edi+W_Y], ebx
    mov dword [dirty], 1
    jmp .check_btn

.pop_check_btn:
    pop eax
    jmp .check_btn

.check_paint_drag:
    cmp dword [dragging_icon], -1
    je .check_paint_only
    mov eax, [mouse_x]
    sub eax, [icon_drag_sx]
    jns .id_ax
    neg eax
.id_ax:
    cmp eax, 3
    jg .id_moving
    mov eax, [mouse_y]
    sub eax, [icon_drag_sy]
    jns .id_ay
    neg eax
.id_ay:
    cmp eax, 3
    jle .check_btn
.id_moving:
    mov dword [icon_drag_moved], 1
    mov ecx, [dragging_icon]
    mov eax, [mouse_x]
    sub eax, [icon_drag_ox]
    cmp eax, 0
    jge .idx_min
    xor eax, eax
.idx_min:
    cmp eax, SCR_W - 36
    jle .idx_max
    mov eax, SCR_W - 36
.idx_max:
    mov [icon_x + ecx*4], eax

    mov eax, [mouse_y]
    sub eax, [icon_drag_oy]
    cmp eax, 0
    jge .idy_min
    xor eax, eax
.idy_min:
    cmp eax, DESKTOP_H - 40
    jle .idy_max
    mov eax, DESKTOP_H - 40
.idy_max:
    mov [icon_y + ecx*4], eax
    mov dword [dirty], 1
    jmp .check_btn

.check_paint_only:
    test dword [m_tmp_btn], 1
    jz .check_btn
    call paint_mouse_draw

.check_btn:
    mov ecx, [m_tmp_btn]
    and ecx, 1
    mov edx, [prev_btn]
    and edx, 1
    mov [prev_btn], ecx

    cmp ecx, edx
    je .done
    test ecx, ecx
    jnz .btn_down

    mov eax, [dragging_win]
    cmp eax, -1
    je .chk_rel_res
    call win_save_rect
    call save_winpos_cfg
.chk_rel_res:
    mov eax, [resizing_win]
    cmp eax, -1
    je .clr_drag_res
    call win_save_rect
    call save_winpos_cfg
.clr_drag_res:
    mov dword [dragging_win], -1
    mov dword [resizing_win], -1
    mov eax, [dragging_icon]
    cmp eax, -1
    je .done
    mov dword [dragging_icon], -1
    cmp dword [icon_drag_moved], 0
    jne .snap_and_save
    cmp dword [icon_move_mode], 0
    jne .done
    call open_icon_by_idx
    mov dword [dirty], 1
    jmp .done
.snap_and_save:
    mov ecx, eax
    call snap_icon_pos
    call save_icon_layout
    mov dword [dirty], 1
    jmp .done

.btn_down:
    call handle_mouse_click
    mov dword [dirty], 1

.done:
    popad
    ret

handle_mouse_click:
    pushad
    mov eax, [mouse_x]
    mov ebx, [mouse_y]

    cmp dword [theme_idx], 8
    je .macos_bars_chk

    cmp ebx, DESKTOP_H
    jl .check_menu_or_desktop

    cmp eax, 2
    jl .m_done
    cmp eax, 48
    jg .m_done
    xor dword [start_open], 1
    mov dword [start_sel], 0
    jmp .m_done

.macos_bars_chk:
    cmp dword [mac_help_open], 0
    je .mac_no_help_clk
    mov dword [mac_help_open], 0
    jmp .m_done
.mac_no_help_clk:
    cmp ebx, TASKBAR_H
    jge .mac_chk_dropdown
    call mac_topbar_click
    jmp .m_done
.mac_chk_dropdown:
    cmp dword [mac_menu_open], 0
    je .macos_dock_chk
    call mac_menu_click
    test eax, eax
    jnz .m_done
    mov dword [mac_menu_open], 0
.macos_dock_chk:
    cmp ebx, SCR_H - 36
    jl .check_menu_or_desktop
    call dock_handle_click
    jmp .m_done

.check_menu_or_desktop:
    cmp dword [start_open], 0
    je .check_windows_top_down

    mov ecx, DESKTOP_H - (START_ITEMS * ROW_H + 4)
    mov edx, DESKTOP_H
    cmp dword [theme_idx], 8
    jne .sm_box_ok
    mov ecx, TASKBAR_H
    mov edx, TASKBAR_H + (START_ITEMS * ROW_H + 4)
.sm_box_ok:
    cmp eax, 2
    jl .close_menu_only
    cmp eax, 110
    jg .close_menu_only
    cmp ebx, ecx
    jl .close_menu_only
    cmp ebx, edx
    jge .close_menu_only

    sub ebx, ecx
    sub ebx, 2
    cmp ebx, 0
    jl .m_done
    mov eax, ebx
    xor edx, edx
    mov ecx, ROW_H
    div ecx
    cmp eax, START_ITEMS
    jae .m_done
    mov [start_sel], eax
    call run_start_selected
    jmp .m_done

.close_menu_only:
    mov dword [start_open], 0

.check_windows_top_down:
    mov ecx, [nwin]
    test ecx, ecx
    jz .check_icons
    dec ecx
.wloop:
    mov eax, ecx
    call win_ptr
    test dword [edi+W_FLAGS], 2
    jnz .wnext_skip
    mov esi, [edi+W_X]
    mov edx, [edi+W_Y]
    push eax
    mov eax, [mouse_x]
    mov ebx, [mouse_y]
    cmp eax, esi
    jl .wnext
    add esi, [edi+W_W]
    cmp eax, esi
    jge .wnext
    cmp ebx, edx
    jl .wnext
    add edx, [edi+W_H]
    cmp ebx, edx
    jge .wnext

    pop eax
    push ecx
    mov eax, ecx
    call bring_front
    pop ecx
    mov eax, [nwin]
    dec eax
    call win_ptr

    mov edx, [edi+W_Y]
    add edx, BORDER_W
    cmp [mouse_y], edx
    jl .check_title_drag
    add edx, TITLE_H
    cmp [mouse_y], edx
    jg .check_title_drag

    ; Red button (close)
    mov esi, [edi+W_X]
    add esi, [edi+W_W]
    sub esi, 13
    cmp [mouse_x], esi
    jl .chk_traffic_yg
    mov eax, [nwin]
    dec eax
    call close_win
    jmp .m_done

.chk_traffic_yg:
    cmp dword [theme_idx], 8
    jne .check_title_drag
    ; Yellow button (minimize)
    mov esi, [edi+W_X]
    add esi, [edi+W_W]
    sub esi, 24
    cmp [mouse_x], esi
    jl .chk_traffic_green
    mov eax, [nwin]
    dec eax
    call minimize_win
    jmp .m_done

.chk_traffic_green:
    ; Green button (zoom / maximize)
    mov esi, [edi+W_X]
    add esi, [edi+W_W]
    sub esi, 35
    cmp [mouse_x], esi
    jl .check_title_drag
    call toggle_max
    jmp .m_done

.check_title_drag:
    ; bottom-right resize grip (12x12)
    mov eax, [edi+W_X]
    add eax, [edi+W_W]
    sub eax, 12
    cmp [mouse_x], eax
    jl .not_resize_corner
    mov edx, [edi+W_Y]
    add edx, [edi+W_H]
    sub edx, 12
    cmp [mouse_y], edx
    jl .not_resize_corner
    ; start resize
    mov eax, [nwin]
    dec eax
    mov [resizing_win], eax
    mov eax, [edi+W_X]
    add eax, [edi+W_W]
    sub eax, [mouse_x]
    mov [resize_off_x], eax
    mov eax, [edi+W_Y]
    add eax, [edi+W_H]
    sub eax, [mouse_y]
    mov [resize_off_y], eax
    jmp .m_done

.not_resize_corner:
    mov edx, [edi+W_Y]
    add edx, BORDER_W + TITLE_H
    cmp [mouse_y], edx
    jg .check_client_click
    mov eax, [nwin]
    dec eax
    mov [dragging_win], eax
    mov eax, [mouse_x]
    sub eax, [edi+W_X]
    mov [drag_off_x], eax
    mov ebx, [mouse_y]
    sub ebx, [edi+W_Y]
    mov [drag_off_y], ebx
    jmp .m_done

.check_client_click:
    cmp dword [edi+W_TYPE], T_PAINT
    je .click_paint
    cmp dword [edi+W_TYPE], T_SETUP
    je .click_setup
    cmp dword [edi+W_TYPE], T_FILES
    je .click_files
    jmp .m_done
.click_files:
    call files_mouse_click
    jmp .m_done
.click_paint:
    call paint_mouse_click
    jmp .m_done
.click_setup:
    call setup_mouse_click
    jmp .m_done

.wnext:
    pop eax
.wnext_skip:
    dec ecx
    jns .wloop

.check_icons:
    mov ecx, [desk_n]
    add ecx, 4
    dec ecx
.ic_hit_loop:
    cmp ecx, 0
    jl .m_done
    mov eax, [icon_x + ecx*4]
    sub eax, 2
    cmp [mouse_x], eax
    jl .ic_hit_next
    add eax, 38
    cmp [mouse_x], eax
    jg .ic_hit_next
    mov ebx, [icon_y + ecx*4]
    sub ebx, 2
    cmp [mouse_y], ebx
    jl .ic_hit_next
    add ebx, 40
    cmp [mouse_y], ebx
    jg .ic_hit_next

    mov [icon_sel], ecx
    mov [dragging_icon], ecx
    mov dword [icon_drag_moved], 0
    mov eax, [mouse_x]
    mov [icon_drag_sx], eax
    sub eax, [icon_x + ecx*4]
    mov [icon_drag_ox], eax
    mov ebx, [mouse_y]
    mov [icon_drag_sy], ebx
    sub ebx, [icon_y + ecx*4]
    mov [icon_drag_oy], ebx
    jmp .m_done
.ic_hit_next:
    dec ecx
    jmp .ic_hit_loop

.m_done:
    popad
    ret

; -----------------------------------------------------------------------------
; Клавиатурный ввод
; -----------------------------------------------------------------------------
drain_keys:
    pushad
.loop:
    SPH_CALL API_KEY
    cmp eax, -1
    je .done
    test eax, eax
    jz .loop
    call handle_key
    jmp .loop
.done:
    popad
    ret

check_ctrl_state:
    cmp dword [ctrl_held], 0
    jne .yes
    mov al, [0x00000417]
    test al, 0x04
    jnz .yes
    xor eax, eax
    ret
.yes:
    mov eax, 1
    ret

handle_key:
    pushad
    mov ebp, eax

    cmp ebp, 0x1D
    je .set_ctrl
    cmp ebp, 0x9D
    je .clr_ctrl

    ; Ctrl+B (0x02) toggles full keyboard grab for active .APP window
    cmp ebp, 0x02
    je .toggle_app_grab
    jmp .chk_app_grab_active
.toggle_app_grab:
    call focused_type
    cmp eax, T_APP
    jne .grab_force_off
    xor dword [app_kbd_grab], 1
    mov dword [dirty], 1
    jmp .done
.grab_force_off:
    mov dword [app_kbd_grab], 0
    jmp .after_app_grab
.chk_app_grab_active:
    cmp dword [app_kbd_grab], 0
    je .after_app_grab
    call focused_type
    cmp eax, T_APP
    je .f_app
    mov dword [app_kbd_grab], 0
.after_app_grab:

    cmp dword [start_open], 0
    jne .in_start

    ; F9 cycles move/resize mode (off -> MOVE -> SIZE -> off)
    cmp ebp, 0x143
    je .toggle_mode_cycle

    cmp dword [move_mode], 0
    je .check_resize_mode
    ; Move mode: arrows/WASD move active window, Esc/F9 exits
    cmp ebp, 27
    je .toggle_mode_off
    cmp ebp, 0x148
    je .km_up
    cmp ebp, 0x48
    je .km_up
    cmp ebp, 0x11
    je .km_up
    cmp ebp, 0x150
    je .km_dn
    cmp ebp, 0x50
    je .km_dn
    cmp ebp, 0x1F
    je .km_dn
    cmp ebp, 0x14B
    je .km_lt
    cmp ebp, 0x4B
    je .km_lt
    cmp ebp, 0x1E
    je .km_lt
    cmp ebp, 0x14D
    je .km_rt
    cmp ebp, 0x4D
    je .km_rt
    cmp ebp, 0x20
    je .km_rt
    ; any other key falls through to normal handling

.check_resize_mode:
    cmp dword [resize_mode], 0
    je .check_icon_move_mode
    cmp ebp, 27
    je .toggle_mode_off
    ; Resize mode: arrows/WASD change size (Right/Down grow, Left/Up shrink)
    cmp ebp, 0x148
    je .kr_up
    cmp ebp, 0x48
    je .kr_up
    cmp ebp, 0x11
    je .kr_up
    cmp ebp, 0x150
    je .kr_dn
    cmp ebp, 0x50
    je .kr_dn
    cmp ebp, 0x1F
    je .kr_dn
    cmp ebp, 0x14B
    je .kr_lt
    cmp ebp, 0x4B
    je .kr_lt
    cmp ebp, 0x1E
    je .kr_lt
    cmp ebp, 0x14D
    je .kr_rt
    cmp ebp, 0x4D
    je .kr_rt
    cmp ebp, 0x20
    je .kr_rt

.check_icon_move_mode:
    cmp dword [icon_move_mode], 0
    je .not_ctrl_move
    cmp ebp, 27
    je .toggle_mode_off
    cmp ebp, 9                      ; Tab -> next icon
    je .ki_next
    cmp ebp, 'n'
    je .ki_next
    cmp ebp, 'N'
    je .ki_next
    cmp ebp, 'p'
    je .ki_prev
    cmp ebp, 'P'
    je .ki_prev
    cmp ebp, 13                     ; Enter -> open selected icon
    je .ki_open
    cmp ebp, 0x148                  ; Up
    je .ki_up
    cmp ebp, 0x48
    je .ki_up
    cmp ebp, 'w'
    je .ki_up
    cmp ebp, 'W'
    je .ki_up
    cmp ebp, 0x150                  ; Down
    je .ki_dn
    cmp ebp, 0x50
    je .ki_dn
    cmp ebp, 's'
    je .ki_dn
    cmp ebp, 'S'
    je .ki_dn
    cmp ebp, 0x14B                  ; Left
    je .ki_lt
    cmp ebp, 0x4B
    je .ki_lt
    cmp ebp, 'a'
    je .ki_lt
    cmp ebp, 'A'
    je .ki_lt
    cmp ebp, 0x14D                  ; Right
    je .ki_rt
    cmp ebp, 0x4D
    je .ki_rt
    cmp ebp, 'd'
    je .ki_rt
    cmp ebp, 'D'
    je .ki_rt

.not_ctrl_move:
    cmp dword [mac_help_open], 0
    je .chk_dock_kbd
    cmp ebp, 27
    je .close_help_pop
    cmp ebp, 13
    je .close_help_pop
    jmp .chk_dock_kbd
.close_help_pop:
    mov dword [mac_help_open], 0
    mov dword [dirty], 1
    jmp .done

.chk_dock_kbd:
    cmp dword [dock_kbd_active], 0
    je .chk_mac_menu_kbd
    call dock_kbd_handle_key
    test eax, eax
    jz .chk_mac_menu_kbd
    mov dword [dirty], 1
    jmp .done

.chk_mac_menu_kbd:
    cmp dword [mac_menu_open], 0
    je .chk_global_mac_keys
    call mac_menu_handle_key
    test eax, eax
    jz .chk_global_mac_keys
    mov dword [dirty], 1
    jmp .done

.chk_global_mac_keys:
    cmp ebp, 0x0B                   ; Ctrl+K -> закрыть активное окно
    je .k_close
    cmp ebp, 'k'
    je .chk_ctrl_k
    cmp ebp, 'K'
    je .chk_ctrl_k
    jmp .chk_mac_fn
.chk_ctrl_k:
    call check_ctrl_state
    test eax, eax
    jnz .k_close
.chk_mac_fn:
    cmp ebp, 0x04                   ; Ctrl+D -> Toggle Dark/Light
    je .k_toggle_dark
    cmp ebp, 0x07                   ; Ctrl+G -> Dock Keyboard Launcher
    je .k_toggle_dock_kbd

    cmp ebp, 0x13B                  ; F1 -> Sphera Explorer
    je .k_files
    cmp ebp, 0x13C                  ; F2 -> Sphera Clock
    je .k_clock
    cmp ebp, 0x13D                  ; F3 -> Sphera Paint
    je .k_paint
    cmp ebp, 0x13E                  ; F4 -> Sphera Pad
    je .k_notes
    cmp ebp, 0x13F                  ; F5 -> Maximize / Restore
    je .k_max
    cmp ebp, 0x140                  ; F6 -> Next window
    je .k_next
    cmp ebp, 0x141                  ; F7 -> Sphera Term
    je .k_term
    cmp ebp, 0x142                  ; F8 -> Sphera Control
    je .k_setup
    cmp ebp, 0x144                  ; F10 -> Start меню Sphera
    je .k_start

    cmp ebp, 9                      ; Tab -> следующее окно
    je .k_next
    ; Esc no longer exits GUI (use Start -> Exit or Terminal 'exit')
    cmp ebp, 0x0B                   ; Ctrl+K -> закрыть активное окно
    je .k_close

    call focused_type
    cmp eax, T_FILES
    je .f_files
    cmp eax, T_NOTES
    je .f_notes
    cmp eax, T_SETUP
    je .f_setup
    cmp eax, T_PAINT
    je .f_paint
    cmp eax, T_TERM
    je .f_term
    cmp eax, T_APP
    je .f_app
    jmp .done

.set_ctrl:
    mov dword [ctrl_held], 1
    jmp .done

.clr_ctrl:
    mov dword [ctrl_held], 0
    jmp .done

.toggle_mode_cycle:
    cmp dword [move_mode], 0
    jne .cycle_to_size
    cmp dword [resize_mode], 0
    jne .cycle_to_icons
    cmp dword [icon_move_mode], 0
    jne .toggle_mode_off
    ; off -> move
    mov dword [move_mode], 1
    mov dword [resize_mode], 0
    mov dword [icon_move_mode], 0
    mov dword [dirty], 1
    jmp .done
.cycle_to_size:
    mov dword [move_mode], 0
    mov dword [resize_mode], 1
    mov dword [icon_move_mode], 0
    mov dword [dirty], 1
    jmp .done
.cycle_to_icons:
    mov dword [move_mode], 0
    mov dword [resize_mode], 0
    mov dword [icon_move_mode], 1
    mov eax, [desk_n]
    add eax, 4
    cmp [icon_sel], eax
    jb .cyc_ic_ok
    mov dword [icon_sel], 0
.cyc_ic_ok:
    mov dword [dirty], 1
    jmp .done

.toggle_mode_off:
    mov dword [move_mode], 0
    mov dword [resize_mode], 0
    mov dword [icon_move_mode], 0
    mov dword [dirty], 1
    jmp .done

.ki_next:
    mov eax, [desk_n]
    add eax, 4
    mov ebx, [icon_sel]
    inc ebx
    cmp ebx, eax
    jb .ki_sel_set
    xor ebx, ebx
.ki_sel_set:
    mov [icon_sel], ebx
    mov dword [dirty], 1
    jmp .done

.ki_prev:
    mov eax, [desk_n]
    add eax, 4
    mov ebx, [icon_sel]
    test ebx, ebx
    jnz .ki_dec
    mov ebx, eax
.ki_dec:
    dec ebx
    mov [icon_sel], ebx
    mov dword [dirty], 1
    jmp .done

.ki_open:
    mov eax, [icon_sel]
    call open_icon_by_idx
    mov dword [dirty], 1
    jmp .done

.ki_up:
    xor eax, eax
    mov ebx, -44
    call move_selected_icon
    mov dword [dirty], 1
    jmp .done
.ki_dn:
    xor eax, eax
    mov ebx, 44
    call move_selected_icon
    mov dword [dirty], 1
    jmp .done
.ki_lt:
    mov eax, -56
    xor ebx, ebx
    call move_selected_icon
    mov dword [dirty], 1
    jmp .done
.ki_rt:
    mov eax, 56
    xor ebx, ebx
    call move_selected_icon
    mov dword [dirty], 1
    jmp .done

.toggle_resize_mode:
    xor dword [resize_mode], 1
    mov dword [move_mode], 0
    mov dword [dirty], 1
    jmp .done

.kr_up:
    xor eax, eax
    mov ebx, -8
    call resize_active_win
    mov dword [dirty], 1
    jmp .done
.kr_dn:
    xor eax, eax
    mov ebx, 8
    call resize_active_win
    mov dword [dirty], 1
    jmp .done
.kr_lt:
    mov eax, -8
    xor ebx, ebx
    call resize_active_win
    mov dword [dirty], 1
    jmp .done
.kr_rt:
    mov eax, 8
    xor ebx, ebx
    call resize_active_win
    mov dword [dirty], 1
    jmp .done

.km_up:
    xor eax, eax
    mov ebx, -6
    call move_active_win
    mov dword [dirty], 1
    jmp .done
.km_dn:
    xor eax, eax
    mov ebx, 6
    call move_active_win
    mov dword [dirty], 1
    jmp .done
.km_lt:
    mov eax, -8
    xor ebx, ebx
    call move_active_win
    mov dword [dirty], 1
    jmp .done
.km_rt:
    mov eax, 8
    xor ebx, ebx
    call move_active_win
    mov dword [dirty], 1
    jmp .done

.in_start:
    mov eax, ebp
    call start_menu_key
    mov dword [dirty], 1
    jmp .done

.k_start:
    xor dword [start_open], 1
    mov dword [start_sel], 0
    mov dword [dirty], 1
    jmp .done
.k_toggle_dark:
    call toggle_mac_dark_mode
    jmp .done
.k_toggle_dock_kbd:
    xor dword [dock_kbd_active], 1
    mov dword [dock_kbd_sel], 0
    mov dword [mac_menu_open], 0
    mov dword [dirty], 1
    jmp .done
.k_files:
    mov eax, T_FILES
    call show_window
    jmp .done
.k_clock:
    mov eax, T_CLOCK
    call show_window
    jmp .done
.k_paint:
    mov eax, T_PAINT
    call show_window
    jmp .done
.k_notes:
    mov eax, T_NOTES
    call show_window
    jmp .done
.k_term:
    mov eax, T_TERM
    call show_window
    jmp .done
.k_setup:
    mov eax, T_SETUP
    call show_window
    jmp .done
.k_max:
    call toggle_max
    jmp .done
.k_next:
    cmp dword [nwin], 1
    jbe .done
    xor eax, eax
    call bring_front
    jmp .done
.k_close:
    cmp dword [nwin], 0
    je .done
    mov eax, [nwin]
    dec eax
    call close_win
    jmp .done

.f_files:
    mov eax, ebp
    call files_key
    mov dword [dirty], 1
    jmp .done
.f_notes:
    cmp ebp, 0x13                   ; Ctrl+S -> сохранить текущий файл
    je .save_notes
    mov eax, ebp
    call notes_key
    mov dword [dirty], 1
    jmp .done
.save_notes:
    call load_notes_if_needed
    call save_notes
    mov dword [dirty], 1
    jmp .done
.f_setup:
    mov eax, ebp
    call setup_key
    mov dword [dirty], 1
    jmp .done
.f_paint:
    mov eax, ebp
    call paint_key
    mov dword [dirty], 1
    jmp .done
.f_term:
    mov eax, ebp
    call term_key
    mov dword [dirty], 1
    jmp .done
.f_app:
    mov eax, ebp
    call app_key
    mov dword [dirty], 1
    jmp .done
.k_exit:
    call gui_exit
.done:
    popad
    ret

; -----------------------------------------------------------------------------
; Меню Sphera (Пуск)
; -----------------------------------------------------------------------------
start_menu_key:
    cmp eax, 27
    je .close
    cmp eax, 0x144
    je .close
    cmp eax, 0x148
    je .up
    cmp eax, 0x48
    je .up
    cmp eax, 0x150
    je .down
    cmp eax, 0x50
    je .down
    cmp eax, 13
    je .run
    cmp eax, 10
    je .run
    ret
.close:
    mov dword [start_open], 0
    ret
.up:
    cmp dword [start_sel], 0
    je .up_wrap
    dec dword [start_sel]
    ret
.up_wrap:
    mov dword [start_sel], START_ITEMS - 1
    ret
.down:
    inc dword [start_sel]
    cmp dword [start_sel], START_ITEMS
    jb .dn_ok
    mov dword [start_sel], 0
.dn_ok:
    ret
.run:
    call run_start_selected
    ret

run_start_selected:
    pushad
    mov dword [start_open], 0
    mov ecx, [start_sel]
    cmp ecx, 0
    je .a_files
    cmp ecx, 1
    je .a_clock
    cmp ecx, 2
    je .a_paint
    cmp ecx, 3
    je .a_notes
    cmp ecx, 4
    je .a_term
    cmp ecx, 5
    je .a_setup
    cmp ecx, 6
    je .a_cascade
    cmp ecx, 7
    je .a_tile
    call gui_exit
    jmp .done
.a_files:
    mov eax, T_FILES
    call show_window
    jmp .done
.a_clock:
    mov eax, T_CLOCK
    call show_window
    jmp .done
.a_paint:
    mov eax, T_PAINT
    call show_window
    jmp .done
.a_notes:
    mov eax, T_NOTES
    call show_window
    jmp .done
.a_term:
    mov eax, T_TERM
    call show_window
    jmp .done
.a_setup:
    mov eax, T_SETUP
    call show_window
    jmp .done
.a_cascade:
    call cascade_windows
    jmp .done
.a_tile:
    call tile_windows
.done:
    popad
    ret

; =============================================================================
;  Менеджер окон
; =============================================================================
win_ptr:
    imul eax, eax, WIN_SIZE
    add eax, wins
    mov edi, eax
    ret

find_win:
    push ebx
    push ecx
    push esi
    mov ebx, eax
    xor ecx, ecx
.loop:
    cmp ecx, [nwin]
    jae .none
    mov eax, ecx
    imul eax, eax, WIN_SIZE
    lea esi, [wins+eax]
    cmp [esi+W_TYPE], ebx
    je .found
    inc ecx
    jmp .loop
.found:
    mov eax, ecx
    jmp .out
.none:
    mov eax, -1
.out:
    pop esi
    pop ecx
    pop ebx
    ret

bring_front:
    pushad
    cld
    mov [bf_index], eax
    mov ebp, [nwin]
    dec ebp
    cmp eax, ebp
    jae .done

    imul eax, eax, WIN_SIZE
    lea esi, [wins+eax]
    mov edi, win_tmp
    mov ecx, WIN_SIZE/4
    rep movsd

    mov ebx, [bf_index]
.shift:
    cmp ebx, ebp
    jae .last
    mov eax, ebx
    imul eax, eax, WIN_SIZE
    lea esi, [wins+eax+WIN_SIZE]
    lea edi, [wins+eax]
    mov ecx, WIN_SIZE/4
    rep movsd
    inc ebx
    jmp .shift
.last:
    mov eax, ebp
    imul eax, eax, WIN_SIZE
    lea edi, [wins+eax]
    mov esi, win_tmp
    mov ecx, WIN_SIZE/4
    rep movsd
.done:
    mov dword [dirty], 1
    popad
    ret

close_win:
    pushad
    mov ebp, [nwin]
    dec ebp
    cmp eax, ebp
    ja .done
    ; release the .APP slot owned by this window (if any)
    mov edx, eax
    imul edx, edx, WIN_SIZE
    lea esi, [wins+edx]
    call win_save_rect
    call save_winpos_cfg
    cmp dword [esi+W_TYPE], T_TERM
    jne .cw_not_term
    push edi
    mov edi, esi
    call save_term_size_from_edi
    pop edi
.cw_not_term:
    cmp dword [esi+W_TYPE], T_APP
    jne .no_app_slot
    mov ecx, [esi+W_APP]
    cmp ecx, -1
    je .no_app_slot
    mov dword [app_slot_used + ecx*4], 0
    ; Reclaim .APP heap when all .APP slots are closed
    push eax
    xor eax, eax
.chk_app_empty:
    cmp dword [app_slot_used + eax*4], 0
    jne .keep_heap
    inc eax
    cmp eax, MAX_APP
    jb .chk_app_empty
    mov dword [app_heap_ptr], APP_HEAP_BASE
.keep_heap:
    pop eax
.no_app_slot:
    mov ebx, eax
.shift:
    cmp ebx, ebp
    jae .dec
    mov eax, ebx
    imul eax, eax, WIN_SIZE
    lea esi, [wins+eax+WIN_SIZE]
    lea edi, [wins+eax]
    mov ecx, WIN_SIZE/4
    rep movsd
    inc ebx
    jmp .shift
.dec:
    dec dword [nwin]
    mov dword [dragging_win], -1
    mov dword [dirty], 1
.done:
    popad
    ret

focused_type:
    mov eax, [nwin]
    test eax, eax
    jz .none
    dec eax
    imul eax, eax, WIN_SIZE
    lea esi, [wins+eax]
    mov eax, [esi+W_TYPE]
    ret
.none:
    xor eax, eax
    ret

show_window:
    pushad
    mov [sw_type], eax
    call find_win
    cmp eax, -1
    je .new
    push eax
    call win_ptr
    and dword [edi+W_FLAGS], -3     ; clear minimized flag if minimized
    pop eax
    call bring_front
    mov dword [dirty], 1
    jmp .done
.new:
    mov eax, [sw_type]
    mov ebx, -1
    call win_new
.done:
    popad
    ret

; win_new - create a brand-new window.
;   eax = window type, ebx = .APP slot index (-1 for built-in windows)
win_new:
    pushad
    mov [wn_type], eax
    mov [wn_slot], ebx
    mov ecx, [nwin]
    cmp ecx, MAX_WIN
    jae .done

    ; .APP windows cascade by slot so several games don't sit on top of
    ; each other; reusing a freed slot reuses its cascade position too.
    xor edx, edx
    cmp dword [wn_type], T_APP
    jne .no_cascade
    mov edx, [wn_slot]
    cmp edx, MAX_APP - 1
    jbe .casc_ok
    mov edx, MAX_APP - 1
.casc_ok:
    imul edx, edx, 19
.no_cascade:
    mov [wn_off], edx

    mov ecx, [nwin]
    mov eax, [wn_type]
    mov edx, eax
    shl edx, 4
    lea esi, [def_rects+edx]
    mov edi, ecx
    imul edi, edi, WIN_SIZE
    add edi, wins
    mov eax, [wn_type]
    mov [edi+W_TYPE], eax
    mov eax, [wn_slot]
    mov [edi+W_APP], eax
    mov eax, [esi]
    add eax, [wn_off]
    mov [edi+W_X], eax
    mov eax, [esi+4]
    add eax, [wn_off]
    mov [edi+W_Y], eax
    mov eax, [esi+8]
    mov [edi+W_W], eax
    mov eax, [esi+12]
    mov [edi+W_H], eax
    mov dword [edi+W_FLAGS], 0
    mov eax, [edi+W_X]
    mov [edi+W_SX], eax
    mov eax, [edi+W_Y]
    mov [edi+W_SY], eax
    mov eax, [edi+W_W]
    mov [edi+W_SW], eax
    mov eax, [edi+W_H]
    mov [edi+W_SH], eax
    inc dword [nwin]

    mov eax, [wn_type]
    cmp eax, T_FILES
    jne .not_files
    call files_load_dir
.not_files:
    cmp eax, T_NOTES
    jne .not_notes
    call load_notes_if_needed
.not_notes:
    mov dword [dirty], 1
.done:
    popad
    ret

toggle_max:
    pushad
    cmp dword [nwin], 0
    je .done
    mov eax, [nwin]
    dec eax
    call win_ptr
    test dword [edi+W_FLAGS], 1
    jnz .restore
    mov eax, [edi+W_X]
    mov [edi+W_SX], eax
    mov eax, [edi+W_Y]
    mov [edi+W_SY], eax
    mov eax, [edi+W_W]
    mov [edi+W_SW], eax
    mov eax, [edi+W_H]
    mov [edi+W_SH], eax
    mov dword [edi+W_X], 0
    mov dword [edi+W_W], SCR_W
    cmp dword [theme_idx], 8
    je .tmax_mac
    mov dword [edi+W_Y], 0
    mov dword [edi+W_H], DESKTOP_H
    jmp .tmax_set
.tmax_mac:
    mov dword [edi+W_Y], TASKBAR_H
    mov dword [edi+W_H], SCR_H - TASKBAR_H - 36
.tmax_set:
    or dword [edi+W_FLAGS], 1
    jmp .dirty
.restore:
    mov eax, [edi+W_SX]
    mov [edi+W_X], eax
    mov eax, [edi+W_SY]
    mov [edi+W_Y], eax
    mov eax, [edi+W_SW]
    mov [edi+W_W], eax
    mov eax, [edi+W_SH]
    mov [edi+W_H], eax
    and dword [edi+W_FLAGS], -2
.dirty:
    mov eax, [nwin]
    dec eax
    call win_save_rect
    call save_winpos_cfg
    mov dword [dirty], 1
.done:
    popad
    ret

; minimize_win: EAX = window index -> set W_FLAGS bit 1 and focus top visible window
minimize_win:
    pushad
    cmp eax, [nwin]
    jae .done
    push eax
    call win_save_rect
    call save_winpos_cfg
    pop eax
    call win_ptr
    or dword [edi+W_FLAGS], 2
    ; Find highest visible (non-minimized) window and bring to front
    mov ecx, [nwin]
    dec ecx
.find_vis:
    cmp ecx, 0
    jl .done_dirty
    mov eax, ecx
    call win_ptr
    test dword [edi+W_FLAGS], 2
    jz .got_vis
    dec ecx
    jmp .find_vis
.got_vis:
    mov eax, ecx
    call bring_front
.done_dirty:
    mov dword [dirty], 1
.done:
    popad
    ret

; win_save_rect: EAX = window index -> save X,Y,W,H into def_rects[W_TYPE]
win_save_rect:
    pushad
    cmp eax, [nwin]
    jae .done
    call win_ptr
    mov ecx, [edi+W_TYPE]
    cmp ecx, 8
    jae .done
    shl ecx, 4
    lea esi, [def_rects + ecx]
    test dword [edi+W_FLAGS], 1
    jnz .use_saved
    mov eax, [edi+W_X]
    mov [esi], eax
    mov eax, [edi+W_Y]
    mov [esi+4], eax
    mov eax, [edi+W_W]
    mov [esi+8], eax
    mov eax, [edi+W_H]
    mov [esi+12], eax
    jmp .done
.use_saved:
    mov eax, [edi+W_SX]
    mov [esi], eax
    mov eax, [edi+W_SY]
    mov [esi+4], eax
    mov eax, [edi+W_SW]
    mov [esi+8], eax
    mov eax, [edi+W_SH]
    mov [esi+12], eax
.done:
    popad
    ret

move_active_win:
    pushad
    cmp dword [nwin], 0
    je .done
    mov ecx, eax
    mov edx, ebx
    mov eax, [nwin]
    dec eax
    call win_ptr
    test dword [edi+W_FLAGS], 1
    jnz .done

    add ecx, [edi+W_X]
    cmp ecx, 0
    jge .x_ok
    xor ecx, ecx
.x_ok:
    mov eax, SCR_W
    sub eax, [edi+W_W]
    cmp ecx, eax
    jle .x_hi
    mov ecx, eax
.x_hi:
    mov [edi+W_X], ecx

    add edx, [edi+W_Y]
    cmp edx, 0
    jge .y_ok
    xor edx, edx
.y_ok:
    mov eax, DESKTOP_H
    sub eax, [edi+W_H]
    cmp edx, eax
    jle .y_hi
    mov edx, eax
.y_hi:
    mov [edi+W_Y], edx
    mov dword [dirty], 1
.done:
    popad
    ret

; resize_active_win: eax = dw, ebx = dh
resize_active_win:
    pushad
    cmp dword [nwin], 0
    je .done
    mov ecx, eax                ; dw
    mov edx, ebx                ; dh
    mov eax, [nwin]
    dec eax
    call win_ptr
    test dword [edi+W_FLAGS], 1
    jnz .done                   ; don't resize maximized

    mov eax, [edi+W_W]
    add eax, ecx
    cmp eax, 120
    jge .w_min_ok
    mov eax, 120
.w_min_ok:
    mov esi, SCR_W
    sub esi, [edi+W_X]
    cmp eax, esi
    jle .w_max_ok
    mov eax, esi
.w_max_ok:
    mov [edi+W_W], eax

    mov eax, [edi+W_H]
    add eax, edx
    cmp eax, 60
    jge .h_min_ok
    mov eax, 60
.h_min_ok:
    mov esi, DESKTOP_H
    sub esi, [edi+W_Y]
    cmp eax, esi
    jle .h_max_ok
    mov eax, esi
.h_max_ok:
    mov [edi+W_H], eax

    mov dword [dirty], 1
.done:
    popad
    ret

tile_windows:
    pushad
    mov ecx, [nwin]
    test ecx, ecx
    jz .done
    cmp ecx, 1
    jne .multi
    xor eax, eax
    call win_ptr
    mov dword [edi+W_X], 0
    mov dword [edi+W_Y], 0
    mov dword [edi+W_W], SCR_W
    mov dword [edi+W_H], DESKTOP_H
    and dword [edi+W_FLAGS], -2
    jmp .done
.multi:
    mov eax, SCR_W
    xor edx, edx
    div ecx
    mov [tile_w], eax
    xor ebx, ebx
.tloop:
    cmp ebx, ecx
    jae .done
    mov eax, ebx
    call win_ptr
    mov eax, ebx
    imul eax, [tile_w]
    mov [edi+W_X], eax
    mov dword [edi+W_Y], 0
    mov eax, [tile_w]
    mov [edi+W_W], eax
    mov dword [edi+W_H], DESKTOP_H
    and dword [edi+W_FLAGS], -2
    inc ebx
    jmp .tloop
.done:
    mov dword [dirty], 1
    popad
    ret

cascade_windows:
    pushad
    xor ebx, ebx
.cloop:
    cmp ebx, [nwin]
    jae .done
    mov eax, ebx
    call win_ptr
    mov eax, ebx
    imul eax, 10
    add eax, 44
    mov [edi+W_X], eax
    mov eax, ebx
    imul eax, 10
    add eax, 4
    mov [edi+W_Y], eax
    mov dword [edi+W_W], 236
    mov dword [edi+W_H], 132
    and dword [edi+W_FLAGS], -2
    inc ebx
    jmp .cloop
.done:
    mov dword [dirty], 1
    popad
    ret

; =============================================================================
;  Графические примитивы
; =============================================================================
palette_set:
    pushad
    mov eax, [theme_idx]
    cmp eax, 9
    jb .idx_ok
    xor eax, eax
    mov [theme_idx], eax
.idx_ok:
    imul eax, 48
    lea esi, [theme_pals + eax]
    mov dx, 0x3C8
    xor al, al
    out dx, al
    mov dx, 0x3C9
    mov ecx, 16*3
.loop:
    lodsb
    out dx, al
    loop .loop
    cmp dword [wall_enabled], 0
    je .chk_mac_dac
    call wall_apply_dac
    jmp .pal_done
.chk_mac_dac:
    cmp dword [theme_idx], 8
    jne .pal_done
    call mac_apply_dac
.pal_done:
    popad
    ret

; Program DAC 232..255 for macOS sky gradient (232..241), waves & UI (242..255)
; Leaves DAC 16..231 free for DOOM.APP 6x6x6 RGB palette!
mac_apply_dac:
    pushad
    xor ecx, ecx
    mov edi, 9
    cmp dword [mac_dark_mode], 0
    jne .dark_sky
.light_sky:
    mov dx, 0x3C8
    mov al, cl
    add al, 232
    out dx, al
    mov eax, ecx
    imul eax, 14
    xor edx, edx
    div edi
    mov ebx, 46
    sub ebx, eax
    mov dx, 0x3C9
    mov al, bl
    out dx, al
    mov eax, ecx
    imul eax, 12
    xor edx, edx
    div edi
    mov ebx, 54
    sub ebx, eax
    mov dx, 0x3C9
    mov al, bl
    out dx, al
    mov eax, ecx
    imul eax, 7
    xor edx, edx
    div edi
    mov ebx, 63
    sub ebx, eax
    mov dx, 0x3C9
    mov al, bl
    out dx, al
    inc ecx
    cmp ecx, 10
    jb .light_sky
    mov esi, mac_ext_pal_light
    jmp .write_ext

.dark_sky:
    mov dx, 0x3C8
    mov al, cl
    add al, 232
    out dx, al
    mov eax, ecx
    imul eax, 12
    xor edx, edx
    div edi
    add eax, 12
    mov dx, 0x3C9
    out dx, al
    mov eax, ecx
    imul eax, 14
    xor edx, edx
    div edi
    add eax, 17
    mov dx, 0x3C9
    out dx, al
    mov eax, ecx
    imul eax, 16
    xor edx, edx
    div edi
    add eax, 26
    mov dx, 0x3C9
    out dx, al
    inc ecx
    cmp ecx, 10
    jb .dark_sky
    mov esi, mac_ext_pal_dark

.write_ext:
    mov ecx, 242
.ext_lp:
    mov dx, 0x3C8
    mov al, cl
    out dx, al
    mov dx, 0x3C9
    lodsb
    out dx, al
    lodsb
    out dx, al
    lodsb
    out dx, al
    inc ecx
    cmp ecx, 256
    jb .ext_lp
    popad
    ret

mac_ext_pal_light:
    db 35, 42, 53       ; 80: Wave 1
    db 26, 33, 45       ; 81: Wave 2
    db 17, 23, 35       ; 82: Wave 3
    db 7,  11, 22       ; 83: Wave 4
    db 58, 59, 61       ; 84: Frosted light bar / dock
    db 47, 49, 53       ; 85: Frosted light border
    db 10, 34, 62       ; 86: Files icon blue
    db 9,  10, 12       ; 87: Terminal icon dark
    db 62, 50, 14       ; 88: Notes icon yellow
    db 50, 18, 46       ; 89: Paint icon magenta
    db 20, 38, 56       ; 90: Pinned pill blue
    db 59, 59, 60       ; 91: Window frame light
    db 63, 63, 63       ; 92: Active titlebar light
    db 63, 63, 63       ; 93: Client bg light

mac_ext_pal_dark:
    db 22, 28, 40       ; 80: Wave 1 dark
    db 16, 21, 32       ; 81: Wave 2 dark
    db 11, 15, 24       ; 82: Wave 3 dark
    db 6,  9,  16       ; 83: Wave 4 dark
    db 11, 12, 16       ; 84: Frosted dark bar / dock
    db 24, 26, 32       ; 85: Frosted dark border
    db 10, 34, 62       ; 86: Files icon blue
    db 9,  10, 12       ; 87: Terminal icon dark
    db 62, 50, 14       ; 88: Notes icon yellow
    db 50, 18, 46       ; 89: Paint icon magenta
    db 20, 38, 56       ; 90: Pinned pill blue
    db 14, 15, 19       ; 91: Window frame dark
    db 18, 19, 24       ; 92: Active titlebar dark
    db 10, 11, 14       ; 93: Client bg dark

fill_rect:
    pushad
    test ecx, ecx
    jle .done
    test edx, edx
    jle .done
    mov edi, eax
    cmp edi, [clip_l]
    jge .xl
    mov edi, [clip_l]
.xl:
    mov ebp, ebx
    cmp ebp, [clip_t]
    jge .yt
    mov ebp, [clip_t]
.yt:
    add eax, ecx
    cmp eax, [clip_r]
    jle .xr
    mov eax, [clip_r]
.xr:
    add ebx, edx
    cmp ebx, [clip_b]
    jle .yb
    mov ebx, [clip_b]
.yb:
    sub eax, edi
    jle .done
    sub ebx, ebp
    jle .done
    mov ecx, eax
    mov edx, ebx
    imul ebp, ebp, SCR_W
    add ebp, edi
    add ebp, backbuf
    mov eax, esi
.row:
    push ecx
    mov edi, ebp
    rep stosb
    pop ecx
    add ebp, SCR_W
    dec edx
    jnz .row
.done:
    popad
    ret

; draw_circle_9x9: EAX=x, EBX=y, ESI=color (smooth 9x9 filled circle)
draw_circle_9x9:
    pushad
    mov edi, eax
    mov ebp, ebx
    lea eax, [edi + 2]
    mov ebx, ebp
    mov ecx, 5
    mov edx, 1
    call fill_rect
    lea eax, [edi + 2]
    lea ebx, [ebp + 8]
    mov ecx, 5
    mov edx, 1
    call fill_rect
    lea eax, [edi + 1]
    lea ebx, [ebp + 1]
    mov ecx, 7
    mov edx, 1
    call fill_rect
    lea eax, [edi + 1]
    lea ebx, [ebp + 7]
    mov ecx, 7
    mov edx, 1
    call fill_rect
    mov eax, edi
    lea ebx, [ebp + 2]
    mov ecx, 9
    mov edx, 5
    call fill_rect
    popad
    ret

; draw_pill: EAX=x, EBX=y, ECX=w, EDX=h, ESI=color (rounded pill)
draw_pill:
    pushad
    cmp ecx, 6
    jl .pill_rect
    cmp edx, 5
    jl .pill_rect
    push eax
    push ebx
    push ecx
    push edx
    add eax, 2
    sub ecx, 4
    mov edx, 1
    call fill_rect
    pop edx
    pop ecx
    pop ebx
    pop eax
    push eax
    push ebx
    push ecx
    push edx
    add eax, 2
    add ebx, edx
    dec ebx
    sub ecx, 4
    mov edx, 1
    call fill_rect
    pop edx
    pop ecx
    pop ebx
    pop eax
    push eax
    push ebx
    push ecx
    push edx
    inc eax
    inc ebx
    sub ecx, 2
    mov edx, 1
    call fill_rect
    pop edx
    pop ecx
    pop ebx
    pop eax
    push eax
    push ebx
    push ecx
    push edx
    inc eax
    add ebx, edx
    sub ebx, 2
    sub ecx, 2
    mov edx, 1
    call fill_rect
    pop edx
    pop ecx
    pop ebx
    pop eax
    add ebx, 2
    sub edx, 4
    jle .pill_done
    call fill_rect
    jmp .pill_done
.pill_rect:
    call fill_rect
.pill_done:
    popad
    ret

draw_bevel_raised:
    pushad
    mov [bv_x], eax
    mov [bv_y], ebx
    mov [bv_w], ecx
    mov [bv_h], edx
    mov esi, C_WHITE
    mov edx, 1
    call fill_rect
    mov eax, [bv_x]
    mov ebx, [bv_y]
    mov ecx, 1
    mov edx, [bv_h]
    mov esi, C_WHITE
    call fill_rect
    mov eax, [bv_x]
    mov ebx, [bv_y]
    add ebx, [bv_h]
    dec ebx
    mov ecx, [bv_w]
    mov edx, 1
    mov esi, C_GRAY
    call fill_rect
    mov eax, [bv_x]
    add eax, [bv_w]
    dec eax
    mov ebx, [bv_y]
    mov ecx, 1
    mov edx, [bv_h]
    mov esi, C_GRAY
    call fill_rect
    popad
    ret

draw_bevel_sunken:
    pushad
    mov [bv_x], eax
    mov [bv_y], ebx
    mov [bv_w], ecx
    mov [bv_h], edx
    mov esi, C_GRAY
    mov edx, 1
    call fill_rect
    mov eax, [bv_x]
    mov ebx, [bv_y]
    mov ecx, 1
    mov edx, [bv_h]
    mov esi, C_GRAY
    call fill_rect
    mov eax, [bv_x]
    mov ebx, [bv_y]
    add ebx, [bv_h]
    dec ebx
    mov ecx, [bv_w]
    mov edx, 1
    mov esi, C_WHITE
    call fill_rect
    mov eax, [bv_x]
    add eax, [bv_w]
    dec eax
    mov ebx, [bv_y]
    mov ecx, 1
    mov edx, [bv_h]
    mov esi, C_WHITE
    call fill_rect
    popad
    ret

put_pixel:
    push eax
    push ebx
    push ecx
    push edx
    cmp eax, [clip_l]
    jl .done
    cmp eax, [clip_r]
    jge .done
    cmp ebx, [clip_t]
    jl .done
    cmp ebx, [clip_b]
    jge .done
    mov ecx, esi
    imul edx, ebx, SCR_W
    add edx, eax
    mov [backbuf+edx], cl
.done:
    pop edx
    pop ecx
    pop ebx
    pop eax
    ret

draw_char:
    pushad
    cmp ecx, 32
    jb .done
    cmp ecx, 126
    ja .done
    mov [dc_x], eax
    mov [dc_y], ebx
    mov [dc_col], edx

    mov edi, eax
    add edi, 5
    cmp edi, [clip_l]
    jle .done
    cmp eax, [clip_r]
    jge .done
    mov edi, ebx
    add edi, 7
    cmp edi, [clip_t]
    jle .done
    cmp ebx, [clip_b]
    jge .done

    sub ecx, 32
    imul ecx, ecx, 5
    lea esi, [font5x7+ecx]
    mov [dc_glyph], esi

    cmp eax, [clip_l]
    jl .slow
    mov edi, eax
    add edi, 5
    cmp edi, [clip_r]
    jg .slow
    cmp ebx, [clip_t]
    jl .slow
    mov edi, ebx
    add edi, 7
    cmp edi, [clip_b]
    jg .slow

    imul edi, ebx, SCR_W
    add edi, eax
    add edi, backbuf
    xor ebp, ebp
.col:
    movzx eax, byte [esi+ebp]
    mov ecx, 7
.bit:
    test al, 1
    jz .next
    mov [edi], dl
.next:
    shr al, 1
    add edi, SCR_W
    dec ecx
    jnz .bit
    sub edi, 7*SCR_W
    inc edi
    inc ebp
    cmp ebp, 5
    jb .col
    jmp .done

.slow:
    xor ebp, ebp
.slow_col:
    mov esi, [dc_glyph]
    movzx eax, byte [esi+ebp]
    xor ecx, ecx
.slow_bit:
    test al, 1
    jz .slow_next
    mov edx, [dc_x]
    add edx, ebp
    mov ebx, [dc_y]
    add ebx, ecx
    mov eax, edx
    mov esi, [dc_col]
    call put_pixel
.slow_next:
    shr al, 1
    inc ecx
    cmp ecx, 7
    jb .slow_bit
    inc ebp
    cmp ebp, 5
    jb .slow_col
.done:
    popad
    ret

draw_string:
    pushad
.loop:
    movzx ecx, byte [esi]
    test ecx, ecx
    jz .done
    inc esi
    call draw_char
    add eax, CHAR_W
    jmp .loop
.done:
    popad
    ret

fmt2:
    movzx eax, al
    xor edx, edx
    mov ecx, 10
    div ecx
    add al, '0'
    stosb
    add dl, '0'
    mov al, dl
    stosb
    ret

fmt4:
    mov ebx, 1000
    call .digit
    mov ebx, 100
    call .digit
    mov ebx, 10
    call .digit
    add al, '0'
    stosb
    ret
.digit:
    xor edx, edx
    div ebx
    add al, '0'
    stosb
    mov eax, edx
    ret

; -----------------------------------------------------------------------------
; Часы
; -----------------------------------------------------------------------------
update_clock:
    pushad
    SPH_CALL API_TIME
    mov [cur_time], eax
    mov ecx, eax
    and ecx, 0xFF
    cmp ecx, [last_sec]
    je .format
    mov [last_sec], ecx
    mov dword [dirty], 1
.format:
    mov edi, time_str
    mov eax, [cur_time]
    shr eax, 16
    and eax, 0xFF
    call fmt2
    mov byte [edi], ':'
    inc edi
    mov eax, [cur_time]
    shr eax, 8
    and eax, 0xFF
    call fmt2
    mov byte [edi], ':'
    inc edi
    mov eax, [cur_time]
    and eax, 0xFF
    call fmt2
    mov byte [edi], 0

    mov esi, time_str
    mov edi, tray_str
    mov ecx, 5
    rep movsb
    mov byte [edi], 0

    SPH_CALL API_DATE
    mov [cur_date], eax
    mov edi, date_str
    mov eax, [cur_date]
    and eax, 0xFF
    call fmt2
    mov byte [edi], '.'
    inc edi
    mov eax, [cur_date]
    shr eax, 8
    and eax, 0xFF
    call fmt2
    mov byte [edi], '.'
    inc edi
    mov eax, [cur_date]
    shr eax, 16
    and eax, 0xFFFF
    call fmt4
    mov byte [edi], 0
    popad
    ret

animate_clock:
    inc dword [clock_div]
    cmp dword [clock_div], 125
    jb .done
    mov dword [clock_div], 0
    call update_clock
.done:
    ret

animate_active_app:
    push eax
    call focused_type
    cmp eax, T_APP
    jne .done
    inc dword [anim_div]
    cmp dword [anim_div], 3
    jb .done
    mov dword [anim_div], 0
    mov dword [dirty], 1
.done:
    pop eax
    ret

; =============================================================================
;  Композиция экрана
; =============================================================================
redraw:
    pushad
    mov dword [clip_l], 0
    mov dword [clip_t], 0
    mov dword [clip_r], SCR_W
    mov dword [clip_b], SCR_H

    call draw_desktop
    call draw_desktop_icons

    xor ebx, ebx
.windows:
    cmp ebx, [nwin]
    jae .chrome
    mov eax, ebx
    call draw_window
    inc ebx
    jmp .windows

.chrome:
    mov dword [clip_l], 0
    mov dword [clip_t], 0
    mov dword [clip_r], SCR_W
    mov dword [clip_b], SCR_H

    call draw_taskbar
    cmp dword [start_open], 0
    je .cursor
    call draw_start_menu

.cursor:
    cmp dword [mouse_enabled], 0
    je .blit
    call draw_mouse_cursor

.blit:
    mov esi, backbuf
    mov edi, [fb_addr]
    mov ecx, (SCR_W*SCR_H)/4
    cld
    rep movsd
    popad
    ret

draw_mouse_cursor:
    pushad
    mov dword [clip_l], 0
    mov dword [clip_t], 0
    mov dword [clip_r], SCR_W
    mov dword [clip_b], SCR_H

    mov eax, [mouse_x]
    mov ebx, [mouse_y]
    mov ecx, 7
    xor edx, edx
.row:
    push ecx
    mov ebp, ecx
    mov ecx, 0
.col:
    cmp ecx, ebp
    jg .next_col
    push eax
    push ebx
    add eax, ecx
    mov esi, C_WHITE
    cmp ecx, 0
    je .pix
    cmp ecx, ebp
    je .pix
    cmp edx, 6
    je .pix
    mov esi, C_BLACK
.pix:
    call put_pixel
    pop ebx
    pop eax
.next_col:
    inc ecx
    cmp ecx, 7
    jb .col
    inc ebx
    inc edx
    pop ecx
    dec ecx
    jnz .row
    popad
    ret

draw_desktop:
    pushad
    mov dword [clip_l], 0
    mov dword [clip_t], 0
    mov dword [clip_r], SCR_W
    mov dword [clip_b], DESKTOP_H
    cmp dword [theme_idx], 8
    jne .dd_clip_ok
    mov dword [clip_b], SCR_H
.dd_clip_ok:

    cmp dword [wall_enabled], 0
    je .dd_theme_bg
    mov esi, WALL_BUF
    mov edi, backbuf
    mov ecx, (SCR_W * DESKTOP_H) / 4
    cmp dword [theme_idx], 8
    jne .dd_blit
    mov ecx, (SCR_W * SCR_H) / 4
.dd_blit:
    rep movsd
    jmp .watermark

.dd_theme_bg:
    xor eax, eax
    xor ebx, ebx
    mov ecx, SCR_W
    mov edx, DESKTOP_H
    cmp dword [theme_idx], 8
    jne .dd_fill
    mov edx, SCR_H
.dd_fill:
    mov esi, C_TEAL
    call fill_rect

    mov eax, [theme_idx]
    cmp eax, 1
    je .wp_xp
    cmp eax, 2
    je near .wp_aurora
    cmp eax, 3
    je near .wp_ember
    cmp eax, 4
    je near .wp_ubuntu
    cmp eax, 5
    je near .wp_freebsd
    cmp eax, 6
    je near .wp_mint
    cmp eax, 7
    je near .wp_kde
    cmp eax, 8
    je near .wp_macos
    jmp .watermark

.wp_xp:
    ; Clouds in XP sky
    mov eax, 140
    mov ebx, 76
    mov ecx, 96
    mov edx, 18
    mov esi, C_LCYAN
    call fill_rect
    mov eax, 158
    mov ebx, 66
    mov ecx, 60
    mov edx, 18
    mov esi, C_WHITE
    call fill_rect
    mov eax, 690
    mov ebx, 110
    mov ecx, 128
    mov edx, 22
    mov esi, C_LCYAN
    call fill_rect
    mov eax, 714
    mov ebx, 96
    mov ecx, 80
    mov edx, 22
    mov esi, C_WHITE
    call fill_rect

    ; Rolling Bliss hills across bottom of desktop (2px strips)
    xor edi, edi                    ; x = 0..SCR_W-2
.xp_hill:
    cmp edi, SCR_W
    jae .watermark
    ; Back hill (peak around x=310, y=DESKTOP_H-210)
    mov eax, edi
    sub eax, 310
    imul eax, eax
    shr eax, 11
    add eax, DESKTOP_H - 210
    cmp eax, DESKTOP_H
    jge .xp_front
    mov edx, DESKTOP_H
    sub edx, eax
    mov ebx, eax
    mov eax, edi
    mov ecx, 2
    mov esi, C_GREEN
    call fill_rect
.xp_front:
    ; Front sunlit hill (peak around x=770, y=DESKTOP_H-175)
    mov eax, edi
    sub eax, 770
    imul eax, eax
    shr eax, 11
    add eax, DESKTOP_H - 175
    cmp eax, DESKTOP_H
    jge .xp_next
    push eax
    mov edx, DESKTOP_H
    sub edx, eax
    mov ebx, eax
    mov eax, edi
    mov ecx, 2
    mov esi, C_GREEN
    call fill_rect
    pop ebx
    ; Sunlit crest (8px)
    mov eax, edi
    mov ecx, 2
    mov edx, 8
    mov esi, C_LGREEN
    call fill_rect
.xp_next:
    add edi, 2
    jmp .xp_hill

.wp_aurora:
    ; Subtle aurora bands in upper sky
    mov eax, 0
    mov ebx, 95
    mov ecx, SCR_W
    mov edx, 34
    mov esi, C_NAVY
    call fill_rect
    mov eax, 160
    mov ebx, 108
    mov ecx, 640
    mov edx, 16
    mov esi, C_BLUE
    call fill_rect
    mov eax, 240
    mov ebx, 116
    mov ecx, 460
    mov edx, 8
    mov esi, C_LCYAN
    call fill_rect
    mov eax, 320
    mov ebx, 122
    mov ecx, 280
    mov edx, 4
    mov esi, C_LGREEN
    call fill_rect

    ; Arctic mountain silhouettes along bottom
    xor edi, edi
.aur_mtn:
    cmp edi, SCR_W
    jae .watermark
    mov eax, edi
    sub eax, 280
    jns .aur_a1
    neg eax
.aur_a1:
    shr eax, 2
    add eax, DESKTOP_H - 140
    mov ebx, edi
    sub ebx, 760
    jns .aur_a2
    neg ebx
.aur_a2:
    shr ebx, 2
    add ebx, DESKTOP_H - 165
    cmp ebx, eax
    jge .aur_h_ok
    mov eax, ebx
.aur_h_ok:
    cmp eax, DESKTOP_H
    jge .aur_next
    mov edx, DESKTOP_H
    sub edx, eax
    mov ebx, eax
    mov eax, edi
    mov ecx, 2
    mov esi, C_NAVY
    call fill_rect
.aur_next:
    add edi, 2
    jmp .aur_mtn

.wp_ember:
    ; Twilight horizon glow bands
    mov eax, 0
    mov ebx, DESKTOP_H - 220
    mov ecx, SCR_W
    mov edx, 60
    mov esi, C_NAVY
    call fill_rect
    mov eax, 0
    mov ebx, DESKTOP_H - 160
    mov ecx, SCR_W
    mov edx, 48
    mov esi, C_PURPLE
    call fill_rect
    mov eax, 0
    mov ebx, DESKTOP_H - 112
    mov ecx, SCR_W
    mov edx, 32
    mov esi, C_MAROON
    call fill_rect

    ; Glowing sliced sun (center x=760, y=DESKTOP_H-130, r=56)
    mov ebp, -56
.emb_sun:
    cmp ebp, 56
    jg .emb_ground
    ; scanline stripes in lower half of sun
    cmp ebp, 10
    jl .emb_sun_draw
    test ebp, 6
    jz .emb_sun_next
.emb_sun_draw:
    mov eax, 56*56
    mov edx, ebp
    imul edx, edx
    sub eax, edx
    ; integer sqrt via simple loop
    xor ecx, ecx
.emb_sqrt:
    mov edx, ecx
    imul edx, edx
    cmp edx, eax
    ja .emb_sqrt_done
    inc ecx
    jmp .emb_sqrt
.emb_sqrt_done:
    dec ecx
    jle .emb_sun_next
    mov eax, 760
    sub eax, ecx
    mov ebx, DESKTOP_H - 130
    add ebx, ebp
    shl ecx, 1
    mov edx, 1
    mov esi, C_YELLOW
    cmp ebp, 0
    jl .emb_sun_col
    mov esi, C_LCYAN
.emb_sun_col:
    call fill_rect
.emb_sun_next:
    inc ebp
    jmp .emb_sun

.emb_ground:
    mov eax, 0
    mov ebx, DESKTOP_H - 80
    mov ecx, SCR_W
    mov edx, 80
    mov esi, C_BLACK
    call fill_rect
    mov eax, 0
    mov ebx, DESKTOP_H - 80
    mov ecx, SCR_W
    mov edx, 2
    mov esi, C_LCYAN
    call fill_rect

.wp_ubuntu:
    ; Ubuntu aubergine gradient bands + glowing orange ring
    mov eax, 0
    mov ebx, 0
    mov ecx, SCR_W
    mov edx, 220
    mov esi, C_PURPLE
    call fill_rect
    mov eax, 0
    mov ebx, 220
    mov ecx, SCR_W
    mov edx, 180
    mov esi, C_MAROON
    call fill_rect
    mov eax, 0
    mov ebx, DESKTOP_H - 130
    mov ecx, SCR_W
    mov edx, 130
    mov esi, C_NAVY
    call fill_rect
    ; Orange ring at (780, 320), outer r=68, inner r=44
    mov ebp, -68
.ub_ring:
    cmp ebp, 68
    jg .watermark
    mov eax, 68*68
    mov edx, ebp
    imul edx, edx
    sub eax, edx
    xor ecx, ecx
.ub_s1:
    mov edx, ecx
    imul edx, edx
    cmp edx, eax
    ja .ub_s1_d
    inc ecx
    jmp .ub_s1
.ub_s1_d:
    dec ecx
    jle .ub_next
    mov eax, 780
    sub eax, ecx
    mov ebx, 320
    add ebx, ebp
    shl ecx, 1
    mov edx, 1
    mov esi, C_LCYAN
    call fill_rect
    ; inner cutout if |ebp| < 44
    mov eax, ebp
    cmp eax, -44
    jl .ub_next
    cmp eax, 44
    jg .ub_next
    mov eax, 44*44
    mov edx, ebp
    imul edx, edx
    sub eax, edx
    xor ecx, ecx
.ub_s2:
    mov edx, ecx
    imul edx, edx
    cmp edx, eax
    ja .ub_s2_d
    inc ecx
    jmp .ub_s2
.ub_s2_d:
    dec ecx
    jle .ub_next
    mov eax, 780
    sub eax, ecx
    mov ebx, 320
    add ebx, ebp
    shl ecx, 1
    mov edx, 1
    mov esi, C_MAROON
    call fill_rect
.ub_next:
    inc ebp
    jmp .ub_ring

.wp_freebsd:
    ; FreeBSD crimson glow + Beastie horns/orb emblem on right
    mov eax, 0
    mov ebx, DESKTOP_H - 160
    mov ecx, SCR_W
    mov edx, 160
    mov esi, C_NAVY
    call fill_rect
.bsd_emblem:
    ; Red orb (780, 340, r=52)
    mov ebp, -52
.bsd_orb:
    cmp ebp, 52
    jg .bsd_horns
    mov eax, 52*52
    mov edx, ebp
    imul edx, edx
    sub eax, edx
    xor ecx, ecx
.bsd_sq:
    mov edx, ecx
    imul edx, edx
    cmp edx, eax
    ja .bsd_sq_d
    inc ecx
    jmp .bsd_sq
.bsd_sq_d:
    dec ecx
    jle .bsd_onext
    mov eax, 780
    sub eax, ecx
    mov ebx, 340
    add ebx, ebp
    shl ecx, 1
    mov edx, 1
    mov esi, C_RED
    cmp ebp, 14
    jl .bsd_ocol
    mov esi, C_BLUE
.bsd_ocol:
    call fill_rect
.bsd_onext:
    inc ebp
    jmp .bsd_orb
.bsd_horns:
    ; Two pointed horns above orb
    xor ecx, ecx
.bsd_hloop:
    cmp ecx, 26
    jae .watermark
    mov eax, 732
    sub eax, ecx
    shr eax, 0
    mov eax, 736
    mov edx, ecx
    shr edx, 1
    sub eax, edx
    mov ebx, 300
    sub ebx, ecx
    push ecx
    mov ecx, 18
    sub ecx, [esp]
    shr ecx, 1
    add ecx, 4
    mov edx, 1
    mov esi, C_RED
    call fill_rect
    mov ecx, [esp]
    mov eax, 814
    mov edx, ecx
    shr edx, 1
    add eax, edx
    mov ebx, 300
    sub ebx, ecx
    mov ecx, 18
    sub ecx, [esp]
    shr ecx, 1
    add ecx, 4
    mov edx, 1
    mov esi, C_RED
    call fill_rect
    pop ecx
    inc ecx
    jmp .bsd_hloop

.wp_mint:
    ; Linux Mint diagonal emerald ribbon + badge
    mov eax, 0
    mov ebx, DESKTOP_H - 140
    mov ecx, SCR_W
    mov edx, 140
    mov esi, C_NAVY
    call fill_rect
    xor edi, edi
.mint_rib:
    cmp edi, SCR_W
    jae .mint_badge
    mov eax, edi
    shr eax, 2
    mov ebx, 380
    sub ebx, eax
    mov eax, edi
    mov ecx, 4
    mov edx, 36
    mov esi, C_GREEN
    call fill_rect
    mov eax, edi
    mov edx, 6
    mov esi, C_LGREEN
    call fill_rect
    add edi, 4
    jmp .mint_rib
.mint_badge:
    mov eax, 740
    mov ebx, 280
    mov ecx, 84
    mov edx, 84
    mov esi, C_BLUE
    call fill_rect
    mov eax, 754
    mov ebx, 294
    mov ecx, 56
    mov edx, 56
    mov esi, C_LGREEN
    call fill_rect
    mov eax, 768
    mov ebx, 308
    mov ecx, 28
    mov edx, 28
    mov esi, C_WHITE
    call fill_rect
    jmp .watermark

.wp_kde:
    ; KDE Plasma Breeze geometric triangles
    xor edi, edi
.kde_poly:
    cmp edi, 220
    jae .watermark
    ; Left-to-center cyan/blue wedge
    mov eax, 320
    add eax, edi
    mov ebx, 180
    add ebx, edi
    mov ecx, 380
    sub ecx, edi
    mov edx, 2
    mov esi, C_NAVY
    call fill_rect
    ; Right accent wedge
    mov eax, 520
    sub eax, edi
    mov ebx, 240
    add ebx, edi
    mov ecx, 260
    sub ecx, edi
    cmp ecx, 2
    jl .kde_next
    mov edx, 2
    mov esi, C_BLUE
    cmp edi, 110
    jb .kde_col
    mov esi, C_LCYAN
.kde_col:
    call fill_rect
.kde_next:
    add edi, 2
    jmp .kde_poly

.wp_macos:
    ; Smooth 64-step sky blue gradient (y = 0 .. DESKTOP_H - 1)
    xor ebx, ebx
.mac_sky_row:
    cmp ebx, DESKTOP_H
    jae .mac_waves_init
    mov eax, ebx
    imul eax, 9
    mov ecx, 520
    xor edx, edx
    div ecx
    cmp eax, 9
    jbe .mac_sky_ok
    mov eax, 9
.mac_sky_ok:
    add eax, 232
    mov esi, eax
    xor eax, eax
    mov ecx, SCR_W
    mov edx, 1
    call fill_rect
    inc ebx
    jmp .mac_sky_row

.mac_waves_init:
    ; 4 smooth layered mountain waves across x = 0 .. SCR_W - 1
    xor edi, edi
.mac_wave_x:
    cmp edi, SCR_W
    jae near .watermark

    ; Wave 1 (far, DAC 80)
    mov eax, edi
    shr eax, 4
    add eax, 50
    and eax, 63
    movsx ebx, byte [mac_sin64 + eax]
    imul ebx, 58
    sar ebx, 6
    mov eax, edi
    shr eax, 3
    add eax, 12
    and eax, 63
    movsx eax, byte [mac_sin64 + eax]
    imul eax, 20
    sar eax, 6
    add ebx, eax
    mov eax, 378
    sub eax, ebx
    mov ebx, eax
    mov edx, DESKTOP_H
    sub edx, ebx
    jle .mac_w2
    mov eax, edi
    mov ecx, 1
    mov esi, 242
    call fill_rect

.mac_w2:
    ; Wave 2 (mid-far, DAC 81)
    mov eax, edi
    shr eax, 4
    add eax, 44
    and eax, 63
    movsx ebx, byte [mac_sin64 + eax]
    imul ebx, 54
    sar ebx, 6
    mov eax, edi
    shr eax, 3
    add eax, 28
    and eax, 63
    movsx eax, byte [mac_sin64 + eax]
    imul eax, 24
    sar eax, 6
    add ebx, eax
    mov eax, 438
    sub eax, ebx
    mov ebx, eax
    mov edx, DESKTOP_H
    sub edx, ebx
    jle .mac_w3
    mov eax, edi
    mov ecx, 1
    mov esi, 243
    call fill_rect

.mac_w3:
    ; Wave 3 (mid-near, DAC 82)
    mov eax, edi
    shr eax, 4
    add eax, 56
    and eax, 63
    movsx ebx, byte [mac_sin64 + eax]
    imul ebx, 56
    sar ebx, 6
    mov eax, edi
    shr eax, 3
    add eax, 6
    and eax, 63
    movsx eax, byte [mac_sin64 + eax]
    imul eax, 26
    sar eax, 6
    add ebx, eax
    mov eax, 518
    sub eax, ebx
    mov ebx, eax
    mov edx, DESKTOP_H
    sub edx, ebx
    jle .mac_w4
    mov eax, edi
    mov ecx, 1
    mov esi, 244
    call fill_rect

.mac_w4:
    ; Wave 4 (foreground deep navy, DAC 83)
    mov eax, edi
    shr eax, 4
    add eax, 20
    and eax, 63
    movsx ebx, byte [mac_sin64 + eax]
    imul ebx, 46
    sar ebx, 6
    mov eax, edi
    shr eax, 3
    add eax, 42
    and eax, 63
    movsx eax, byte [mac_sin64 + eax]
    imul eax, 22
    sar eax, 6
    add ebx, eax
    mov eax, 620
    sub eax, ebx
    mov ebx, eax
    mov edx, DESKTOP_H
    sub edx, ebx
    jle .mac_wx_next
    mov eax, edi
    mov ecx, 1
    mov esi, 245
    call fill_rect

.mac_wx_next:
    inc edi
    jmp .mac_wave_x
.watermark:
    mov eax, SCR_W - 76
    mov ebx, DESKTOP_H - 12
    mov esi, str_s95_mark
    mov edx, C_LCYAN
    cmp dword [theme_idx], 1
    jne .wm_draw
    mov edx, C_WHITE
.wm_draw:
    call draw_string
    popad
    ret

desktop_load_shortcuts:
    pushad
    mov dword [desk_n], 0
    ; scan root directory explicitly
    mov ebx, root_path
    SPH_CALL API_CHDIR

    xor ebx, ebx                ; directory index
.scan:
    cmp dword [desk_n], DESK_MAX
    jae .restore
    mov edi, dir_entry_buf
    mov ecx, 16
    xor al, al
    rep stosb
    push ebx
    mov ecx, ebx
    mov ebx, dir_entry_buf
    SPH_CALL API_DIR
    pop ebx
    cmp eax, 0
    jle .restore
    cmp byte [dir_entry_buf], 0
    je .restore
    cmp byte [dir_entry_buf], ' '
    jbe .next
    test byte [dir_entry_buf+11], 0x10
    jnz .next                   ; skip dirs
    ; check .APP
    lea esi, [dir_entry_buf]
    call is_app_ext_name83
    test eax, eax
    jz .next
    ; store raw 8.3 name
    mov eax, [desk_n]
    imul eax, 12
    lea edi, [desk_names + eax]
    mov esi, dir_entry_buf
    mov ecx, 11
.cp:
    lodsb
    stosb
    loop .cp
    mov byte [edi], 0
    ; assign initial grid position (15 rows per column, 56px col step)
    push edx
    mov eax, [desk_n]
    xor edx, edx
    mov ecx, 15
    div ecx                         ; eax = col, edx = row
    imul eax, 56
    add eax, 64
    imul edx, 44
    add edx, 8
    mov ecx, [desk_n]
    add ecx, 4
    mov [icon_x + ecx*4], eax
    mov [icon_y + ecx*4], edx
    pop edx
    inc dword [desk_n]
.next:
    inc ebx
    cmp ebx, 128
    jb .scan
.restore:
    mov ebx, path
    SPH_CALL API_CHDIR
    call load_icon_layout
    popad
    ret

; check .APP extension from 8.3 raw name (dir_entry_buf style: ext at +8)
is_app_ext_name83:
    push esi
    mov al, [esi+8]
    or al, 0x20
    cmp al, 'a'
    jne .no
    mov al, [esi+9]
    or al, 0x20
    cmp al, 'p'
    jne .no
    mov al, [esi+10]
    or al, 0x20
    cmp al, 'p'
    jne .no
    pop esi
    mov eax, 1
    ret
.no:
    pop esi
    xor eax, eax
    ret

desktop_open_shortcut:
    ; eax = shortcut index
    pushad
    cmp eax, [desk_n]
    jae .done
    imul eax, 12
    lea esi, [desk_names + eax]
    mov edi, name83_fmt
    call format_83_name

    ; launch from root (desktop shortcuts are root apps)
    mov ebx, root_path
    SPH_CALL API_CHDIR
    mov esi, name83_fmt
    call app_launch
    mov ebx, path
    SPH_CALL API_CHDIR
.done:
    popad
    ret

open_icon_by_idx:
    pushad
    cmp eax, 0
    je .bi_0
    cmp eax, 1
    je .bi_1
    cmp eax, 2
    je .bi_2
    cmp eax, 3
    je .bi_3
    sub eax, 4
    call desktop_open_shortcut
    popad
    ret
.bi_0:
    mov eax, T_FILES
    call show_window
    popad
    ret
.bi_1:
    mov eax, T_NOTES
    call show_window
    popad
    ret
.bi_2:
    mov eax, T_PAINT
    call show_window
    popad
    ret
.bi_3:
    mov eax, T_TERM
    call show_window
    popad
    ret

; ECX = icon index -> snaps icon_x[ecx], icon_y[ecx] to 56x44 grid starting at (8,8)
snap_icon_pos:
    pushad
    mov eax, [icon_x + ecx*4]
    sub eax, 8
    add eax, 28
    cmp eax, 0
    jge .sx_pos
    xor eax, eax
.sx_pos:
    xor edx, edx
    mov esi, 56
    div esi
    imul eax, 56
    add eax, 8
    cmp eax, 960
    jle .sx_ok
    mov eax, 960
.sx_ok:
    mov [icon_x + ecx*4], eax

    mov eax, [icon_y + ecx*4]
    sub eax, 8
    add eax, 22
    cmp eax, 0
    jge .sy_pos
    xor eax, eax
.sy_pos:
    xor edx, edx
    mov esi, 44
    div esi
    imul eax, 44
    add eax, 8
    cmp eax, 668
    jle .sy_ok
    mov eax, 668
.sy_ok:
    mov [icon_y + ecx*4], eax
    popad
    ret

; EAX = dx, EBX = dy
move_selected_icon:
    pushad
    mov ecx, [icon_sel]
    mov edx, [desk_n]
    add edx, 4
    cmp ecx, edx
    jae .done
    add eax, [icon_x + ecx*4]
    cmp eax, 8
    jge .x_min
    mov eax, 8
.x_min:
    cmp eax, 960
    jle .x_max
    mov eax, 960
.x_max:
    mov [icon_x + ecx*4], eax

    add ebx, [icon_y + ecx*4]
    cmp ebx, 8
    jge .y_min
    mov ebx, 8
.y_min:
    cmp ebx, 668
    jle .y_max
    mov ebx, 668
.y_max:
    mov [icon_y + ecx*4], ebx
    call snap_icon_pos
    call save_icon_layout
.done:
    popad
    ret

save_icon_layout:
    pushad
    mov eax, [desk_n]
    add eax, 4
    cmp eax, 4 + DESK_MAX
    jbe .cnt_ok
    mov eax, 4 + DESK_MAX
.cnt_ok:
    mov dword [icons_cfg_buf + 0], 0x4E434953 ; 'SICN'
    mov [icons_cfg_buf + 4], eax

    xor ecx, ecx
.pack_loop:
    cmp ecx, eax
    jae .write_file
    mov edi, ecx
    shl edi, 4
    add edi, icons_cfg_buf + 8

    cmp ecx, 4
    jae .pack_app
    ; Built-in key: '__BI', '0'+ecx, 0...
    mov dword [edi + 0], 0x49425F5F
    mov edx, ecx
    add edx, '0'
    mov [edi + 4], dl
    mov byte [edi + 5], 0
    jmp .pack_xy

.pack_app:
    push eax
    push ecx
    sub ecx, 4
    imul ecx, 12
    lea esi, [desk_names + ecx]
    mov ecx, 11
.cp_k:
    lodsb
    stosb
    loop .cp_k
    mov byte [edi], 0
    sub edi, 11
    pop ecx
    pop eax

.pack_xy:
    mov edx, [icon_x + ecx*4]
    mov [edi + 12], dx
    mov edx, [icon_y + ecx*4]
    mov [edi + 14], dx
    inc ecx
    jmp .pack_loop

.write_file:
    imul eax, 16
    add eax, 8
    push eax
    mov ebx, root_path
    SPH_CALL API_CHDIR
    pop edx
    mov ebx, str_icons_cfg
    mov ecx, icons_cfg_buf
    SPH_CALL API_WRITEFILE
    mov ebx, path
    SPH_CALL API_CHDIR
    popad
    ret

load_icon_layout:
    pushad
    mov ebx, root_path
    SPH_CALL API_CHDIR
    mov ebx, str_icons_cfg
    mov ecx, icons_cfg_buf
    mov edx, 512
    SPH_CALL API_READFILE
    push eax
    mov ebx, path
    SPH_CALL API_CHDIR
    pop eax

    cmp eax, 8
    jl .done
    cmp dword [icons_cfg_buf + 0], 0x4E434953
    jne .done
    mov ebp, [icons_cfg_buf + 4]
    cmp ebp, 4 + DESK_MAX
    jbe .n_ok
    mov ebp, 4 + DESK_MAX
.n_ok:
    xor ebx, ebx
.entry_loop:
    cmp ebx, ebp
    jae .done
    mov esi, ebx
    shl esi, 4
    add esi, icons_cfg_buf + 8

    ; check built-in '__BI'
    cmp dword [esi + 0], 0x49425F5F
    jne .match_app
    movzx ecx, byte [esi + 4]
    sub ecx, '0'
    cmp ecx, 4
    jae .next_entry
    movzx eax, word [esi + 12]
    mov [icon_x + ecx*4], eax
    movzx eax, word [esi + 14]
    mov [icon_y + ecx*4], eax
    call snap_icon_pos
    jmp .next_entry

.match_app:
    xor ecx, ecx
.find_app:
    cmp ecx, [desk_n]
    jae .next_entry
    push esi
    push ecx
    imul ecx, 12
    lea edi, [desk_names + ecx]
    mov ecx, 11
    repe cmpsb
    pop ecx
    pop esi
    je .found_app
    inc ecx
    jmp .find_app

.found_app:
    add ecx, 4
    movzx eax, word [esi + 12]
    mov [icon_x + ecx*4], eax
    movzx eax, word [esi + 14]
    mov [icon_y + ecx*4], eax
    call snap_icon_pos

.next_entry:
    inc ebx
    jmp .entry_loop
.done:
    popad
    ret

draw_icon_sel_box:
    ; EAX = x, EBX = y
    pushad
    sub eax, 2
    sub ebx, 2
    mov [ic_x], eax
    mov [ic_y], ebx
    mov ecx, 36
    mov edx, 1
    mov esi, C_YELLOW
    call fill_rect
    mov eax, [ic_x]
    mov ebx, [ic_y]
    add ebx, 37
    mov ecx, 36
    mov edx, 1
    mov esi, C_YELLOW
    call fill_rect
    mov eax, [ic_x]
    mov ebx, [ic_y]
    mov ecx, 1
    mov edx, 38
    mov esi, C_YELLOW
    call fill_rect
    mov eax, [ic_x]
    add eax, 35
    mov ebx, [ic_y]
    mov ecx, 1
    mov edx, 38
    mov esi, C_YELLOW
    call fill_rect
    popad
    ret

draw_desktop_icons:
    pushad
    mov eax, [icon_x + 0]
    mov ebx, [icon_y + 0]
    mov esi, str_ic_sphera
    mov edx, C_BLUE
    call draw_big_icon

    mov eax, [icon_x + 4]
    mov ebx, [icon_y + 4]
    mov esi, str_ic_pad
    mov edx, C_GREEN
    call draw_big_icon

    mov eax, [icon_x + 8]
    mov ebx, [icon_y + 8]
    mov esi, str_ic_paint
    mov edx, C_RED
    call draw_big_icon

    mov eax, [icon_x + 12]
    mov ebx, [icon_y + 12]
    mov esi, str_ic_term
    mov edx, C_BLACK
    call draw_big_icon

    ; Custom .APP shortcuts
    mov dword [f_ent_ptr], 0
.dsk_loop:
    mov eax, [f_ent_ptr]
    cmp eax, [desk_n]
    jae .dsk_sel
    imul eax, 12
    lea esi, [desk_names + eax]
    mov edi, desk_lbl_tmp
    call format_83_name_to
    mov ecx, [f_ent_ptr]
    add ecx, 4
    mov eax, [icon_x + ecx*4]
    mov ebx, [icon_y + ecx*4]
    mov esi, desk_lbl_tmp
    mov edx, C_LCYAN
    call draw_big_icon
    inc dword [f_ent_ptr]
    jmp .dsk_loop

.dsk_sel:
    cmp dword [icon_move_mode], 0
    je .dsk_done
    mov ecx, [icon_sel]
    mov eax, [desk_n]
    add eax, 4
    cmp ecx, eax
    jae .dsk_done
    mov eax, [icon_x + ecx*4]
    mov ebx, [icon_y + ecx*4]
    call draw_icon_sel_box
.dsk_done:
    popad
    ret

; draw_big_icon: eax=x ebx=y esi=label edx=inner color
draw_big_icon:
    pushad
    mov [ic_x], eax
    mov [ic_y], ebx
    mov [ic_lbl], esi
    mov [ic_col], edx

    ; icon body 32x24
    mov eax, [ic_x]
    mov ebx, [ic_y]
    mov ecx, 32
    mov edx, 24
    mov esi, C_SILVER
    call fill_rect
    mov eax, [ic_x]
    mov ebx, [ic_y]
    mov ecx, 32
    mov edx, 24
    call draw_bevel_raised

    ; inner color panel
    mov eax, [ic_x]
    add eax, 3
    mov ebx, [ic_y]
    add ebx, 3
    mov ecx, 26
    mov edx, 16
    mov esi, [ic_col]
    call fill_rect

    ; simple glyph lines (no "F")
    mov eax, [ic_x]
    add eax, 6
    mov ebx, [ic_y]
    add ebx, 6
    mov ecx, 14
    mov edx, 2
    mov esi, C_WHITE
    call fill_rect
    mov eax, [ic_x]
    add eax, 6
    mov ebx, [ic_y]
    add ebx, 10
    mov ecx, 18
    mov edx, 1
    mov esi, C_WHITE
    call fill_rect
    mov eax, [ic_x]
    add eax, 6
    mov ebx, [ic_y]
    add ebx, 13
    mov ecx, 18
    mov edx, 1
    mov esi, C_WHITE
    call fill_rect
    mov eax, [ic_x]
    add eax, 6
    mov ebx, [ic_y]
    add ebx, 16
    mov ecx, 10
    mov edx, 1
    mov esi, C_WHITE
    call fill_rect

    ; label under icon
    mov eax, [ic_x]
    mov ebx, [ic_y]
    add ebx, 26
    mov esi, [ic_lbl]
    mov edx, C_WHITE
    call draw_string
    popad
    ret

; keep old symbol name if referenced
draw_mini_icon:
    pushad
    call draw_big_icon
    popad
    ret

draw_window:
    pushad
    mov [dw_idx], eax
    call win_ptr
    mov esi, edi
    test dword [esi+W_FLAGS], 2
    jnz near .done

    mov eax, [esi+W_X]
    mov [dw_x], eax
    mov eax, [esi+W_Y]
    mov [dw_y], eax
    mov eax, [esi+W_W]
    mov [dw_w], eax
    mov eax, [esi+W_H]
    mov [dw_h], eax
    mov eax, [esi+W_TYPE]
    mov [dw_type], eax
    mov eax, [esi+W_FLAGS]
    mov [dw_flags], eax
    mov eax, [esi+W_APP]
    mov [dw_app], eax

    mov ecx, [nwin]
    dec ecx
    cmp [dw_idx], ecx
    sete dl
    movzx edx, dl
    mov [dw_active], edx

    mov dword [clip_l], 0
    mov dword [clip_t], 0
    mov dword [clip_r], SCR_W
    mov dword [clip_b], DESKTOP_H

    cmp dword [theme_idx], 8
    je .win_macos_round

    mov eax, [dw_x]
    mov ebx, [dw_y]
    mov ecx, [dw_w]
    mov edx, [dw_h]
    mov esi, C_SILVER
    call fill_rect

    ; Window border style by theme
    cmp dword [theme_idx], 0
    je .win_bevel_95
    cmp dword [theme_idx], 1
    je .win_border_xp

    ; Aurora / Ember: crisp flat 1px border
    mov esi, C_GRAY
    cmp dword [dw_active], 0
    je .win_flat_col
    mov esi, C_BLUE
.win_flat_col:
    mov eax, [dw_x]
    mov ebx, [dw_y]
    mov ecx, [dw_w]
    mov edx, 1
    call fill_rect
    mov eax, [dw_x]
    mov ebx, [dw_y]
    add ebx, [dw_h]
    dec ebx
    mov ecx, [dw_w]
    mov edx, 1
    call fill_rect
    mov eax, [dw_x]
    mov ebx, [dw_y]
    mov ecx, 1
    mov edx, [dw_h]
    call fill_rect
    mov eax, [dw_x]
    add eax, [dw_w]
    dec eax
    mov ebx, [dw_y]
    mov ecx, 1
    mov edx, [dw_h]
    call fill_rect
    jmp .win_titlebar

.win_border_xp:
    ; XP Luna 2px colored frame around window
    mov esi, C_GRAY
    cmp dword [dw_active], 0
    je .win_xp_col
    mov esi, C_BLUE
.win_xp_col:
    mov eax, [dw_x]
    mov ebx, [dw_y]
    mov ecx, [dw_w]
    mov edx, 2
    call fill_rect
    mov eax, [dw_x]
    mov ebx, [dw_y]
    add ebx, [dw_h]
    sub ebx, 2
    mov ecx, [dw_w]
    mov edx, 2
    call fill_rect
    mov eax, [dw_x]
    mov ebx, [dw_y]
    mov ecx, 2
    mov edx, [dw_h]
    call fill_rect
    mov eax, [dw_x]
    add eax, [dw_w]
    sub eax, 2
    mov ebx, [dw_y]
    mov ecx, 2
    mov edx, [dw_h]
    call fill_rect
    jmp .win_titlebar

.win_macos_round:
    ; Soft rounded drop shadow (+3px X, +4px Y) with R=7
    xor edi, edi
.mac_sh_row:
    cmp edi, [dw_h]
    jae .mac_sh_done
    mov eax, [dw_h]
    dec eax
    sub eax, edi
    cmp eax, edi
    jle .mac_sh_dist_ok
    mov eax, edi
.mac_sh_dist_ok:
    xor ecx, ecx
    cmp eax, 0
    jne .mac_sh_d1
    mov ecx, 5
    jmp .mac_sh_draw
.mac_sh_d1:
    cmp eax, 1
    jne .mac_sh_d2
    mov ecx, 3
    jmp .mac_sh_draw
.mac_sh_d2:
    cmp eax, 2
    jne .mac_sh_d3
    mov ecx, 2
    jmp .mac_sh_draw
.mac_sh_d3:
    cmp eax, 4
    ja .mac_sh_draw
    mov ecx, 1
.mac_sh_draw:
    mov eax, [dw_x]
    add eax, 3
    add eax, ecx
    mov ebx, [dw_y]
    add ebx, 4
    add ebx, edi
    mov edx, [dw_w]
    sub edx, ecx
    sub edx, ecx
    cmp edx, 2
    jl .mac_sh_next
    mov ecx, edx
    mov edx, 1
    mov esi, C_NAVY
    call fill_rect
.mac_sh_next:
    inc edi
    jmp .mac_sh_row
.mac_sh_done:

    ; Rounded window background & 1px border (R=7: 5, 3, 2, 1, 1)
    mov ebp, C_GRAY
.mac_r_start:
    xor edi, edi                    ; dy = 0 .. dw_h - 1
.mac_r_row:
    cmp edi, [dw_h]
    jae .win_titlebar
    mov eax, [dw_h]
    dec eax
    sub eax, edi
    cmp eax, edi
    jle .mac_dist_ok
    mov eax, edi
.mac_dist_ok:
    xor ecx, ecx                    ; inset = 0
    cmp eax, 0
    jne .mac_d1
    mov ecx, 5
    jmp .mac_draw_row
.mac_d1:
    cmp eax, 1
    jne .mac_d2
    mov ecx, 3
    jmp .mac_draw_row
.mac_d2:
    cmp eax, 2
    jne .mac_d3
    mov ecx, 2
    jmp .mac_draw_row
.mac_d3:
    cmp eax, 4
    ja .mac_draw_row
    mov ecx, 1
.mac_draw_row:
    mov eax, [dw_x]
    add eax, ecx
    mov ebx, [dw_y]
    add ebx, edi
    mov edx, [dw_w]
    sub edx, ecx
    sub edx, ecx                    ; span width
    cmp edx, 2
    jl .mac_r_next

    cmp edi, 0
    je .mac_full_bdr
    mov esi, [dw_h]
    dec esi
    cmp edi, esi
    je .mac_full_bdr

    ; Interior fill + 1px left/right border
    push eax
    push edx
    mov ecx, edx
    mov edx, 1
    mov esi, 253
    call fill_rect
    pop edx
    pop eax

    push eax
    push edx
    mov ecx, 1
    mov edx, 1
    mov esi, ebp
    call fill_rect
    pop edx
    pop eax

    add eax, edx
    dec eax
    mov ecx, 1
    mov edx, 1
    mov esi, ebp
    call fill_rect
    jmp .mac_r_next

.mac_full_bdr:
    mov ecx, edx
    mov edx, 1
    mov esi, ebp
    call fill_rect

.mac_r_next:
    inc edi
    jmp .mac_r_row

.win_bevel_95:
    mov eax, [dw_x]
    mov ebx, [dw_y]
    mov ecx, [dw_w]
    mov edx, [dw_h]
    call draw_bevel_raised

.win_titlebar:
    mov eax, [dw_x]
    add eax, BORDER_W
    mov ebx, [dw_y]
    add ebx, BORDER_W
    mov ecx, [dw_w]
    sub ecx, BORDER_W*2
    mov edx, TITLE_H - 1
    cmp dword [theme_idx], 8
    jne .title_std_bg
    inc eax
    sub ecx, 2
    mov esi, 253
    cmp dword [dw_active], 0
    je .title_col_ok
    mov esi, 254
    jmp .title_col_ok
.title_std_bg:
    mov esi, C_NAVY
    cmp dword [dw_active], 0
    je .title_col_ok
    mov esi, C_BLUE
.title_col_ok:
    call fill_rect

    ; Theme titlebar accents
    cmp dword [theme_idx], 1
    je .title_xp_gloss
    cmp dword [theme_idx], 8
    je .title_macos_bar
    cmp dword [theme_idx], 2
    jae .title_modern_bar
    jmp .title_done

.title_macos_bar:
    mov eax, [dw_x]
    add eax, BORDER_W
    mov ebx, [dw_y]
    add ebx, BORDER_W + TITLE_H - 2
    mov ecx, [dw_w]
    sub ecx, BORDER_W*2
    mov edx, 1
    mov esi, C_GRAY
    call fill_rect
    jmp .title_done

.title_xp_gloss:
    ; Glossy top highlight & bottom shadow on XP titlebar
    mov eax, [dw_x]
    add eax, BORDER_W
    mov ebx, [dw_y]
    add ebx, BORDER_W
    mov ecx, [dw_w]
    sub ecx, BORDER_W*2
    mov edx, 2
    mov esi, C_SILVER
    cmp dword [dw_active], 0
    je .xp_gl_col
    mov esi, C_LCYAN
.xp_gl_col:
    call fill_rect
    mov eax, [dw_x]
    add eax, BORDER_W
    mov ebx, [dw_y]
    add ebx, BORDER_W + TITLE_H - 2
    mov ecx, [dw_w]
    sub ecx, BORDER_W*2
    mov edx, 1
    mov esi, C_NAVY
    call fill_rect
    jmp .title_done

.title_modern_bar:
    ; Aurora / Ember: 1px accent underline under active titlebar
    cmp dword [dw_active], 0
    je .title_done
    mov eax, [dw_x]
    add eax, BORDER_W
    mov ebx, [dw_y]
    add ebx, BORDER_W + TITLE_H - 2
    mov ecx, [dw_w]
    sub ecx, BORDER_W*2
    mov edx, 1
    mov esi, C_LCYAN
    call fill_rect
.title_done:

    mov eax, [dw_x]
    add eax, BORDER_W + 3
    mov ebx, [dw_y]
    add ebx, BORDER_W + 2
    mov edx, [dw_type]
    cmp edx, T_APP
    jne .title_normal
    mov ecx, [dw_app]
    cmp ecx, -1
    je .title_normal
    push eax
    mov eax, ecx
    call app_slot_base
    add eax, AS_TITLE
    mov esi, eax
    pop eax
    cmp byte [esi], 0
    jne .title_ok
.title_normal:
    mov esi, [win_titles+edx*4]
.title_ok:
    mov edx, C_WHITE
    cmp dword [theme_idx], 8
    jne .title_draw_str
    cmp dword [mac_dark_mode], 0
    je .title_mac_light_txt
    mov edx, C_WHITE
    cmp dword [dw_active], 0
    jne .title_draw_str
    mov edx, C_GRAY
    jmp .title_draw_str
.title_mac_light_txt:
    mov edx, C_BLACK
    cmp dword [dw_active], 0
    jne .title_draw_str
    mov edx, C_GRAY
.title_draw_str:
    call draw_string
    cmp dword [dw_type], T_APP
    jne .no_grab_badge
    cmp dword [dw_active], 0
    je .no_grab_badge
    cmp dword [app_kbd_grab], 0
    je .no_grab_badge
    mov eax, [dw_x]
    add eax, [dw_w]
    sub eax, BORDER_W + 72
    mov ebx, [dw_y]
    add ebx, BORDER_W + 2
    mov esi, str_grab_badge
    mov edx, C_YELLOW
    call draw_string
.no_grab_badge:

    cmp dword [theme_idx], 8
    je .mac_traffic_dots
    mov eax, [dw_x]
    add eax, [dw_w]
    sub eax, BORDER_W + 10
    mov ebx, [dw_y]
    add ebx, BORDER_W + 1
    mov ecx, 8
    mov edx, 7
    mov esi, C_SILVER
    cmp dword [theme_idx], 0
    je .cls_fill
    mov esi, C_RED
.cls_fill:
    call fill_rect
    cmp dword [theme_idx], 0
    jne .cls_char
    mov eax, [dw_x]
    add eax, [dw_w]
    sub eax, BORDER_W + 10
    mov ebx, [dw_y]
    add ebx, BORDER_W + 1
    mov ecx, 8
    mov edx, 7
    call draw_bevel_raised
.cls_char:
    mov eax, [dw_x]
    add eax, [dw_w]
    sub eax, BORDER_W + 8
    mov ebx, [dw_y]
    add ebx, BORDER_W + 1
    mov ecx, 'x'
    mov edx, C_BLACK
    cmp dword [theme_idx], 0
    je .cls_draw
    mov edx, C_WHITE
.cls_draw:
    call draw_char
    jmp .after_traffic

.mac_traffic_dots:
    ; Red dot (close)
    mov eax, [dw_x]
    add eax, [dw_w]
    sub eax, BORDER_W + 11
    mov ebx, [dw_y]
    add ebx, BORDER_W
    mov esi, C_RED
    call draw_circle_9x9
    ; Yellow dot (minimize visual)
    mov eax, [dw_x]
    add eax, [dw_w]
    sub eax, BORDER_W + 22
    mov ebx, [dw_y]
    add ebx, BORDER_W
    mov esi, C_YELLOW
    call draw_circle_9x9
    ; Green dot (zoom visual)
    mov eax, [dw_x]
    add eax, [dw_w]
    sub eax, BORDER_W + 33
    mov ebx, [dw_y]
    add ebx, BORDER_W
    mov esi, C_LGREEN
    call draw_circle_9x9
.after_traffic:

    mov eax, [dw_x]
    add eax, BORDER_W + 2
    mov [cli_x], eax
    mov ebx, [dw_y]
    add ebx, BORDER_W + TITLE_H + 1
    mov [cli_y], ebx
    mov ecx, [dw_w]
    sub ecx, (BORDER_W + 2)*2
    mov [cli_w], ecx
    mov edx, [dw_h]
    sub edx, BORDER_W + TITLE_H + BORDER_W + 2
    mov [cli_h], edx

    mov eax, [cli_x]
    mov [clip_l], eax
    mov ebx, [cli_y]
    mov [clip_t], ebx
    add eax, [cli_w]
    mov [clip_r], eax
    add ebx, [cli_h]
    mov [clip_b], ebx

    ; resize grip marker (bottom-right)
    mov eax, [dw_x]
    add eax, [dw_w]
    sub eax, 5
    mov ebx, [dw_y]
    add ebx, [dw_h]
    sub ebx, 5
    mov ecx, 3
    mov edx, 3
    mov esi, C_GRAY
    call fill_rect
    mov eax, [dw_x]
    add eax, [dw_w]
    sub eax, 9
    mov ebx, [dw_y]
    add ebx, [dw_h]
    sub ebx, 5
    mov ecx, 2
    mov edx, 2
    mov esi, C_GRAY
    call fill_rect
    mov eax, [dw_x]
    add eax, [dw_w]
    sub eax, 5
    mov ebx, [dw_y]
    add ebx, [dw_h]
    sub ebx, 9
    mov ecx, 2
    mov edx, 2
    mov esi, C_GRAY
    call fill_rect

    mov edx, [dw_type]
    cmp edx, T_FILES
    je .c_files
    cmp edx, T_CLOCK
    je .c_clock
    cmp edx, T_NOTES
    je .c_notes
    cmp edx, T_SETUP
    je .c_setup
    cmp edx, T_PAINT
    je .c_paint
    cmp edx, T_TERM
    je .c_term
    cmp edx, T_APP
    je .c_app
    jmp .done

.c_files:
    call draw_files_client
    jmp .done
.c_clock:
    call draw_clock_client
    jmp .done
.c_notes:
    call draw_notes_client
    jmp .done
.c_setup:
    call draw_setup_client
    jmp .done
.c_paint:
    call draw_paint_client
    jmp .done
.c_term:
    call draw_term_client
    jmp .done
.c_app:
    call draw_app_client

.done:
    popad
    ret

draw_taskbar:
    pushad
    cmp dword [theme_idx], 8
    je near draw_macos_bars
    mov esi, C_SILVER
    cmp dword [theme_idx], 1
    je .tb_xp
    cmp dword [theme_idx], 2
    jae .tb_dark
    jmp .tb_fill
.tb_xp:
    mov esi, C_BLUE
    jmp .tb_fill
.tb_dark:
    mov esi, C_NAVY
    cmp dword [theme_idx], 8
    jne .tb_fill
    mov esi, C_BLACK
.tb_fill:
    xor eax, eax
    mov ebx, DESKTOP_H
    mov ecx, SCR_W
    mov edx, TASKBAR_H
    call fill_rect

    cmp dword [theme_idx], 0
    jne .tb_top_line
    xor eax, eax
    mov ebx, DESKTOP_H
    mov ecx, SCR_W
    mov edx, TASKBAR_H
    call draw_bevel_raised
    jmp .tb_start_btn

.tb_top_line:
    xor eax, eax
    mov ebx, DESKTOP_H
    mov ecx, SCR_W
    mov edx, 1
    mov esi, C_LCYAN
    call fill_rect
    cmp dword [theme_idx], 1
    jne .tb_start_btn
    xor eax, eax
    mov ebx, DESKTOP_H + 1
    mov ecx, SCR_W
    mov edx, 1
    mov esi, C_LCYAN
    call fill_rect

.tb_start_btn:
    mov eax, 2
    mov ebx, DESKTOP_H + 2
    mov ecx, 46
    mov edx, TASKBAR_H - 4
    mov esi, C_SILVER
    cmp dword [theme_idx], 1
    je .btn_xp
    cmp dword [theme_idx], 2
    jae .btn_dark
    jmp .btn_bg
.btn_xp:
    mov esi, C_GREEN
    jmp .btn_bg
.btn_dark:
    mov esi, C_BLUE
.btn_bg:
    call fill_rect
    cmp dword [theme_idx], 0
    jne .btn_xp_hl
    mov eax, 2
    mov ebx, DESKTOP_H + 2
    mov ecx, 46
    mov edx, TASKBAR_H - 4
    cmp dword [start_open], 0
    jne .btn_sunken
    call draw_bevel_raised
    jmp .btn_txt
.btn_sunken:
    call draw_bevel_sunken
    jmp .btn_txt
.btn_xp_hl:
    mov eax, 2
    mov ebx, DESKTOP_H + 2
    mov ecx, 46
    mov edx, 1
    mov esi, C_LGREEN
    cmp dword [theme_idx], 1
    je .btn_hl_draw
    mov esi, C_LCYAN
.btn_hl_draw:
    call fill_rect
.btn_txt:
    mov eax, 6
    mov ebx, DESKTOP_H + 4
    mov esi, str_sphera_btn
    mov edx, C_BLACK
    cmp dword [theme_idx], 0
    je .btn_fg
    mov edx, C_WHITE
.btn_fg:
    call draw_string

    ; Clock tray
    mov eax, SCR_W - 38
    mov ebx, DESKTOP_H + 2
    mov ecx, 36
    mov edx, TASKBAR_H - 4
    mov esi, C_SILVER
    cmp dword [theme_idx], 1
    je .tray_xp
    cmp dword [theme_idx], 2
    jae .tray_dark
    jmp .tray_fill
.tray_xp:
    mov esi, C_NAVY
    jmp .tray_fill
.tray_dark:
    mov esi, C_BLACK
.tray_fill:
    call fill_rect
    cmp dword [theme_idx], 0
    jne .tray_clock
    mov eax, SCR_W - 38
    mov ebx, DESKTOP_H + 2
    mov ecx, 36
    mov edx, TASKBAR_H - 4
    call draw_bevel_sunken

.tray_clock:
    cmp dword [move_mode], 0
    je .no_move_ind
    mov eax, 56
    mov ebx, DESKTOP_H + 4
    mov esi, str_move_mode
    mov edx, C_RED
    call draw_string
.no_move_ind:
    cmp dword [resize_mode], 0
    je .no_resize_ind
    mov eax, 56
    mov ebx, DESKTOP_H + 4
    mov esi, str_resize_mode
    mov edx, C_RED
    call draw_string
.no_resize_ind:
    cmp dword [icon_move_mode], 0
    je .no_icons_ind
    mov eax, 56
    mov ebx, DESKTOP_H + 4
    mov esi, str_icons_mode
    mov edx, C_YELLOW
    call draw_string
.no_icons_ind:
    mov eax, SCR_W - 35
    mov ebx, DESKTOP_H + 4
    mov esi, tray_str
    mov edx, C_BLACK
    cmp dword [theme_idx], 0
    je .clock_fg
    mov edx, C_WHITE
    cmp dword [theme_idx], 3
    jne .clock_fg
    mov edx, C_LCYAN
.clock_fg:
    call draw_string
    popad
    ret

draw_start_menu:
    pushad
    mov edx, START_ITEMS * ROW_H + 4
    mov [sm_h], edx

    mov ebp, DESKTOP_H
    sub ebp, [sm_h]
    cmp dword [theme_idx], 8
    jne .sm_y_ok
    mov ebp, TASKBAR_H
.sm_y_ok:
    mov eax, 2
    mov ebx, ebp
    mov ecx, 108
    mov edx, [sm_h]
    mov esi, C_SILVER
    call fill_rect

    mov eax, 2
    mov ebx, ebp
    mov ecx, 108
    mov edx, [sm_h]
    call draw_bevel_raised

    mov edx, [sm_h]
    sub edx, 4
    mov eax, 4
    mov ebx, ebp
    add ebx, 2
    mov ecx, 12
    mov esi, C_NAVY
    call fill_rect

    xor ebx, ebx
.loop:
    cmp ebx, START_ITEMS
    jae .done

    mov edi, ebp
    add edi, 2
    mov eax, ebx
    imul eax, ROW_H
    add edi, eax

    cmp ebx, [start_sel]
    jne .plain

    push ebx
    mov eax, 18
    mov ebx, edi
    mov ecx, 88
    mov edx, ROW_H
    mov esi, C_BLUE
    call fill_rect
    pop ebx
    mov edx, C_WHITE
    jmp .txt
.plain:
    mov edx, C_BLACK
.txt:
    push ebx
    mov eax, 20
    mov esi, [start_labels+ebx*4]
    mov ebx, edi
    call draw_string
    pop ebx
    inc ebx
    jmp .loop
.done:
    popad
    ret

; =============================================================================
;  Клиентские области приложений
; =============================================================================
draw_clock_client:
    pushad
    mov eax, [cli_x]
    add eax, 6
    mov ebx, [cli_y]
    add ebx, 6
    mov esi, time_str
    mov edx, C_NAVY
    call draw_string

    mov eax, [cli_x]
    add eax, 6
    mov ebx, [cli_y]
    add ebx, 18
    mov esi, date_str
    mov edx, C_BLACK
    call draw_string

    mov eax, [cli_x]
    add eax, 6
    mov ebx, [cli_y]
    add ebx, 30
    mov esi, str_sphera_clock
    mov edx, C_GRAY
    call draw_string
    popad
    ret

draw_notes_client:
    pushad
    ; editor area
    mov eax, [cli_x]
    mov ebx, [cli_y]
    mov ecx, [cli_w]
    mov edx, [cli_h]
    sub edx, ROW_H
    mov esi, C_WHITE
    cmp dword [theme_idx], 8
    jne .nt_bg_ok
    cmp dword [mac_dark_mode], 0
    je .nt_bg_ok
    mov esi, 255
.nt_bg_ok:
    call fill_rect
    mov eax, [cli_x]
    mov ebx, [cli_y]
    mov ecx, [cli_w]
    mov edx, [cli_h]
    sub edx, ROW_H
    call draw_bevel_sunken

    ; compute visible cols
    mov eax, [cli_w]
    sub eax, 8
    xor edx, edx
    mov ecx, CHAR_W
    div ecx
    cmp eax, 4
    jae .cols_ok
    mov eax, 4
.cols_ok:
    mov [notes_vis_cols], eax

    ; compute visible rows: (cli_h - ROW_H - 6) / ROW_H
    mov eax, [cli_h]
    sub eax, ROW_H + 6
    cmp eax, ROW_H
    jae .rows_div
    mov eax, ROW_H
.rows_div:
    xor edx, edx
    mov ecx, ROW_H
    div ecx
    cmp eax, 2
    jae .rows_ok
    mov eax, 2
.rows_ok:
    mov [notes_vis_rows], eax

    ; draw text with scroll (notes_scroll = top line, notes_xoff = left col)
    mov esi, notes_buf
    xor edi, edi                ; line
    xor ebp, ebp                ; col
    xor ecx, ecx                ; index
    mov [notes_draw_cur_done], dword 0

.draw_loop:
    ; cursor before char?
    cmp ecx, [notes_cur]
    jne .no_cur_here
    call notes_draw_cursor_at
.no_cur_here:
    cmp ecx, [notes_len]
    jae .end_text
    mov al, [notes_buf+ecx]
    cmp al, 10
    je .nl
    ; visible?
    mov ebx, edi
    cmp ebx, [notes_scroll]
    jb .skip_char
    sub ebx, [notes_scroll]
    cmp ebx, [notes_vis_rows]   ; visible rows in pad
    jae .skip_char
    mov edx, ebp
    cmp edx, [notes_xoff]
    jb .skip_char
    sub edx, [notes_xoff]
    cmp edx, [notes_vis_cols]
    jae .skip_char
    ; draw char
    push ecx
    push edi
    push ebp
    push edx
    push ebx
    ; eax = x = cli_x+3 + (col-xoff)*CHAR_W
    mov eax, [esp+4]            ; edx (col-xoff)
    imul eax, CHAR_W
    add eax, [cli_x]
    add eax, 3
    ; ebx = y = cli_y+3 + (line-scroll)*ROW_H
    mov ebx, [esp+0]            ; ebx (line-scroll)
    imul ebx, ROW_H
    add ebx, [cli_y]
    add ebx, 3
    mov ecx, [esp+16]           ; original ecx = index
    movzx ecx, byte [notes_buf + ecx]
    mov edx, C_BLACK
    cmp dword [theme_idx], 8
    jne .nt_ch_ok
    cmp dword [mac_dark_mode], 0
    je .nt_ch_ok
    mov edx, C_WHITE
.nt_ch_ok:
    call draw_char
    pop ebx
    pop edx
    pop ebp
    pop edi
    pop ecx
.skip_char:
    inc ebp
    inc ecx
    jmp .draw_loop
.nl:
    inc edi
    xor ebp, ebp
    inc ecx
    jmp .draw_loop

.end_text:
    ; cursor at end?
    cmp ecx, [notes_cur]
    jne .hint
    call notes_draw_cursor_at
.hint:
    ; status/hint line
    mov eax, [cli_x]
    mov ebx, [cli_y]
    add ebx, [cli_h]
    sub ebx, ROW_H - 1
    mov esi, str_notes_hint
    mov edx, C_BLACK
    cmp dword [theme_idx], 8
    jne .nt_ht_ok
    cmp dword [mac_dark_mode], 0
    je .nt_ht_ok
    mov edx, C_SILVER
.nt_ht_ok:
    call draw_string
    popad
    ret

notes_draw_cursor_at:
    ; draws cursor at (line=edi, col=ebp) if visible. uses eax/ebx/ecx/edx.
    pushad
    cmp dword [notes_draw_cur_done], 0
    jne .d
    mov eax, edi
    cmp eax, [notes_scroll]
    jb .d
    sub eax, [notes_scroll]
    cmp eax, [notes_vis_rows]
    jae .d
    mov ebx, ebp
    cmp ebx, [notes_xoff]
    jb .d
    sub ebx, [notes_xoff]
    cmp ebx, [notes_vis_cols]
    jae .d
    ; compute pixel pos
    imul ebx, CHAR_W
    add ebx, [cli_x]
    add ebx, 3
    imul eax, ROW_H
    add eax, [cli_y]
    add eax, 3
    ; draw underscore cursor
    xchg eax, ebx               ; eax=x, ebx=y
    mov ecx, '_'
    mov edx, C_BLUE
    call draw_char
    mov dword [notes_draw_cur_done], 1
.d:
    popad
    ret

draw_setup_client:
    pushad
    mov edx, C_BLACK
    cmp dword [theme_idx], 8
    jne .st_hdr_col
    cmp dword [mac_dark_mode], 0
    je .st_hdr_col
    mov edx, C_WHITE
.st_hdr_col:
    mov eax, [cli_x]
    add eax, 4
    mov ebx, [cli_y]
    add ebx, 4
    mov esi, str_setup_hdr
    call draw_string

    mov eax, [cli_x]
    add eax, 4
    mov ebx, [cli_y]
    add ebx, 16
    mov esi, str_setup_info
    mov edx, C_NAVY
    call draw_string

    mov eax, [cli_x]
    add eax, 4
    mov ebx, [cli_y]
    add ebx, 28
    mov esi, str_setup_move_tip
    mov edx, C_BLACK
    call draw_string

    mov eax, [cli_x]
    add eax, 4
    mov ebx, [cli_y]
    add ebx, 40
    mov esi, str_setup_keys_tip
    mov edx, C_GRAY
    call draw_string

    mov eax, [cli_x]
    add eax, 4
    mov ebx, [cli_y]
    add ebx, 54
    mov esi, str_theme_lbl
    mov edx, C_BLACK
    call draw_string

    mov eax, [theme_idx]
    cmp eax, 9
    jb .th_nm_ok
    xor eax, eax
.th_nm_ok:
    mov esi, [theme_name_ptrs + eax*4]
    mov eax, [cli_x]
    add eax, 46
    mov ebx, [cli_y]
    add ebx, 54
    mov edx, C_NAVY
    call draw_string

    xor ecx, ecx
.th_btn:
    cmp ecx, 9
    jae .th_done
    push ecx
    mov eax, ecx
    xor edx, edx
    mov esi, 3
    div esi                         ; eax = row (0..2), edx = col (0..2)
    imul edx, 70
    add edx, [cli_x]
    add edx, 4
    imul eax, 20
    add eax, [cli_y]
    add eax, 68
    mov ebx, eax                    ; y
    mov eax, edx                    ; x

    mov ecx, [esp]
    mov esi, C_SILVER
    cmp ecx, [theme_idx]
    jne .th_bg
    mov esi, C_BLUE
.th_bg:
    push eax
    push ebx
    mov ecx, 66
    mov edx, 16
    call fill_rect
    pop ebx
    pop eax

    mov ecx, [esp]
    push eax
    push ebx
    cmp ecx, [theme_idx]
    mov ecx, 66
    mov edx, 16
    jne .th_raised
    call draw_bevel_sunken
    jmp .th_txt
.th_raised:
    call draw_bevel_raised
.th_txt:
    pop ebx
    pop eax
    mov ecx, [esp]
    mov esi, [theme_btn_ptrs + ecx*4]
    mov edx, C_BLACK
    cmp ecx, [theme_idx]
    jne .th_fg
    mov edx, C_WHITE
.th_fg:
    add eax, 6
    add ebx, 5
    call draw_string
    pop ecx
    inc ecx
    jmp .th_btn
.th_done:
    mov eax, [cli_x]
    add eax, 4
    mov ebx, [cli_y]
    add ebx, 150
    mov esi, str_autostart_lbl
    mov edx, C_BLACK
    call draw_string

    xor ecx, ecx
.as_btn:
    cmp ecx, 6
    jae .as_done
    push ecx
    ; col = ecx % 3, row = ecx / 3
    mov eax, ecx
    xor edx, edx
    mov esi, 3
    div esi                         ; eax = row (0..1), edx = col (0..2)
    imul edx, 70
    add edx, [cli_x]
    add edx, 4
    imul eax, 18
    add eax, [cli_y]
    add eax, 162
    mov ebx, eax                    ; y
    mov eax, edx                    ; x

    mov ecx, [esp]
    mov edx, 1
    shl edx, cl
    test [autostart_mask], edx
    mov esi, C_SILVER
    jz .as_bg
    mov esi, C_BLUE
.as_bg:
    push eax
    push ebx
    mov ecx, 66
    mov edx, 15
    call fill_rect
    pop ebx
    pop eax

    mov ecx, [esp]
    mov edx, 1
    shl edx, cl
    test [autostart_mask], edx
    push eax
    push ebx
    mov ecx, 66
    mov edx, 15
    jz .as_raised
    call draw_bevel_sunken
    jmp .as_txt
.as_raised:
    call draw_bevel_raised
.as_txt:
    pop ebx
    pop eax
    mov ecx, [esp]
    mov edx, 1
    shl edx, cl
    test [autostart_mask], edx
    mov edx, C_BLACK
    jz .as_fg
    mov edx, C_WHITE
.as_fg:
    push eax
    push ebx
    mov esi, [autostart_btn_ptrs + ecx*4]
    add eax, 6
    add ebx, 4
    call draw_string
    pop ebx
    pop eax
    mov ecx, [esp]
    cmp ecx, [autostart_sel]
    jne .as_no_sel
    ; yellow focus outline on 66x15 button (eax=x, ebx=y)
    push eax
    push ebx
    mov ecx, 66
    mov edx, 1
    mov esi, C_YELLOW
    call fill_rect
    mov eax, [esp + 4]
    mov ebx, [esp]
    add ebx, 14
    mov ecx, 66
    mov edx, 1
    mov esi, C_YELLOW
    call fill_rect
    mov eax, [esp + 4]
    mov ebx, [esp]
    mov ecx, 1
    mov edx, 15
    mov esi, C_YELLOW
    call fill_rect
    mov eax, [esp + 4]
    add eax, 65
    mov ebx, [esp]
    mov ecx, 1
    mov edx, 15
    mov esi, C_YELLOW
    call fill_rect
    pop ebx
    pop eax
.as_no_sel:
    pop ecx
    inc ecx
    jmp .as_btn
.as_done:
    popad
    ret

; -----------------------------------------------------------------------------
; Sphera Paint: палитра + холст + курсор кисти
; -----------------------------------------------------------------------------
draw_paint_client:
    pushad
    xor ecx, ecx
.pal_loop:
    cmp ecx, 8
    jae .toolbar
    mov eax, ecx
    imul eax, 16
    add eax, [cli_x]
    mov ebx, [cli_y]
    push ecx
    movzx esi, byte [paint_palette+ecx]
    mov ecx, 15
    mov edx, 10
    call fill_rect
    pop ecx
    cmp byte [paint_custom_col], 0
    jne .next_pal
    cmp ecx, [paint_col_idx]
    jne .next_pal
    push ecx
    mov eax, ecx
    imul eax, 16
    add eax, [cli_x]
    mov ebx, [cli_y]
    mov ecx, 15
    mov edx, 10
    call draw_bevel_sunken
    pop ecx
.next_pal:
    inc ecx
    jmp .pal_loop

.toolbar:
    ; Поле имени файла (x: 132..243)
    mov eax, [cli_x]
    add eax, 132
    mov ebx, [cli_y]
    mov ecx, 112
    mov edx, 11
    mov esi, C_WHITE
    cmp byte [paint_edit_mode], 0
    je .fname_bg
    mov esi, C_LCYAN
.fname_bg:
    call fill_rect
    call draw_bevel_sunken
    add eax, 3
    add ebx, 2
    mov esi, paint_fname
    mov edx, C_BLACK
    call draw_string

    ; Кнопка Open (x: 248..281)
    mov eax, [cli_x]
    add eax, 248
    mov ebx, [cli_y]
    mov ecx, 34
    mov edx, 11
    mov esi, C_SILVER
    call fill_rect
    call draw_bevel_raised
    add eax, 5
    add ebx, 2
    mov esi, str_paint_open
    mov edx, C_BLACK
    call draw_string

    ; Кнопка Save (x: 286..319)
    mov eax, [cli_x]
    add eax, 286
    mov ebx, [cli_y]
    mov ecx, 34
    mov edx, 11
    mov esi, C_SILVER
    call fill_rect
    call draw_bevel_raised
    add eax, 5
    add ebx, 2
    mov esi, str_paint_save
    mov edx, C_BLACK
    call draw_string

.canvas:
    mov eax, [cli_x]
    mov ebx, [cli_y]
    add ebx, 12
    mov ecx, [paint_w]
    add ecx, 2
    mov edx, [paint_h]
    add edx, 2
    call draw_bevel_sunken

    xor edx, edx
.py:
    cmp edx, [paint_h]
    jae .brush
    xor ecx, ecx
.px:
    cmp ecx, [paint_w]
    jae .next_py
    mov eax, edx
    imul eax, [paint_w]
    add eax, ecx
    movzx esi, byte [paint_buf+eax]
    mov eax, [cli_x]
    inc eax
    add eax, ecx
    mov ebx, [cli_y]
    add ebx, 13
    add ebx, edx
    call put_pixel
    inc ecx
    jmp .px
.next_py:
    inc edx
    jmp .py

.brush:
    mov eax, [cli_x]
    inc eax
    add eax, [paint_cx]
    mov ebx, [cli_y]
    add ebx, 13
    add ebx, [paint_cy]
    mov esi, C_RED
    call put_pixel

    mov eax, [cli_x]
    mov ebx, [cli_y]
    add ebx, [cli_h]
    sub ebx, ROW_H - 1
    mov esi, [paint_status_ptr]
    mov edx, C_BLACK
    call draw_string
    popad
    ret

; -----------------------------------------------------------------------------
; Sphera Term: интерактивная консоль
; -----------------------------------------------------------------------------
draw_term_client:
    pushad
    call term_fit_dims
    call term_resize

    mov eax, [cli_x]
    mov ebx, [cli_y]
    mov ecx, [cli_w]
    mov edx, [cli_h]
    mov esi, C_BLACK
    call fill_rect

    mov dword [t_row], 0
.rloop:
    mov eax, [term_vis_rows]
    cmp [t_row], eax
    jae .cursor
    mov eax, [t_row]
    add eax, [term_top_line]
    cmp eax, TERM_LINES
    jae .cursor

    mov dword [t_col], 0
.cloop:
    mov edx, [term_cols]
    cmp [t_col], edx
    jae .rnext

    mov eax, [t_row]
    add eax, [term_top_line]
    imul eax, [term_cols]
    add eax, [t_col]
    movzx ecx, byte [term_screen + eax]
    cmp ecx, 32
    jb .skip_char
    cmp ecx, 126
    ja .skip_char

    mov eax, [t_col]
    imul eax, CHAR_W
    add eax, [cli_x]
    add eax, 2

    mov ebx, [t_row]
    imul ebx, ROW_H
    add ebx, [cli_y]
    add ebx, 2

    mov edx, C_WHITE
    call draw_char
.skip_char:
    inc dword [t_col]
    jmp .cloop
.rnext:
    inc dword [t_row]
    jmp .rloop

.cursor:
    mov eax, [term_cur_y]
    sub eax, [term_top_line]
    jb .done
    cmp eax, [term_vis_rows]
    jae .done
    imul eax, ROW_H
    add eax, [cli_y]
    add eax, 2
    push eax
    mov eax, [term_cur_x]
    imul eax, CHAR_W
    add eax, [cli_x]
    add eax, 2
    pop ebx
    mov ecx, '_'
    mov edx, C_WHITE
    call draw_char
.done:
    popad
    ret

; =============================================================================
;  Sphera Explorer (на базе логики из gui_3.asm)
; =============================================================================
files_load_dir:
    pushad
    mov dword [files_nent], 0
    mov dword [files_sel], 0
    mov dword [files_scroll], 0
    mov dword [raw_dir_idx], 0

    cmp byte [path], '/'
    jne .add_dotdot
    cmp byte [path+1], 0
    je .scan_entries
.add_dotdot:
    mov edi, files_list
    mov ecx, 11
    mov al, ' '
    rep stosb
    mov byte [files_list+0], '.'
    mov byte [files_list+1], '.'
    mov byte [files_list+11], 0x10
    mov dword [files_list+12], 0
    mov dword [files_nent], 1

.scan_entries:
    mov ebx, [files_nent]
    cmp ebx, MAX_ENT
    jae .done

    mov edi, dir_entry_buf
    mov ecx, 16
    xor al, al
    rep stosb

    mov ebx, dir_entry_buf
    mov ecx, [raw_dir_idx]
    SPH_CALL API_DIR
    cmp eax, 0
    jle .done

    inc dword [raw_dir_idx]

    cmp byte [dir_entry_buf], 0
    je .done
    cmp byte [dir_entry_buf], ' '
    jbe .scan_entries
    cmp byte [dir_entry_buf], '.'
    jne .store_entry
    cmp byte [dir_entry_buf+1], ' '
    je .scan_entries
    cmp byte [dir_entry_buf+1], '.'
    jne .store_entry
    cmp byte [dir_entry_buf+2], ' '
    je .scan_entries

.store_entry:
    mov eax, [files_nent]
    imul eax, eax, 16
    add eax, files_list
    mov edi, eax
    mov esi, dir_entry_buf
    mov ecx, 16
    rep movsb
    inc dword [files_nent]
    jmp .scan_entries
.done:
    popad
    ret

draw_files_client:
    pushad
    mov edx, C_BLUE
    cmp dword [theme_idx], 8
    jne .fl_path_col
    cmp dword [mac_dark_mode], 0
    je .fl_path_col
    mov edx, C_LCYAN
.fl_path_col:
    mov eax, [cli_x]
    mov ebx, [cli_y]
    mov esi, path
    call draw_string

    mov eax, [cli_x]
    mov ebx, [cli_y]
    add ebx, ROW_H
    mov ecx, [cli_w]
    mov edx, [cli_h]
    sub edx, ROW_H + ROW_H
    mov esi, C_WHITE
    cmp dword [theme_idx], 8
    jne .fl_bg_ok
    cmp dword [mac_dark_mode], 0
    je .fl_bg_ok
    mov esi, 255
.fl_bg_ok:
    call fill_rect
    mov eax, [cli_x]
    mov ebx, [cli_y]
    add ebx, ROW_H
    mov ecx, [cli_w]
    mov edx, [cli_h]
    sub edx, ROW_H + ROW_H
    call draw_bevel_sunken

    mov eax, [cli_h]
    sub eax, ROW_H * 3 + 4
    jns .rows_pos
    xor eax, eax
.rows_pos:
    xor edx, edx
    mov ecx, ROW_H
    div ecx
    test eax, eax
    jnz .rows_ok
    mov eax, 1
.rows_ok:
    mov [files_vis_rows], eax

    mov eax, [files_sel]
    cmp eax, [files_scroll]
    jae .check_bot
    mov [files_scroll], eax
.check_bot:
    mov eax, [files_sel]
    mov ebx, [files_scroll]
    add ebx, [files_vis_rows]
    cmp eax, ebx
    jb .draw_rows
    mov eax, [files_sel]
    sub eax, [files_vis_rows]
    inc eax
    jns .bot_ok
    xor eax, eax
.bot_ok:
    mov [files_scroll], eax

.draw_rows:
    mov ecx, [files_nent]
    test ecx, ecx
    jz .empty

    xor ebx, ebx
.row_loop:
    cmp ebx, [files_vis_rows]
    jae .status
    mov eax, [files_scroll]
    add eax, ebx
    cmp eax, [files_nent]
    jae .status

    mov edx, [cli_y]
    add edx, ROW_H + 2
    mov ebp, ebx
    imul ebp, ROW_H
    add edx, ebp

    cmp eax, [files_sel]
    jne .not_sel

    push eax
    push ebx
    push edx            ; save row y
    mov eax, [cli_x]
    inc eax
    mov ebx, edx
    mov ecx, [cli_w]
    sub ecx, 2
    mov edx, ROW_H
    mov esi, C_NAVY
    call fill_rect
    pop edx             ; restore row y
    pop ebx
    pop eax
    mov dword [f_col], C_WHITE
    jmp .fmt
.not_sel:
    mov dword [f_col], C_BLACK
    cmp dword [theme_idx], 8
    jne .fmt
    cmp dword [mac_dark_mode], 0
    je .fmt
    mov dword [f_col], C_WHITE

.fmt:
    imul eax, eax, 16
    add eax, files_list
    mov [f_ent_ptr], eax
    mov esi, eax
    mov edi, name83_fmt
    call format_83_name

    cmp byte [name83_fmt], 0
    jne .name_ok
    mov byte [name83_fmt], '?'
    mov byte [name83_fmt+1], 0
.name_ok:

    ; draw icon (folder yellow, file white)
    push eax
    push ebx
    push edx
    mov eax, [cli_x]
    add eax, 4
    mov ebx, edx
    add ebx, 2
    mov esi, [f_ent_ptr]
    test byte [esi+11], 0x10
    jz .draw_file_icon
    call draw_dir_icon
    jmp .icon_done
.draw_file_icon:
    call draw_file_icon
.icon_done:
    pop edx
    pop ebx
    pop eax

    mov eax, [cli_x]
    add eax, 18
    push ebx
    mov ebx, edx
    mov esi, name83_fmt
    mov edx, [f_col]
    call draw_string
    pop ebx

    mov esi, [f_ent_ptr]
    test byte [esi+11], 0x10
    jz .next_row

    mov eax, [cli_x]
    add eax, 18
    mov esi, name83_fmt
.slen:
    cmp byte [esi], 0
    je .slash_pos
    add eax, CHAR_W
    inc esi
    jmp .slen
.slash_pos:
    push ebx
    mov ebx, edx
    mov ecx, '/'
    mov edx, [f_col]
    call draw_char
    pop ebx

.next_row:
    inc ebx
    jmp .row_loop

.empty:
    mov eax, [cli_x]
    add eax, 4
    mov ebx, [cli_y]
    add ebx, ROW_H + 4
    mov esi, str_empty
    mov edx, C_GRAY
    call draw_string

.status:
    mov eax, [cli_x]
    mov ebx, [cli_y]
    add ebx, [cli_h]
    sub ebx, ROW_H - 1
    mov esi, str_files_hint
    mov edx, C_BLACK
    cmp dword [theme_idx], 8
    jne .fl_st_col
    cmp dword [mac_dark_mode], 0
    je .fl_st_col
    mov edx, C_SILVER
.fl_st_col:
    call draw_string

    ; Clickable [Pin] and [Wall] buttons on the right of Files status row
    mov eax, [cli_x]
    add eax, [cli_w]
    sub eax, 68
    mov ebx, [cli_y]
    add ebx, [cli_h]
    sub ebx, ROW_H
    mov ecx, 30
    mov edx, 11
    mov esi, C_BLUE
    call fill_rect
    add eax, 5
    add ebx, 2
    mov esi, str_btn_pin
    mov edx, C_WHITE
    call draw_string

    mov eax, [cli_x]
    add eax, [cli_w]
    sub eax, 34
    mov ebx, [cli_y]
    add ebx, [cli_h]
    sub ebx, ROW_H
    mov ecx, 34
    mov edx, 11
    mov esi, C_GREEN
    call fill_rect
    add eax, 4
    add ebx, 2
    mov esi, str_btn_wall
    mov edx, C_WHITE
    call draw_string
    popad
    ret

; draw_dir_icon: eax=x, ebx=y
draw_dir_icon:
    pushad
    mov [ic_x], eax
    mov [ic_y], ebx
    ; back/tab
    mov eax, [ic_x]
    mov ebx, [ic_y]
    mov ecx, 6
    mov edx, 2
    mov esi, C_YELLOW
    call fill_rect
    ; body
    mov eax, [ic_x]
    mov ebx, [ic_y]
    add ebx, 1
    mov ecx, 10
    mov edx, 7
    mov esi, C_YELLOW
    call fill_rect
    ; inner shadow line
    mov eax, [ic_x]
    add eax, 1
    mov ebx, [ic_y]
    add ebx, 3
    mov ecx, 8
    mov edx, 1
    mov esi, C_OLIVE
    call fill_rect
    popad
    ret

; draw_file_icon: eax=x, ebx=y
draw_file_icon:
    pushad
    mov [ic_x], eax
    mov [ic_y], ebx
    ; paper
    mov eax, [ic_x]
    add eax, 1
    mov ebx, [ic_y]
    mov ecx, 8
    mov edx, 9
    mov esi, C_WHITE
    call fill_rect
    ; border
    mov eax, [ic_x]
    add eax, 1
    mov ebx, [ic_y]
    mov ecx, 8
    mov edx, 1
    mov esi, C_SILVER
    call fill_rect
    mov eax, [ic_x]
    add eax, 1
    mov ebx, [ic_y]
    add ebx, 8
    mov ecx, 8
    mov edx, 1
    mov esi, C_SILVER
    call fill_rect
    ; folded corner
    mov eax, [ic_x]
    add eax, 7
    mov ebx, [ic_y]
    mov ecx, 2
    mov edx, 2
    mov esi, C_SILVER
    call fill_rect
    ; text lines
    mov eax, [ic_x]
    add eax, 3
    mov ebx, [ic_y]
    add ebx, 3
    mov ecx, 4
    mov edx, 1
    mov esi, C_GRAY
    call fill_rect
    mov eax, [ic_x]
    add eax, 3
    mov ebx, [ic_y]
    add ebx, 5
    mov ecx, 4
    mov edx, 1
    mov esi, C_GRAY
    call fill_rect
    popad
    ret

format_83_name_to:
    push eax
    push ecx
    push edx
    push esi
    push edi

    xor edx, edx
.copy_base:
    mov al, [esi+edx]
    cmp al, 0
    je .base_done
    cmp al, ' '
    je .base_done
    mov [edi], al
    inc edi
    inc edx
    cmp edx, 8
    jb .copy_base
.base_done:
    cmp byte [esi+8], 0
    je .finish
    cmp byte [esi+8], ' '
    je .finish
    mov byte [edi], '.'
    inc edi
    xor edx, edx
.copy_ext:
    mov al, [esi+8+edx]
    cmp al, 0
    je .finish
    cmp al, ' '
    je .finish
    mov [edi], al
    inc edi
    inc edx
    cmp edx, 3
    jb .copy_ext
.finish:
    mov byte [edi], 0

    pop edi
    pop esi
    pop edx
    pop ecx
    pop eax
    ret

format_83_name:
    push eax
    push ecx
    push edx
    push esi
    push edi

    xor edx, edx
.copy_base:
    mov al, [esi+edx]
    cmp al, 0
    je .base_done
    cmp al, ' '
    je .base_done
    mov [edi], al
    inc edi
    inc edx
    cmp edx, 8
    jb .copy_base
.base_done:
    cmp byte [esi+8], 0
    je .finish
    cmp byte [esi+8], ' '
    je .finish
    mov byte [edi], '.'
    inc edi
    xor edx, edx
.copy_ext:
    mov al, [esi+8+edx]
    cmp al, 0
    je .finish
    cmp al, ' '
    je .finish
    mov [edi], al
    inc edi
    inc edx
    cmp edx, 3
    jb .copy_ext
.finish:
    mov byte [edi], 0

    pop edi
    pop esi
    pop edx
    pop ecx
    pop eax
    ret

files_key:
    cmp eax, 0x148
    je .up
    cmp eax, 0x48
    je .up
    cmp eax, 0x150
    je .down
    cmp eax, 0x50
    je .down
    cmp eax, 10
    je .open
    cmp eax, 13
    je .open
    cmp eax, 8
    je .parent
    cmp eax, 'p'
    je .pin
    cmp eax, 'P'
    je .pin
    cmp eax, 'b'
    je .wall
    cmp eax, 'B'
    je .wall
    ret
.pin:
    call dock_toggle_selected_file
    mov dword [dirty], 1
    ret
.wall:
    call wall_set_from_files
    mov dword [dirty], 1
    ret
.up:
    cmp dword [files_sel], 0
    je .done
    dec dword [files_sel]
.done:
    ret
.down:
    mov eax, [files_nent]
    test eax, eax
    jz .done
    dec eax
    cmp [files_sel], eax
    jae .done
    inc dword [files_sel]
    ret
.parent:
    cmp byte [path], '/'
    jne .go_dotdot
    cmp byte [path+1], 0
    je .done
.go_dotdot:
    mov esi, parent_path
    call files_enter_name
    ret
.open:
    call files_open_selected
    ret

files_open_selected:
    pushad
    mov eax, [files_nent]
    test eax, eax
    jz .done
    mov eax, [files_sel]
    imul eax, eax, 16
    add eax, files_list
    mov [f_ent_ptr], eax

    mov esi, eax
    mov edi, name83_fmt
    call format_83_name

    mov esi, [f_ent_ptr]
    test byte [esi+11], 0x10
    jnz .is_dir

    mov esi, name83_fmt
    call is_app_ext
    test eax, eax
    jnz .run_app

    mov esi, name83_fmt
    call is_bmp_ext
    test eax, eax
    jnz .open_bmp

    mov esi, name83_fmt
    call is_spg_ext
    test eax, eax
    jnz .open_spg

    mov esi, name83_fmt
    call notes_open_file
    mov eax, T_NOTES
    call show_window
    jmp .done

.open_bmp:
    mov esi, name83_fmt
    call paint_open_file
    mov eax, T_PAINT
    call show_window
    jmp .done

.open_spg:
    mov eax, T_TERM
    call show_window
    call term_cls_screen
    call redraw
    mov esi, name83_fmt
    call spg_launch
    call term_prompt
    mov dword [dirty], 1
    jmp .done

.run_app:
    mov esi, name83_fmt
    call app_launch
    jmp .done

.is_dir:
    mov esi, name83_fmt
    call files_enter_name
.done:
    popad
    ret

files_enter_name:
    pushad
    mov [fe_name_ptr], esi
    mov ebx, esi
    SPH_CALL API_CHDIR
    cmp eax, -1
    je .done

    mov esi, [fe_name_ptr]
    cmp byte [esi], '/'
    jne .chk_dotdot
    cmp byte [esi+1], 0
    jne .abs_copy
    mov byte [path], '/'
    mov byte [path+1], 0
    jmp .reload

.abs_copy:
    mov edi, path
    mov ecx, 125
.cp_abs:
    lodsb
    stosb
    test al, al
    jz .reload
    dec ecx
    jnz .cp_abs
    mov byte [edi], 0
    jmp .reload

.chk_dotdot:
    cmp byte [esi], '.'
    jne .push_dir
    cmp byte [esi+1], '.'
    jne .push_dir
    cmp byte [esi+2], 0
    jne .push_dir

    mov edi, path
    xor ecx, ecx
.scan_p:
    cmp byte [edi+ecx], 0
    je .pop_p
    inc ecx
    jmp .scan_p
.pop_p:
    dec ecx
    jle .set_root
    cmp byte [edi+ecx], '/'
    je .cut_here
    jmp .pop_p
.cut_here:
    mov byte [edi+ecx], 0
    jmp .reload
.set_root:
    mov byte [path], '/'
    mov byte [path+1], 0
    jmp .reload

.push_dir:
    mov edi, path
    xor ecx, ecx
.end_p:
    cmp byte [edi+ecx], 0
    je .append_p
    inc ecx
    jmp .end_p
.append_p:
    cmp ecx, 1
    je .no_slash
    mov byte [edi+ecx], '/'
    inc ecx
.no_slash:
    mov esi, [fe_name_ptr]
.cp_d:
    lodsb
    test al, al
    jz .end_cp_d
    cmp ecx, 124
    jae .end_cp_d
    mov [edi+ecx], al
    inc ecx
    jmp .cp_d
.end_cp_d:
    mov byte [edi+ecx], 0

.reload:
    call files_load_dir
.done:
    popad
    ret

notes_open_file:
    pushad
    mov edi, notes_cur_file
    mov ecx, 63
.cp:
    lodsb
    stosb
    test al, al
    jz .read
    dec ecx
    jnz .cp
    mov byte [edi], 0

.read:
    mov ebx, notes_cur_file
    mov ecx, notes_buf
    mov edx, NOTES_MAX - 1
    SPH_CALL API_READFILE
    cmp eax, -1
    je .empty
    mov [notes_len], eax
    mov byte [notes_buf+eax], 0
    jmp .set_state
.empty:
    mov dword [notes_len], 0
    mov byte [notes_buf], 0
.set_state:
    mov dword [notes_loaded], 1
    mov dword [notes_cur], 0
    mov dword [notes_scroll], 0
    mov dword [notes_xoff], 0
    mov byte [notes_modified], 0
    popad
    ret

notes_key:
    cmp eax, 0x0E                   ; Ctrl+N
    je .new_note
    cmp eax, 0x14B                  ; Left
    je .left
    cmp eax, 0x14D                  ; Right
    je .right
    cmp eax, 0x148                  ; Up
    je .up
    cmp eax, 0x150                  ; Down
    je .down
    cmp eax, 0x147                  ; Home
    je .home
    cmp eax, 0x14F                  ; End
    je .endk
    cmp eax, 0x149                  ; PgUp
    je .pgup
    cmp eax, 0x151                  ; PgDn
    je .pgdn
    cmp eax, 0x153                  ; Delete
    je .del
    cmp eax, 8                      ; Backspace
    je .bs
    cmp eax, 13                     ; Enter
    je .enter
    cmp eax, 10
    je .enter
    cmp eax, 32
    jb .done
    cmp eax, 126
    ja .done
    call notes_insert_char
    call notes_ensure_visible
    ret

.new_note:
    mov dword [notes_len], 0
    mov dword [notes_cur], 0
    mov dword [notes_scroll], 0
    mov dword [notes_xoff], 0
    mov dword [notes_modified], 0
    mov byte [notes_buf], 0
    ret
.left:
    cmp dword [notes_cur], 0
    je .done
    dec dword [notes_cur]
    call notes_ensure_visible
    ret
.right:
    mov eax, [notes_cur]
    cmp eax, [notes_len]
    jae .done
    inc dword [notes_cur]
    call notes_ensure_visible
    ret
.up:
    call notes_move_up
    call notes_ensure_visible
    ret
.down:
    call notes_move_down
    call notes_ensure_visible
    ret
.home:
    call notes_move_home
    call notes_ensure_visible
    ret
.endk:
    call notes_move_end
    call notes_ensure_visible
    ret
.pgup:
    mov ecx, 8
.pu_l:
    call notes_move_up
    dec ecx
    jnz .pu_l
    call notes_ensure_visible
    ret
.pgdn:
    mov ecx, 8
.pd_l:
    call notes_move_down
    dec ecx
    jnz .pd_l
    call notes_ensure_visible
    ret
.del:
    call notes_delete_at_cur
    call notes_ensure_visible
    ret
.bs:
    cmp dword [notes_cur], 0
    je .done
    dec dword [notes_cur]
    call notes_delete_at_cur
    call notes_ensure_visible
    ret
.enter:
    mov eax, 10
    call notes_insert_char
    call notes_ensure_visible
.done:
    ret

; --- Sphera Pad helpers (cursor movement / editing) ---
notes_get_line_col:
    ; out: eax=line, ebx=col
    push ecx
    push edx
    xor eax, eax
    xor ebx, ebx
    xor ecx, ecx
.l:
    cmp ecx, [notes_cur]
    jae .d
    cmp byte [notes_buf+ecx], 10
    jne .ch
    inc eax
    xor ebx, ebx
    jmp .n
.ch:
    inc ebx
.n:
    inc ecx
    jmp .l
.d:
    pop edx
    pop ecx
    ret

notes_move_home:
    push eax
    mov eax, [notes_cur]
.h:
    test eax, eax
    jz .s
    cmp byte [notes_buf+eax-1], 10
    je .s
    dec eax
    jmp .h
.s:
    mov [notes_cur], eax
    pop eax
    ret

notes_move_end:
    push eax
    mov eax, [notes_cur]
.e:
    cmp eax, [notes_len]
    jae .s
    cmp byte [notes_buf+eax], 10
    je .s
    inc eax
    jmp .e
.s:
    mov [notes_cur], eax
    pop eax
    ret

notes_move_up:
    pushad
    call notes_get_line_col
    test eax, eax
    jz .done
    dec eax
    xor ecx, ecx
    xor edx, edx
.find_line:
    cmp edx, eax
    je .in_line
    cmp ecx, [notes_len]
    jae .done
    cmp byte [notes_buf+ecx], 10
    jne .inc_c
    inc edx
.inc_c:
    inc ecx
    jmp .find_line
.in_line:
    xor esi, esi
.walk_col:
    cmp esi, ebx
    jae .set_cur
    cmp ecx, [notes_len]
    jae .set_cur
    cmp byte [notes_buf+ecx], 10
    je .set_cur
    inc ecx
    inc esi
    jmp .walk_col
.set_cur:
    mov [notes_cur], ecx
.done:
    popad
    ret

notes_move_down:
    pushad
    call notes_get_line_col
    inc eax
    xor ecx, ecx
    xor edx, edx
.find_line:
    cmp edx, eax
    je .in_line
    cmp ecx, [notes_len]
    jae .done
    cmp byte [notes_buf+ecx], 10
    jne .inc_c
    inc edx
.inc_c:
    inc ecx
    jmp .find_line
.in_line:
    xor esi, esi
.walk_col:
    cmp esi, ebx
    jae .set_cur
    cmp ecx, [notes_len]
    jae .set_cur
    cmp byte [notes_buf+ecx], 10
    je .set_cur
    inc ecx
    inc esi
    jmp .walk_col
.set_cur:
    mov [notes_cur], ecx
.done:
    popad
    ret

notes_insert_char:
    pushad
    mov ecx, [notes_len]
    cmp ecx, NOTES_MAX-2
    jae .done
    mov ebx, [notes_cur]
    mov esi, ecx
.shift:
    cmp esi, ebx
    jb .put
    mov dl, [notes_buf+esi]
    mov [notes_buf+esi+1], dl
    test esi, esi
    jz .put
    dec esi
    jmp .shift
.put:
    mov [notes_buf+ebx], al
    inc dword [notes_cur]
    inc dword [notes_len]
    mov ecx, [notes_len]
    mov byte [notes_buf+ecx], 0
    mov dword [notes_modified], 1
.done:
    popad
    ret

notes_delete_at_cur:
    pushad
    mov ebx, [notes_cur]
    mov ecx, [notes_len]
    cmp ebx, ecx
    jae .done
    mov esi, ebx
.shift:
    inc esi
    cmp esi, ecx
    jae .finish
    mov dl, [notes_buf+esi]
    mov [notes_buf+esi-1], dl
    jmp .shift
.finish:
    dec dword [notes_len]
    mov ecx, [notes_len]
    mov byte [notes_buf+ecx], 0
    mov dword [notes_modified], 1
.done:
    popad
    ret

notes_ensure_visible:
    pushad
    call notes_get_line_col         ; eax=line, ebx=col
    ; vertical
    cmp eax, [notes_scroll]
    jae .chk_bot
    mov [notes_scroll], eax
.chk_bot:
    mov ecx, [notes_scroll]
    add ecx, [notes_vis_rows]
    cmp eax, ecx
    jb .chk_left
    mov ecx, eax
    sub ecx, [notes_vis_rows]
    inc ecx
    mov [notes_scroll], ecx
.chk_left:
    ; horizontal (cols)
    cmp ebx, [notes_xoff]
    jae .chk_right
    mov [notes_xoff], ebx
.chk_right:
    mov ecx, [notes_xoff]
    add ecx, [notes_vis_cols]
    cmp ebx, ecx
    jb .done
    mov ecx, ebx
    sub ecx, [notes_vis_cols]
    inc ecx
    mov [notes_xoff], ecx
.done:
    popad
    ret

load_notes_if_needed:
    cmp dword [notes_loaded], 0
    jne .done
    mov esi, notes_cur_file
    call notes_open_file
.done:
    ret

save_notes:
    pushad
    mov ebx, notes_cur_file
    mov ecx, notes_buf
    mov edx, [notes_len]
    SPH_CALL API_WRITEFILE
    mov byte [notes_modified], 0
    popad
    ret

setup_key:
    cmp eax, '1'
    jb .chk_t
    cmp eax, '9'
    ja .chk_t
    sub eax, '1'
    mov [theme_idx], eax
    call palette_set
    call save_theme_cfg
    mov dword [dirty], 1
    ret
.chk_t:
    cmp eax, 't'
    je .cycle
    cmp eax, 'T'
    je .cycle
    cmp eax, 'x'
    je .clr_wall
    cmp eax, 'X'
    je .clr_wall
    cmp eax, '0'
    je .clr_wall
    cmp eax, 0x14B                  ; Left
    je .as_left
    cmp eax, 'a'
    je .as_left
    cmp eax, 'A'
    je .as_left
    cmp eax, 0x14D                  ; Right
    je .as_right
    cmp eax, 'd'
    je .as_right
    cmp eax, 'D'
    je .as_right
    cmp eax, 9                      ; Tab
    je .as_right
    cmp eax, 0x148                  ; Up
    je .as_up
    cmp eax, 'w'
    je .as_up
    cmp eax, 'W'
    je .as_up
    cmp eax, 0x150                  ; Down
    je .as_down
    cmp eax, 's'
    je .as_down
    cmp eax, 'S'
    je .as_down
    cmp eax, 32                     ; Space
    je .as_toggle
    cmp eax, 13                     ; Enter
    je .as_toggle
    cmp eax, 10
    je .as_toggle
    ret
.as_left:
    mov eax, [autostart_sel]
    test eax, eax
    jnz .as_l_dec
    mov eax, 6
.as_l_dec:
    dec eax
    mov [autostart_sel], eax
    mov dword [dirty], 1
    ret
.as_right:
    mov eax, [autostart_sel]
    inc eax
    cmp eax, 6
    jb .as_r_ok
    xor eax, eax
.as_r_ok:
    mov [autostart_sel], eax
    mov dword [dirty], 1
    ret
.as_up:
    mov eax, [autostart_sel]
    sub eax, 3
    jns .as_u_ok
    add eax, 6
.as_u_ok:
    mov [autostart_sel], eax
    mov dword [dirty], 1
    ret
.as_down:
    mov eax, [autostart_sel]
    add eax, 3
    cmp eax, 6
    jb .as_d_ok
    sub eax, 6
.as_d_ok:
    mov [autostart_sel], eax
    mov dword [dirty], 1
    ret
.as_toggle:
    mov ecx, [autostart_sel]
    mov edx, 1
    shl edx, cl
    xor [autostart_mask], edx
    call save_autostart_cfg
    mov dword [dirty], 1
    ret
.clr_wall:
    mov dword [wall_enabled], 0
    call save_wall_cfg
    call palette_set
    mov dword [dirty], 1
    ret

.cycle:
    mov eax, [theme_idx]
    inc eax
    cmp eax, 9
    jb .cyc_ok
    xor eax, eax
.cyc_ok:
    mov [theme_idx], eax
    call palette_set
    call save_theme_cfg
    mov dword [dirty], 1
    ret

; EDI = top window ptr
setup_mouse_click:
    pushad
    mov eax, [mouse_x]
    sub eax, [edi+W_X]
    sub eax, BORDER_W               ; rx
    mov ebx, [mouse_y]
    sub ebx, [edi+W_Y]
    sub ebx, BORDER_W + TITLE_H     ; ry

    cmp ebx, 162
    jge .chk_autostart
    ; 3 rows x 3 cols: ry in 68..83, 88..103, 108..123; rx in 4..69, 74..139, 144..209
    cmp ebx, 68
    jl .done
    sub ebx, 68
    mov esi, eax                    ; save rx
    mov eax, ebx
    xor edx, edx
    mov ecx, 20
    div ecx                         ; eax = row, edx = offset in row
    cmp eax, 3
    jae .done
    cmp edx, 16
    jae .done
    imul ecx, eax, 3                ; ecx = row * 3

    mov eax, esi
    cmp eax, 4
    jl .done
    cmp eax, 70
    jl .hit
    cmp eax, 74
    jl .done
    cmp eax, 140
    jl .col1
    cmp eax, 144
    jl .done
    cmp eax, 210
    jge .done
    add ecx, 2
    jmp .hit
.col1:
    inc ecx
.hit:
    mov [theme_idx], ecx
    call palette_set
    call save_theme_cfg
    mov dword [dirty], 1
    jmp .done

.chk_autostart:
    ; Check 2 rows x 3 cols at ry = 162..176 and 180..194, rx = 4..69, 74..139, 144..209
    cmp ebx, 162
    jl .done
    sub ebx, 162
    mov esi, eax                    ; save rx
    mov eax, ebx
    xor edx, edx
    mov ecx, 18
    div ecx                         ; eax = row, edx = offset
    cmp eax, 2
    jae .done
    cmp edx, 15
    jae .done
    imul eax, 3
    mov ecx, eax                    ; base index = row * 3

    mov eax, esi
    cmp eax, 4
    jl .done
    sub eax, 4
    xor edx, edx
    mov esi, 70
    div esi                         ; eax = col, edx = offset
    cmp eax, 3
    jae .done
    cmp edx, 66
    jae .done
    add ecx, eax                    ; ecx = 0..5

    mov edx, 1
    shl edx, cl
    xor [autostart_mask], edx
    call save_autostart_cfg
    mov dword [dirty], 1
.done:
    popad
    ret

save_autostart_cfg:
    pushad
    mov dword [auto_cfg_buf + 0], 0x54554153 ; 'SAUT'
    mov eax, [autostart_mask]
    mov [auto_cfg_buf + 4], eax
    mov ebx, root_path
    SPH_CALL API_CHDIR
    mov ebx, str_auto_cfg
    mov ecx, auto_cfg_buf
    mov edx, 8
    SPH_CALL API_WRITEFILE
    mov ebx, path
    SPH_CALL API_CHDIR
    popad
    ret

load_autostart_cfg:
    pushad
    mov ebx, root_path
    SPH_CALL API_CHDIR
    mov ebx, str_auto_cfg
    mov ecx, auto_cfg_buf
    mov edx, 8
    SPH_CALL API_READFILE
    push eax
    mov ebx, path
    SPH_CALL API_CHDIR
    pop eax
    cmp eax, 8
    jl .done
    cmp dword [auto_cfg_buf + 0], 0x54554153
    jne .done
    mov eax, [auto_cfg_buf + 4]
    and eax, 63
    mov [autostart_mask], eax
.done:
    popad
    ret

save_theme_cfg:
    pushad
    mov dword [theme_cfg_buf + 0], 0x4D485453 ; 'STHM'
    mov eax, [theme_idx]
    mov [theme_cfg_buf + 4], eax
    mov eax, [mac_dark_mode]
    mov [theme_cfg_buf + 8], eax
    mov ebx, root_path
    SPH_CALL API_CHDIR
    mov ebx, str_theme_cfg
    mov ecx, theme_cfg_buf
    mov edx, 12
    SPH_CALL API_WRITEFILE
    mov ebx, path
    SPH_CALL API_CHDIR
    popad
    ret

load_theme_cfg:
    pushad
    mov ebx, root_path
    SPH_CALL API_CHDIR
    mov ebx, str_theme_cfg
    mov ecx, theme_cfg_buf
    mov edx, 12
    SPH_CALL API_READFILE
    push eax
    mov ebx, path
    SPH_CALL API_CHDIR
    pop eax
    cmp eax, 8
    jl .done
    cmp dword [theme_cfg_buf + 0], 0x4D485453
    jne .done
    mov edx, [theme_cfg_buf + 4]
    cmp edx, 9
    jae .done
    mov [theme_idx], edx
    cmp eax, 12
    jl .done
    mov eax, [theme_cfg_buf + 8]
    and eax, 1
    mov [mac_dark_mode], eax
.done:
    popad
    ret

str_winpos_cfg  db 'WINPOS.CFG', 0
winpos_cfg_buf  times 132 db 0

save_winpos_cfg:
    pushad
    mov dword [winpos_cfg_buf], 0x534F5057 ; 'WPOS'
    mov esi, def_rects
    mov edi, winpos_cfg_buf + 4
    mov ecx, 32
    rep movsd
    mov ebx, root_path
    SPH_CALL API_CHDIR
    mov ebx, str_winpos_cfg
    mov ecx, winpos_cfg_buf
    mov edx, 132
    SPH_CALL API_WRITEFILE
    mov ebx, path
    SPH_CALL API_CHDIR
    popad
    ret

load_winpos_cfg:
    pushad
    mov ebx, root_path
    SPH_CALL API_CHDIR
    mov ebx, str_winpos_cfg
    mov ecx, winpos_cfg_buf
    mov edx, 132
    SPH_CALL API_READFILE
    push eax
    mov ebx, path
    SPH_CALL API_CHDIR
    pop eax
    cmp eax, 132
    jl .done
    cmp dword [winpos_cfg_buf], 0x534F5057
    jne .done
    xor ecx, ecx
.chk_lp:
    cmp ecx, 8
    jae .copy_ok
    mov eax, ecx
    shl eax, 4
    mov ebx, [winpos_cfg_buf + 4 + eax + 8]  ; W
    cmp ebx, 60
    jl .done
    cmp ebx, SCR_W
    jg .done
    mov ebx, [winpos_cfg_buf + 4 + eax + 12] ; H
    cmp ebx, 40
    jl .done
    cmp ebx, SCR_H
    jg .done
    inc ecx
    jmp .chk_lp
.copy_ok:
    mov esi, winpos_cfg_buf + 4
    mov edi, def_rects
    mov ecx, 32
    rep movsd
.done:
    popad
    ret

; -----------------------------------------------------------------------------
; Paint логика
; -----------------------------------------------------------------------------
paint_init:
    pushad
    mov dword [paint_w], PAINT_DEF_W
    mov dword [paint_h], PAINT_DEF_H
    mov dword [paint_has_bmp], 0
    mov byte [paint_edit_mode], 0
    mov byte [paint_custom_col], 0
    mov edi, paint_buf
    mov ecx, PAINT_DEF_W * PAINT_DEF_H
    mov al, C_WHITE
    rep stosb
    mov dword [paint_col_idx], 0
    mov dword [paint_cx], PAINT_DEF_W / 2
    mov dword [paint_cy], PAINT_DEF_H / 2
    mov dword [paint_status_ptr], str_paint_hint
    popad
    ret

paint_clear_canvas:
    pushad
    mov ecx, [paint_w]
    imul ecx, [paint_h]
    mov edi, paint_buf
    mov al, C_WHITE
    rep stosb
    mov dword [paint_status_ptr], str_paint_hint
    popad
    ret

paint_open_file:
    ; ESI = имя файла (0-терминированная строка)
    pushad
    mov edi, paint_fname
    xor ecx, ecx
.cp:
    lodsb
    stosb
    test al, al
    jz .copied
    inc ecx
    cmp ecx, 31
    jb .cp
    mov byte [edi], 0
.copied:
    mov [paint_fname_len], ecx
    mov byte [paint_edit_mode], 0
    call paint_load_file
    popad
    ret

paint_load_file:
    pushad
    cmp byte [paint_fname], 0
    je .err_read

    mov ebx, paint_fname
    mov ecx, paint_file_buf
    mov edx, 70000
    SPH_CALL API_READFILE
    cmp eax, 54
    jl .err_read

    ; Проверка 'BM', 8 bpp, BI_RGB = 0
    cmp word [paint_file_buf], 0x4D42
    jne .err_fmt
    cmp word [paint_file_buf + 0x1C], 8
    jne .err_fmt
    cmp dword [paint_file_buf + 0x1E], 0
    jne .err_fmt

    mov eax, [paint_file_buf + 0x12] ; width
    test eax, eax
    jz .err_fmt
    cmp eax, PAINT_MAX_W
    ja .err_fmt
    mov ebx, [paint_file_buf + 0x16] ; height
    cmp ebx, 1
    jl .err_fmt
    cmp ebx, PAINT_MAX_H
    ja .err_fmt

    mov [paint_w], eax
    mov [paint_h], ebx

    ; Сохраняем палитру BMP (256 * BGR0) в paint_bmp_pal
    mov edi, paint_bmp_pal
    mov ecx, 256
    xor eax, eax
    rep stosd

    mov esi, paint_file_buf + 14
    add esi, [paint_file_buf + 0x0E]
    mov eax, [paint_file_buf + 0x0A]
    sub eax, 14
    sub eax, [paint_file_buf + 0x0E]
    jbe .pal_done
    shr eax, 2
    cmp eax, 256
    jbe .pal_cnt_ok
    mov eax, 256
.pal_cnt_ok:
    mov ecx, eax
    mov edi, paint_bmp_pal
    rep movsd

    ; Программируем VGA DAC: для темы macOS (8) только 16..231 (216 цветов),
    ; чтобы не затирать DAC 232..255 (небо, волны и UI macOS); иначе 16..255 (240)
    mov esi, paint_bmp_pal
    mov dx, 0x3C8
    mov al, 16
    out dx, al
    mov dx, 0x3C9
    mov ecx, 240
    cmp dword [theme_idx], 8
    jne .dac_cnt_ok
    mov ecx, 216
.dac_cnt_ok:
.dac_loop:
    mov al, [esi + 2]
    shr al, 2
    out dx, al
    mov al, [esi + 1]
    shr al, 2
    out dx, al
    mov al, [esi + 0]
    shr al, 2
    out dx, al
    add esi, 4
    loop .dac_loop
.pal_done:

    ; Вычисленный stride = (paint_w + 3) & ~3
    mov edx, [paint_w]
    add edx, 3
    and edx, ~3

    mov ebp, paint_file_buf
    add ebp, [paint_file_buf + 0x0A] ; начало пикселей в BMP

    ; Копируем строки снизу вверх (BMP bottom-up -> paint_buf top-down)
    xor ebx, ebx                    ; y = 0 .. paint_h - 1
.row_loop:
    cmp ebx, [paint_h]
    jae .rows_done
    mov eax, [paint_h]
    dec eax
    sub eax, ebx                    ; bmp_row = h - 1 - y
    imul eax, edx
    lea esi, [ebp + eax]

    mov edi, ebx
    imul edi, [paint_w]
    add edi, paint_buf

    mov ecx, [paint_w]
.px_loop:
    lodsb
    cmp dword [theme_idx], 8
    jne .px_240
    cmp al, 216
    jb .c_ok
    mov al, 215
    jmp .c_ok
.px_240:
    cmp al, 240
    jb .c_ok
    mov al, 239
.c_ok:
    add al, 16
    stosb
    loop .px_loop

    inc ebx
    jmp .row_loop

.rows_done:
    mov dword [paint_has_bmp], 1
    mov byte [paint_custom_col], 0
    mov eax, [paint_w]
    shr eax, 1
    mov [paint_cx], eax
    mov eax, [paint_h]
    shr eax, 1
    mov [paint_cy], eax
    mov dword [paint_status_ptr], str_paint_ok_open
    mov dword [dirty], 1
    popad
    ret

.err_read:
    mov dword [paint_status_ptr], str_paint_err_read
    mov dword [dirty], 1
    popad
    ret

.err_fmt:
    mov dword [paint_status_ptr], str_paint_err_fmt
    mov dword [dirty], 1
    popad
    ret

; Подготавливает таблицу paint_gui_to_bmp[0..15] и палитру для сохранения BMP
paint_prepare_save_pal:
    pushad
    cmp dword [paint_has_bmp], 0
    jne .match_existing

    ; Новый рисунок: записываем текущую тему GUI (0..15) в paint_bmp_pal
    mov edi, paint_bmp_pal
    mov ecx, 256
    xor eax, eax
    rep stosd

    mov eax, [theme_idx]
    cmp eax, 9
    jb .t_ok
    xor eax, eax
.t_ok:
    imul eax, 48
    lea esi, [theme_pals + eax]
    mov edi, paint_bmp_pal
    xor ecx, ecx
.fill_gui_pal:
    mov al, [esi + 2]               ; B (6-bit -> 8-bit)
    shl al, 2
    mov [edi + 0], al
    mov al, [esi + 1]               ; G
    shl al, 2
    mov [edi + 1], al
    mov al, [esi + 0]               ; R
    shl al, 2
    mov [edi + 2], al
    mov byte [edi + 3], 0
    mov [paint_gui_to_bmp + ecx], cl
    add esi, 3
    add edi, 4
    inc ecx
    cmp ecx, 16
    jb .fill_gui_pal
    popad
    ret

.match_existing:
    ; Загружен BMP: для цветов кисти 0..15 ищем ближайший индекс в paint_bmp_pal[0..239]
    mov eax, [theme_idx]
    cmp eax, 9
    jb .t_ok2
    xor eax, eax
.t_ok2:
    imul eax, 48
    lea ebp, [theme_pals + eax]
    xor ecx, ecx                    ; GUI color index 0..15
.gui_col_loop:
    cmp ecx, 16
    jae .done
    mov eax, ecx
    imul eax, 3
    movzx esi, byte [ebp + eax + 0]
    shl esi, 2                      ; R_gui
    movzx edi, byte [ebp + eax + 1]
    shl edi, 2                      ; G_gui
    movzx edx, byte [ebp + eax + 2]
    shl edx, 2                      ; B_gui

    push ecx
    push ebp
    mov dword [paint_best_dist], 0x7FFFFFFF
    mov byte [paint_best_idx], 0
    xor ebx, ebx                    ; BMP palette index 0..239
.pal_search:
    cmp dword [theme_idx], 8
    jne .ps_240
    cmp ebx, 216
    jmp .ps_chk
.ps_240:
    cmp ebx, 240
.ps_chk:
    jae .pal_found

    mov eax, ebx
    shl eax, 2
    movzx ecx, byte [paint_bmp_pal + eax + 2] ; R_bmp
    sub ecx, esi
    imul ecx, ecx
    mov ebp, ecx

    movzx ecx, byte [paint_bmp_pal + eax + 1] ; G_bmp
    sub ecx, edi
    imul ecx, ecx
    add ebp, ecx

    movzx ecx, byte [paint_bmp_pal + eax + 0] ; B_bmp
    sub ecx, edx
    imul ecx, ecx
    add ebp, ecx

    cmp ebp, [paint_best_dist]
    jae .pal_next
    mov [paint_best_dist], ebp
    mov [paint_best_idx], bl
.pal_next:
    inc ebx
    jmp .pal_search
.pal_found:
    pop ebp
    pop ecx
    mov al, [paint_best_idx]
    mov [paint_gui_to_bmp + ecx], al
    inc ecx
    jmp .gui_col_loop
.done:
    popad
    ret

paint_save_file:
    pushad
    cmp byte [paint_fname], 0
    je .err_save

    call paint_prepare_save_pal

    ; stride = (paint_w + 3) & ~3
    mov edx, [paint_w]
    add edx, 3
    and edx, ~3

    mov eax, edx
    imul eax, [paint_h]             ; img_size
    mov ebx, eax
    add ebx, 1078                   ; total_size = 54 + 1024 + img_size
    cmp ebx, 70000
    ja .err_save
    mov [paint_save_total], ebx
    mov [paint_save_imgsz], eax

    ; Обнуляем 54-байтный заголовок BMP
    mov edi, paint_file_buf
    mov ecx, 54
    xor al, al
    rep stosb

    ; BITMAPFILEHEADER + BITMAPINFOHEADER
    mov word [paint_file_buf + 0x00], 0x4D42 ; 'BM'
    mov eax, [paint_save_total]
    mov [paint_file_buf + 0x02], eax
    mov dword [paint_file_buf + 0x0A], 1078
    mov dword [paint_file_buf + 0x0E], 40
    mov eax, [paint_w]
    mov [paint_file_buf + 0x12], eax
    mov eax, [paint_h]
    mov [paint_file_buf + 0x16], eax
    mov word [paint_file_buf + 0x1A], 1
    mov word [paint_file_buf + 0x1C], 8
    mov dword [paint_file_buf + 0x1E], 0
    mov eax, [paint_save_imgsz]
    mov [paint_file_buf + 0x22], eax

    ; Палитра 256 * BGR0
    mov esi, paint_bmp_pal
    mov edi, paint_file_buf + 54
    mov ecx, 256
    rep movsd

    ; Пиксели снизу вверх (y = paint_h - 1 .. 0)
    mov edi, paint_file_buf + 1078
    xor ebx, ebx                    ; dst row 0 .. paint_h - 1
.save_row:
    cmp ebx, [paint_h]
    jae .write_disk
    mov eax, [paint_h]
    dec eax
    sub eax, ebx                    ; src y = h - 1 - dst_row
    imul eax, [paint_w]
    lea esi, [paint_buf + eax]

    mov ecx, [paint_w]
.save_px:
    lodsb
    cmp al, 16
    jb .map_gui
    sub al, 16
    jmp .store_px
.map_gui:
    movzx eax, al
    mov al, [paint_gui_to_bmp + eax]
.store_px:
    stosb
    loop .save_px

    ; Выравнивание строки на 4 байта
    mov ecx, edx
    sub ecx, [paint_w]
    jz .next_save_row
    xor al, al
    rep stosb
.next_save_row:
    inc ebx
    jmp .save_row

.write_disk:
    mov ebx, paint_fname
    mov ecx, paint_file_buf
    mov edx, [paint_save_total]
    SPH_CALL API_WRITEFILE
    cmp eax, -1
    je .err_save

    mov dword [paint_status_ptr], str_paint_ok_save
    mov dword [dirty], 1
    popad
    ret

.err_save:
    mov dword [paint_status_ptr], str_paint_err_save
    mov dword [dirty], 1
    popad
    ret

paint_key:
    cmp byte [paint_edit_mode], 0
    je .normal_mode

    ; Ввод имени файла
    cmp eax, 13                     ; Enter (CR/LF) -> открыть
    je .edit_enter
    cmp eax, 10
    je .edit_enter
    cmp eax, 27                     ; Esc -> отмена
    je .edit_esc
    cmp eax, 8                      ; Backspace
    je .edit_bs
    cmp eax, 0x20
    jb .done
    cmp eax, 0x7E
    ja .done
    mov ecx, [paint_fname_len]
    cmp ecx, 31
    jae .done
    mov [paint_fname + ecx], al
    inc ecx
    mov byte [paint_fname + ecx], 0
    mov [paint_fname_len], ecx
    ret
.edit_bs:
    mov ecx, [paint_fname_len]
    test ecx, ecx
    jz .done
    dec ecx
    mov byte [paint_fname + ecx], 0
    mov [paint_fname_len], ecx
    ret
.edit_esc:
    mov byte [paint_edit_mode], 0
    ret
.edit_enter:
    mov byte [paint_edit_mode], 0
    call paint_load_file
    ret

.normal_mode:
    cmp eax, '1'
    jb .chk_c
    cmp eax, '8'
    ja .chk_c
    sub eax, '1'
    mov [paint_col_idx], eax
    mov byte [paint_custom_col], 0
    ret
.chk_c:
    cmp eax, 'c'
    je .clear
    cmp eax, 'C'
    je .clear
    cmp eax, 'o'
    je .do_open
    cmp eax, 'O'
    je .do_open
    cmp eax, 's'
    je .do_save
    cmp eax, 'S'
    je .do_save
    cmp eax, 'f'
    je .do_fname
    cmp eax, 'F'
    je .do_fname
    cmp eax, 'g'
    je .eyedrop
    cmp eax, 'G'
    je .eyedrop
    cmp eax, 0x148
    je .up
    cmp eax, 0x150
    je .down
    cmp eax, 0x14B
    je .left
    cmp eax, 0x14D
    je .right
    cmp eax, ' '
    je .plot
    ret
.clear:
    call paint_clear_canvas
    ret
.do_open:
    call paint_load_file
    ret
.do_save:
    call paint_save_file
    ret
.do_fname:
    mov byte [paint_edit_mode], 1
    ret
.eyedrop:
    mov eax, [paint_cy]
    imul eax, [paint_w]
    add eax, [paint_cx]
    mov dl, [paint_buf+eax]
    mov [paint_picked_col], dl
    mov byte [paint_custom_col], 1
    ret
.up:
    cmp dword [paint_cy], 0
    je .done
    dec dword [paint_cy]
    ret
.down:
    mov ecx, [paint_h]
    dec ecx
    cmp [paint_cy], ecx
    jae .done
    inc dword [paint_cy]
    ret
.left:
    cmp dword [paint_cx], 0
    je .done
    dec dword [paint_cx]
    ret
.right:
    mov ecx, [paint_w]
    dec ecx
    cmp [paint_cx], ecx
    jae .done
    inc dword [paint_cx]
    ret
.plot:
    mov eax, [paint_cy]
    imul eax, [paint_w]
    add eax, [paint_cx]
    cmp byte [paint_custom_col], 0
    je .use_pal
    mov dl, [paint_picked_col]
    jmp .write_px
.use_pal:
    mov ecx, [paint_col_idx]
    mov dl, [paint_palette+ecx]
.write_px:
    mov [paint_buf+eax], dl
.done:
    ret

paint_mouse_click:
    pushad
    mov eax, [nwin]
    test eax, eax
    jz .done
    dec eax
    call win_ptr
    cmp dword [edi+W_TYPE], T_PAINT
    jne .done

    mov ecx, [edi+W_X]
    add ecx, BORDER_W + 2
    mov edx, [edi+W_Y]
    add edx, BORDER_W + TITLE_H + 1

    mov eax, [mouse_x]
    sub eax, ecx
    mov ebx, [mouse_y]
    sub ebx, edx

    cmp ebx, 0
    jl .done
    cmp ebx, 11
    jg .canvas_click
    cmp eax, 0
    jl .done
    cmp eax, 128
    jl .pick_pal
    cmp eax, 132
    jl .done
    cmp eax, 244
    jl .click_fname
    cmp eax, 248
    jl .done
    cmp eax, 282
    jl .click_open
    cmp eax, 286
    jl .done
    cmp eax, 320
    jl .click_save
    jmp .done

.pick_pal:
    shr eax, 4
    mov [paint_col_idx], eax
    mov byte [paint_custom_col], 0
    mov byte [paint_edit_mode], 0
    jmp .done

.click_fname:
    mov byte [paint_edit_mode], 1
    jmp .done

.click_open:
    mov byte [paint_edit_mode], 0
    call paint_load_file
    jmp .done

.click_save:
    mov byte [paint_edit_mode], 0
    call paint_save_file
    jmp .done

.canvas_click:
    mov byte [paint_edit_mode], 0
    call paint_mouse_draw
.done:
    popad
    ret

paint_mouse_draw:
    pushad
    mov eax, [nwin]
    test eax, eax
    jz .done
    dec eax
    call win_ptr
    cmp dword [edi+W_TYPE], T_PAINT
    jne .done

    mov ecx, [edi+W_X]
    add ecx, BORDER_W + 3
    mov edx, [edi+W_Y]
    add edx, BORDER_W + TITLE_H + 14

    mov eax, [mouse_x]
    sub eax, ecx
    mov ebx, [mouse_y]
    sub ebx, edx

    cmp eax, 0
    jl .done
    cmp eax, [paint_w]
    jge .done
    cmp ebx, 0
    jl .done
    cmp ebx, [paint_h]
    jge .done

    mov [paint_cx], eax
    mov [paint_cy], ebx
    imul ebx, [paint_w]
    add ebx, eax
    cmp byte [paint_custom_col], 0
    je .use_pal
    mov dl, [paint_picked_col]
    jmp .write_px
.use_pal:
    mov ecx, [paint_col_idx]
    mov dl, [paint_palette+ecx]
.write_px:
    mov [paint_buf+ebx], dl
    mov dword [dirty], 1
.done:
    popad
    ret

; -----------------------------------------------------------------------------
; Term логика (история команд + расширенный набор команд)
; -----------------------------------------------------------------------------

; Compute the terminal grid that fits the current client rectangle.
;   -> EAX = columns, EBX = rows
term_fit_dims:
    mov eax, [cli_w]
    sub eax, 4
    jns .w_ok
    xor eax, eax
.w_ok:
    xor edx, edx
    mov ecx, CHAR_W
    div ecx
    cmp eax, TERM_MIN_COLS
    jae .w_min
    mov eax, TERM_MIN_COLS
.w_min:
    cmp eax, TERM_MAX_COLS
    jbe .w_max
    mov eax, TERM_MAX_COLS
.w_max:
    mov esi, eax                    ; keep column count
    mov eax, [cli_h]
    sub eax, 4
    jns .h_ok
    xor eax, eax
.h_ok:
    xor edx, edx
    mov ecx, ROW_H
    div ecx
    cmp eax, TERM_MIN_ROWS
    jae .h_min
    mov eax, TERM_MIN_ROWS
.h_min:
    cmp eax, TERM_MAX_ROWS
    jbe .h_max
    mov eax, TERM_MAX_ROWS
.h_max:
    mov ebx, eax
    mov eax, esi
    ret

; Reflow the terminal buffer for a new grid size.
;   EAX = new columns, EBX = new visible rows
term_resize:
    pushad
    mov [tr_new_cols], eax
    mov [tr_new_rows], ebx
    cmp eax, [term_cols]
    jne .reflow

    mov eax, [tr_new_rows]
    mov [term_vis_rows], eax
    call term_sync_scroll
    jmp .done

.reflow:
    mov eax, [term_cur_x]
    mov [tr_old_cur_x], eax
    mov eax, [term_cur_y]
    mov [tr_old_cur_y], eax
    mov [tr_last_row], eax
    mov eax, [term_cols]
    mov [tr_old_cols], eax

    mov esi, term_screen
    mov edi, term_snap
    mov ecx, TERM_LINES
    imul ecx, [tr_old_cols]
    cld
    rep movsb

    ; remember the last non-empty row so blank history is not replayed
    mov ebx, TERM_LINES - 1
.find_row:
    mov eax, ebx
    imul eax, [tr_old_cols]
    lea esi, [term_snap + eax]
    mov ecx, [tr_old_cols]
.find_ch:
    cmp byte [esi], ' '
    jne .found_row
    inc esi
    loop .find_ch
    dec ebx
    jns .find_row
    jmp .have_last
.found_row:
    cmp ebx, [tr_last_row]
    jbe .have_last
    mov [tr_last_row], ebx
.have_last:

    mov eax, [tr_new_cols]
    mov [term_cols], eax
    mov eax, [tr_new_rows]
    mov [term_vis_rows], eax
    mov edi, term_screen
    mov ecx, TERM_LINES
    imul ecx, [term_cols]
    mov al, ' '
    rep stosb
    mov dword [term_cur_x], 0
    mov dword [term_cur_y], 0
    mov dword [term_top_line], 0

    xor ebx, ebx
.row_loop:
    mov eax, ebx
    imul eax, [tr_old_cols]
    lea esi, [term_snap + eax]
    mov ecx, [tr_old_cols]
    xor edx, edx
    xor edi, edi
.trim:
    cmp byte [esi + edi], ' '
    je .trim_next
    lea edx, [edi + 1]
.trim_next:
    inc edi
    cmp edi, ecx
    jb .trim
    cmp ebx, [tr_old_cur_y]
    jne .no_cursor
    mov eax, [tr_old_cur_x]
    cmp eax, edx
    jbe .no_cursor
    mov edx, eax
.no_cursor:
    xor edi, edi
.chars:
    cmp edi, edx
    jae .row_end
    mov al, [esi + edi]
    call term_putc
    inc edi
    jmp .chars
.row_end:
    cmp dword [term_cur_x], 0
    jne .force_nl
    test edx, edx
    jz .force_nl
    cmp edx, [tr_old_cols]
    je .next_row
.force_nl:
    mov al, 10
    call term_putc
.next_row:
    inc ebx
    cmp ebx, [tr_last_row]
    jbe .row_loop

    call term_sync_scroll
.done:
    popad
    ret

term_init:
    pushad
    mov dword [term_cols], 34
    mov dword [term_vis_rows], 10
    mov edi, term_screen
    mov ecx, TERM_LINES
    imul ecx, [term_cols]
    mov al, ' '
    rep stosb
    mov dword [term_cur_x], 0
    mov dword [term_cur_y], 0
    mov dword [term_top_line], 0
    mov dword [term_in_len], 0
    mov byte [term_in], 0
    mov esi, str_term_banner
    call term_puts
    mov al, 10
    call term_putc
    mov esi, str_term_help_tip
    call term_puts
    mov al, 10
    call term_putc
    call term_prompt
    popad
    ret

term_sync_scroll:
    pushad
    mov eax, [term_cur_y]
    inc eax
    cmp eax, [term_vis_rows]
    jbe .zero
    sub eax, [term_vis_rows]
    mov [term_top_line], eax
    jmp .done
.zero:
    mov dword [term_top_line], 0
.done:
    popad
    ret

term_newline:
    pushad
    mov dword [term_cur_x], 0
    inc dword [term_cur_y]
    mov eax, [term_cur_y]
    cmp eax, TERM_LINES
    jb .ok
    mov edx, [term_cols]
    mov esi, term_screen
    add esi, edx
    mov edi, term_screen
    mov eax, (TERM_LINES - 1)
    imul eax, edx
    mov ecx, eax
    cld
    rep movsb
    mov edi, term_screen
    add edi, eax
    mov ecx, edx
    mov al, ' '
    rep stosb
    mov dword [term_cur_y], TERM_LINES - 1
.ok:
    call term_sync_scroll
    popad
    ret

term_putc:
    pushad
    cmp al, 10
    je .nl
    cmp al, 13
    je .done
    cmp al, 8
    je .bs
    mov ecx, [term_cur_y]
    imul ecx, [term_cols]
    add ecx, [term_cur_x]
    mov edx, TERM_LINES
    imul edx, [term_cols]
    cmp ecx, edx
    jae .done
    mov [term_screen + ecx], al
    inc dword [term_cur_x]
    mov edx, [term_cols]
    cmp [term_cur_x], edx
    jb .done
    call term_newline
    jmp .done
.bs:
    cmp dword [term_cur_x], 0
    je .done
    dec dword [term_cur_x]
    mov ecx, [term_cur_y]
    imul ecx, [term_cols]
    add ecx, [term_cur_x]
    mov byte [term_screen + ecx], ' '
    jmp .done
.nl:
    call term_newline
.done:
    popad
    ret

term_puts:
    pushad
.l:
    lodsb
    test al, al
    jz .d
    call term_putc
    jmp .l
.d:
    popad
    ret

term_prompt:
    pushad
    mov esi, path
    call term_puts
    mov al, '>'
    call term_putc
    mov al, ' '
    call term_putc
    popad
    ret

term_key:
    cmp eax, 0x149                  ; PgUp
    je .pgup
    cmp eax, 0x151                  ; PgDn
    je .pgdn
    cmp eax, 8
    je .bs
    cmp eax, 13
    je .enter
    cmp eax, 10
    je .enter
    cmp eax, 32
    jb .done
    cmp eax, 126
    ja .done
    mov ecx, [term_in_len]
    cmp ecx, TERM_IN_MAX - 2
    jae .done
    mov [term_in + ecx], al
    inc dword [term_in_len]
    mov byte [term_in + ecx + 1], 0
    call term_putc
    ret
.pgup:
    cmp dword [term_top_line], 0
    je .done
    dec dword [term_top_line]
    ret
.pgdn:
    mov eax, [term_cur_y]
    inc eax
    cmp eax, [term_vis_rows]
    jbe .clamp_zero
    sub eax, [term_vis_rows]
    cmp [term_top_line], eax
    jae .done
    inc dword [term_top_line]
    ret
.clamp_zero:
    mov dword [term_top_line], 0
    ret
.bs:
    cmp dword [term_in_len], 0
    je .done
    dec dword [term_in_len]
    mov ecx, [term_in_len]
    mov byte [term_in + ecx], 0
    mov al, 8
    call term_putc
    ret
.enter:
    mov al, 10
    call term_putc
    call term_exec_cmd
    mov dword [term_in_len], 0
    mov byte [term_in], 0
    call term_prompt
.done:
    ret

term_exec_cmd:
    pushad
    mov esi, term_in
.skip_sp:
    cmp byte [esi], ' '
    jne .chk_empty
    inc esi
    jmp .skip_sp
.chk_empty:
    cmp byte [esi], 0
    je .done

    ; parse command token into term_cmd_buf (uppercased)
    mov edi, term_cmd_buf
    xor ecx, ecx
.cp_cmd:
    lodsb
    test al, al
    jz .end_cmd
    cmp al, ' '
    je .found_arg
    cmp ecx, 15
    jae .cp_cmd
    cmp al, 'a'
    jb .no_up
    cmp al, 'z'
    ja .no_up
    sub al, 32
.no_up:
    mov [edi + ecx], al
    inc ecx
    jmp .cp_cmd
.end_cmd:
    mov byte [edi + ecx], 0
    mov byte [term_arg_buf], 0
    jmp .dispatch
.found_arg:
    mov byte [edi + ecx], 0
.skip_arg_sp:
    cmp byte [esi], ' '
    jne .cp_arg
    inc esi
    jmp .skip_arg_sp
.cp_arg:
    mov edi, term_arg_buf
    xor ecx, ecx
.ca_loop:
    lodsb
    stosb
    test al, al
    jz .dispatch
    inc ecx
    cmp ecx, 62
    jb .ca_loop
    mov byte [edi], 0

.dispatch:
    mov esi, term_cmd_buf
    mov edi, cmd_help
    call strcmp_eq
    test eax, eax
    jnz .do_help

    mov esi, term_cmd_buf
    mov edi, cmd_cls
    call strcmp_eq
    test eax, eax
    jnz .do_cls

    mov esi, term_cmd_buf
    mov edi, cmd_pwd
    call strcmp_eq
    test eax, eax
    jnz .do_pwd

    mov esi, term_cmd_buf
    mov edi, cmd_ls
    call strcmp_eq
    test eax, eax
    jnz .do_ls

    mov esi, term_cmd_buf
    mov edi, cmd_dir
    call strcmp_eq
    test eax, eax
    jnz .do_ls

    mov esi, term_cmd_buf
    mov edi, cmd_cd
    call strcmp_eq
    test eax, eax
    jnz .do_cd

    mov esi, term_cmd_buf
    mov edi, cmd_cat
    call strcmp_eq
    test eax, eax
    jnz .do_cat

    mov esi, term_cmd_buf
    mov edi, cmd_ver
    call strcmp_eq
    test eax, eax
    jnz .do_ver

    mov esi, term_cmd_buf
    mov edi, cmd_time
    call strcmp_eq
    test eax, eax
    jnz .do_time

    mov esi, term_cmd_buf
    mov edi, cmd_date
    call strcmp_eq
    test eax, eax
    jnz .do_date

    mov esi, term_cmd_buf
    mov edi, cmd_open
    call strcmp_eq
    test eax, eax
    jnz .do_open

    mov esi, term_cmd_buf
    mov edi, cmd_echo
    call strcmp_eq
    test eax, eax
    jnz .do_echo

    mov esi, term_cmd_buf
    mov edi, cmd_win
    call strcmp_eq
    test eax, eax
    jnz .do_win

    mov esi, term_cmd_buf
    mov edi, cmd_exit
    call strcmp_eq
    test eax, eax
    jnz .do_exit

    mov esi, term_cmd_buf
    mov edi, cmd_run
    call strcmp_eq
    test eax, eax
    jnz .do_run

    mov esi, term_cmd_buf
    mov edi, cmd_exec
    call strcmp_eq
    test eax, eax
    jnz .do_run

    mov esi, term_cmd_buf
    mov edi, cmd_max
    call strcmp_eq
    test eax, eax
    jnz .do_max

    ; Interactive kernel commands cannot run inside the GUI event loop.
    mov esi, term_cmd_buf
    mov edi, cmd_edit
    call strcmp_eq
    test eax, eax
    jnz .do_unsupported
    mov esi, term_cmd_buf
    mov edi, cmd_pulsar
    call strcmp_eq
    test eax, eax
    jnz .do_unsupported
    mov esi, term_cmd_buf
    mov edi, cmd_su
    call strcmp_eq
    test eax, eax
    jnz .do_unsupported
    mov esi, term_cmd_buf
    mov edi, cmd_logout
    call strcmp_eq
    test eax, eax
    jnz .do_unsupported
    mov esi, term_cmd_buf
    mov edi, cmd_sph_install
    call strcmp_eq
    test eax, eax
    jnz .do_unsupported

    ; Try running .APP by name
    mov esi, term_cmd_buf
    call is_app_ext
    test eax, eax
    jz .not_app_cmd
    mov esi, term_cmd_buf
    call app_launch
    jmp .done
.not_app_cmd:
    ; Everything else is executed by the kernel shell itself, with its text
    ; output redirected into the terminal buffer. This keeps GUI and kernel
    ; command sets in sync (WRITE, MKDIR, DEL, CP, FREE, UNAME, ...).
    mov esi, term_in
    call term_shell
    jmp .done

.do_help:
    mov esi, str_cmd_help1
    call term_puts
    mov al, 10
    call term_putc
    mov esi, str_cmd_help2
    call term_puts
    mov al, 10
    call term_putc
    mov esi, str_cmd_help3
    call term_puts
    mov al, 10
    call term_putc
    mov esi, str_cmd_help4
    call term_puts
    mov al, 10
    call term_putc
    mov esi, str_cmd_help5
    call term_puts
    mov al, 10
    call term_putc
    mov esi, str_cmd_help6
    call term_puts
    mov al, 10
    call term_putc
    mov esi, str_cmd_help7
    call term_puts
    mov al, 10
    call term_putc
    mov esi, str_cmd_help8
    call term_puts
    mov al, 10
    call term_putc
    jmp .done

.do_cls:
    mov edi, term_screen
    mov ecx, TERM_LINES
    imul ecx, [term_cols]
    mov al, ' '
    rep stosb
    mov dword [term_cur_x], 0
    mov dword [term_cur_y], 0
    mov dword [term_top_line], 0
    jmp .done

.do_pwd:
    mov esi, path
    call term_puts
    mov al, 10
    call term_putc
    jmp .done

.do_ls:
    xor ebx, ebx
.ls_loop:
    mov edi, dir_entry_buf
    mov ecx, 16
    xor al, al
    rep stosb
    push ebx
    mov ecx, ebx
    mov ebx, dir_entry_buf
    SPH_CALL API_DIR
    pop ebx
    cmp eax, 0
    jle .ls_end
    cmp byte [dir_entry_buf], 0
    je .ls_end
    cmp byte [dir_entry_buf], ' '
    jbe .ls_next
    mov esi, dir_entry_buf
    mov edi, name83_fmt
    call format_83_name
    mov esi, name83_fmt
    call term_puts
    test byte [dir_entry_buf + 11], 0x10
    jz .ls_sp
    mov al, '/'
    call term_putc
.ls_sp:
    mov al, ' '
    call term_putc
    mov al, ' '
    call term_putc
.ls_next:
    inc ebx
    cmp ebx, 64
    jb .ls_loop
.ls_end:
    mov al, 10
    call term_putc
    jmp .done

.do_cd:
    cmp byte [term_arg_buf], 0
    je .cd_home
    mov esi, term_arg_buf
    call files_enter_name
    mov esi, str_cmd_ok
    call term_puts
    mov al, 10
    call term_putc
    jmp .done
.cd_home:
    mov ebx, root_path
    SPH_CALL API_CHDIR
    mov byte [path], '/'
    mov byte [path+1], 0
    call files_load_dir
    mov esi, str_cmd_ok
    call term_puts
    mov al, 10
    call term_putc
    jmp .done

.do_cat:
    cmp byte [term_arg_buf], 0
    je .cat_usage
    mov ebx, term_arg_buf
    mov ecx, cat_buf
    mov edx, CAT_BUF_MAX - 1
    SPH_CALL API_READFILE
    cmp eax, -1
    je .cat_err
    mov byte [cat_buf + eax], 0
    mov esi, cat_buf
    call term_puts
    mov al, 10
    call term_putc
    jmp .done
.cat_usage:
    mov esi, str_cmd_usage_cat
    call term_puts
    mov al, 10
    call term_putc
    jmp .done
.cat_err:
    mov esi, str_cmd_nofile
    call term_puts
    mov al, 10
    call term_putc
    jmp .done

.do_ver:
    mov esi, str_cmd_ver
    call term_puts
    mov al, 10
    call term_putc
    jmp .done

.do_time:
    mov esi, time_str
    call term_puts
    mov al, 10
    call term_putc
    jmp .done

.do_date:
    mov esi, date_str
    call term_puts
    mov al, 10
    call term_putc
    jmp .done

.do_open:
    mov esi, term_arg_buf
    mov edi, app_files
    call str_icmp
    test eax, eax
    jz .open_t_files
    mov esi, term_arg_buf
    mov edi, app_clock
    call str_icmp
    test eax, eax
    jz .open_t_clock
    mov esi, term_arg_buf
    mov edi, app_paint
    call str_icmp
    test eax, eax
    jz .open_t_paint
    mov esi, term_arg_buf
    mov edi, app_notes
    call str_icmp
    test eax, eax
    jz .open_t_notes
    mov esi, term_arg_buf
    mov edi, app_setup
    call str_icmp
    test eax, eax
    jz .open_t_setup
    mov esi, term_arg_buf
    mov edi, app_term
    call str_icmp
    test eax, eax
    jz .open_t_term
    mov esi, term_arg_buf
    call is_app_ext
    test eax, eax
    jz .open_usage
    mov esi, term_arg_buf
    call app_launch
    jmp .done
.open_usage:
    mov esi, str_cmd_usage_open
    call term_puts
    mov al, 10
    call term_putc
    jmp .done
.open_t_files:
    mov eax, T_FILES
    call show_window
    jmp .done
.open_t_clock:
    mov eax, T_CLOCK
    call show_window
    jmp .done
.open_t_paint:
    mov eax, T_PAINT
    call show_window
    jmp .done
.open_t_notes:
    mov eax, T_NOTES
    call show_window
    jmp .done
.open_t_setup:
    mov eax, T_SETUP
    call show_window
    jmp .done
.open_t_term:
    mov eax, T_TERM
    call show_window
    jmp .done

.do_echo:
    mov esi, term_arg_buf
    call term_puts
    mov al, 10
    call term_putc
    jmp .done

.do_win:
    xor ebx, ebx
.win_list:
    cmp ebx, [nwin]
    jae .done
    mov eax, ebx
    call win_ptr
    mov edx, [edi+W_TYPE]
    mov esi, [win_titles+edx*4]
    call term_puts
    mov al, 10
    call term_putc
    inc ebx
    jmp .win_list

.do_max:
    call toggle_max
    jmp .done

.do_run:
    cmp byte [term_arg_buf], 0
    je .run_usage
    mov esi, term_arg_buf
    call is_spg_ext
    test eax, eax
    jnz .run_spg
    jmp .do_open
.run_spg:
    mov esi, term_arg_buf
    call spg_launch
    jmp .done
.run_usage:
    mov esi, str_cmd_usage_run
    call term_puts
    mov al, 10
    call term_putc
    jmp .done

.do_unsupported:
    mov esi, str_term_unsupported
    call term_puts
    mov al, 10
    call term_putc
    jmp .done

.do_exit:
    call gui_exit

.done:
    popad
    ret

; Execute a full command line through the kernel shell and print the captured
; output. ESI = command line (the original, unmodified terminal input).
term_shell:
    pushad
    mov ebx, esi
    mov ecx, term_shell_buf
    mov edx, SHELL_BUF_MAX
    SPH_CALL API_SHELL
    cmp eax, -1
    je .err
    mov [term_shell_len], eax
    test eax, eax
    jz .done
    mov byte [term_shell_buf + eax], 0
    mov esi, term_shell_buf
    call term_puts
    mov ecx, [term_shell_len]
    cmp byte [term_shell_buf + ecx - 1], 10
    je .trunc
    mov al, 10
    call term_putc
.trunc:
    cmp dword [term_shell_len], SHELL_BUF_MAX - 1
    jb .done
    mov esi, str_term_trunc
    call term_puts
    mov al, 10
    call term_putc
    jmp .done
.err:
    mov esi, str_term_shell_err
    call term_puts
    mov al, 10
    call term_putc
.done:
    popad
    ret

strcmp_eq:
    push esi
    push edi
.loop:
    mov al, [esi]
    mov bl, [edi]
    cmp al, bl
    jne .no
    test al, al
    jz .yes
    inc esi
    inc edi
    jmp .loop
.yes:
    mov eax, 1
    pop edi
    pop esi
    ret
.no:
    xor eax, eax
    pop edi
    pop esi
    ret

str_icmp:
.loop:
    mov al, [esi]
    mov bl, [edi]
    cmp al, 'a'
    jb .up1
    cmp al, 'z'
    ja .up1
    sub al, 32
.up1:
    cmp bl, 'a'
    jb .up2
    cmp bl, 'z'
    ja .up2
    sub bl, 32
.up2:
    cmp al, bl
    jne .diff
    test al, al
    jz .eq
    inc esi
    inc edi
    jmp .loop
.eq:
    xor eax, eax
    ret
.diff:
    mov eax, 1
    ret

gui_exit:
    mov ebx, 0
    SPH_CALL API_VIDEO
    xor eax, eax
    SPH_CALL API_EXIT
    ret

; =============================================================================
;  .APP User Program Host (T_APP) - ported from gui2.asm logic
; =============================================================================
SPG_LOAD        equ 0x700000
SPG_MAX_SIZE    equ 262144

; ESI = string (e.g. "DEMO.SPG" or "DEMO.SPG arg1") -> EAX=1 if .SPG
is_spg_ext:
    push esi
.scan:
    lodsb
    test al, al
    jz .no
    cmp al, ' '
    je .no
    cmp al, '.'
    jne .scan
    mov al, [esi]
    or al, 0x20
    cmp al, 's'
    jne .no
    mov al, [esi+1]
    or al, 0x20
    cmp al, 'p'
    jne .no
    mov al, [esi+2]
    or al, 0x20
    cmp al, 'g'
    jne .no
    mov al, [esi+3]
    test al, al
    jz .yes
    cmp al, ' '
    je .yes
.no:
    pop esi
    xor eax, eax
    ret
.yes:
    pop esi
    mov eax, 1
    ret

; ESI = "PROG.SPG [optional args]"
spg_launch:
    pushad
    ; Split filename into spg_fname and optional args into spg_args
    mov edi, spg_fname
    xor ecx, ecx
.cp_name:
    lodsb
    test al, al
    jz .end_name
    cmp al, ' '
    je .got_space
    cmp ecx, 63
    jae .cp_name
    stosb
    inc ecx
    jmp .cp_name
.got_space:
    mov byte [edi], 0
.skip_sp:
    cmp byte [esi], ' '
    jne .cp_args
    inc esi
    jmp .skip_sp
.cp_args:
    mov edi, spg_args
    xor ecx, ecx
.cp_a_loop:
    lodsb
    test al, al
    jz .end_args
    cmp ecx, 63
    jae .end_args
    stosb
    inc ecx
    jmp .cp_a_loop
.end_args:
    mov byte [edi], 0
    jmp .load_spg
.end_name:
    mov byte [edi], 0
    mov byte [spg_args], 0

.load_spg:
    mov ebx, spg_fname
    mov ecx, SPG_LOAD
    mov edx, SPG_MAX_SIZE - 1
    SPH_CALL API_READFILE
    cmp eax, -1
    je .err_notfound
    cmp eax, 5
    jl .err_invalid
    cmp dword [SPG_LOAD], 0x31475053 ; 'SPG1'
    jne .err_invalid

    mov esi, spg_ctx
    call SPG_LOAD + 4
    mov dword [dirty], 1
    popad
    ret

.err_notfound:
    mov esi, str_spg_notfound
    call term_puts
    mov al, 10
    call term_putc
    popad
    ret

.err_invalid:
    mov esi, str_spg_invalid
    call term_puts
    mov al, 10
    call term_putc
    popad
    ret

; --- SPG Console API callbacks ---
spg_api_puts:
    call term_puts
    call redraw
    mov dword [dirty], 0
    ret

spg_api_putc:
    call term_putc
    mov dword [dirty], 1
    cmp al, 10
    jne .done
    call redraw
    mov dword [dirty], 0
.done:
    ret

spg_api_cls:
    pushad
    mov edi, term_screen
    mov ecx, TERM_LINES
    imul ecx, [term_cols]
    mov al, ' '
    rep stosb
    mov dword [term_cur_x], 0
    mov dword [term_cur_y], 0
    mov dword [term_top_line], 0
    call redraw
    mov dword [dirty], 0
    popad
    ret

spg_api_args:
    mov eax, spg_args
    ret

spg_api_poll_key:
    call poll_mouse
    cmp dword [dirty], 0
    je .pk_key
    call redraw
    mov dword [dirty], 0
.pk_key:
    SPH_CALL API_KEY
    ret

spg_api_wait_key:
    push ebx
    cmp dword [dirty], 0
    je .wk_loop
    call redraw
    mov dword [dirty], 0
.wk_loop:
    SPH_CALL API_KEY
    cmp eax, -1
    je .wk_sleep
    test eax, eax
    jnz .wk_done
.wk_sleep:
    mov ebx, 10
    SPH_CALL API_SLEEP
    jmp .wk_loop
.wk_done:
    pop ebx
    ret

spg_ctx:
    dd spg_api_puts
    dd spg_api_putc
    dd spg_api_cls
    dd spg_api_args
    dd spg_api_poll_key
    dd spg_api_wait_key

spg_fname       times 64 db 0
spg_args        times 64 db 0
str_spg_notfound db 'SPG file not found', 0
str_spg_invalid  db 'Invalid SPG binary (need SPG1)', 0

is_app_ext:
    push esi
.scan:
    lodsb
    test al, al
    jz .no
    cmp al, '.'
    jne .scan
    mov al, [esi]
    or al, 0x20
    cmp al, 'a'
    jne .no
    mov al, [esi+1]
    or al, 0x20
    cmp al, 'p'
    jne .no
    mov al, [esi+2]
    or al, 0x20
    cmp al, 'p'
    jne .no
    cmp byte [esi+3], 0
    jne .no
    pop esi
    mov eax, 1
    ret
.no:
    pop esi
    xor eax, eax
    ret

is_bmp_ext:
    push esi
.scan:
    lodsb
    test al, al
    jz .no
    cmp al, '.'
    jne .scan
    mov al, [esi]
    or al, 0x20
    cmp al, 'b'
    jne .no
    mov al, [esi+1]
    or al, 0x20
    cmp al, 'm'
    jne .no
    mov al, [esi+2]
    or al, 0x20
    cmp al, 'p'
    jne .no
    cmp byte [esi+3], 0
    jne .no
    pop esi
    mov eax, 1
    ret
.no:
    pop esi
    xor eax, eax
    ret

; eax = slot index -> eax = slot base address
app_slot_base:
    imul eax, eax, APP_SLOT_STRIDE
    add eax, APP_SLOT_BASE
    ret

; -> eax = free .APP slot index or -1
app_alloc_slot:
    xor ecx, ecx
.loop:
    cmp ecx, MAX_APP
    jae .none
    cmp dword [app_slot_used + ecx*4], 0
    je .found
    inc ecx
    jmp .loop
.found:
    mov eax, ecx
    ret
.none:
    mov eax, -1
    ret

; -> eax = .APP slot of the focused window or -1
focused_app_slot:
    mov eax, [nwin]
    test eax, eax
    jz .none
    dec eax
    imul eax, eax, WIN_SIZE
    lea esi, [wins+eax]
    cmp dword [esi+W_TYPE], T_APP
    jne .none
    mov eax, [esi+W_APP]
    ret
.none:
    mov eax, -1
    ret

; Launch a .app into a fresh window/slot. ESI = file name.
; Several .app programs can run at the same time; each gets its own code
; image and 320x200 back buffer.
app_launch:
    pushad
    mov [app_name_ptr], esi

    ; no free window? nothing to bind the app to
    mov eax, [nwin]
    cmp eax, MAX_WIN
    jae near .no_slot

    call app_alloc_slot
    cmp eax, -1
    je near .no_slot
    mov [app_cur_slot], eax
    call app_slot_base
    mov [app_base], eax

    ; clear slot metadata
    mov dword [eax+AS_SIZE], 0
    mov dword [eax+AS_W], 0
    mov dword [eax+AS_H], 0
    mov dword [eax+AS_CODE], 0
    mov byte [eax+AS_TITLE], 0

    ; read the .app image into dynamic heap above kernel (up to 1 GiB)
    mov ebx, [app_name_ptr]
    mov ecx, [app_heap_ptr]
    mov edx, APP_MAX_SIZE - 1
    SPH_CALL API_READFILE
    cmp eax, -1
    je near .load_fail
    test eax, eax
    jz near .load_fail

    mov ecx, [app_base]
    mov [ecx+AS_SIZE], eax
    mov edx, [app_heap_ptr]
    mov [ecx+AS_CODE], edx
    add eax, 0xFFF
    and eax, 0xFFFFF000
    add [app_heap_ptr], eax

    ; window title = file name (up to 15 chars)
    mov esi, [app_name_ptr]
    mov edi, [app_base]
    add edi, AS_TITLE
    mov ecx, 15
.copy_title:
    lodsb
    test al, al
    jz .title_done
    stosb
    dec ecx
    jnz .copy_title
.title_done:
    mov byte [edi], 0

    ; mark slot busy and open a window bound to it
    mov eax, [app_cur_slot]
    mov dword [app_slot_used + eax*4], 1
    mov eax, T_APP
    mov ebx, [app_cur_slot]
    call win_new

    ; INIT hook
    xor eax, eax                ; APP_FN_INIT
    call app_call_hook
    mov dword [dirty], 1
    jmp .done

.load_fail:
    mov eax, [app_cur_slot]
    mov dword [app_slot_used + eax*4], 0
    mov dword [app_cur_slot], -1
    mov dword [dirty], 1
    jmp .done
.no_slot:
    mov dword [dirty], 1
.done:
    popad
    ret

app_key:
    push eax
    call focused_app_slot
    cmp eax, -1
    je .done
    mov ecx, eax
    cmp dword [app_slot_used + ecx*4], 0
    je .done
    mov [app_cur_slot], eax
    mov ebx, [esp]              ; key from the caller
    mov eax, APP_FN_KEY
    call app_call_hook
.done:
    pop eax
    ret

draw_app_client:
    pushad
    cld
    mov eax, [dw_app]
    cmp eax, -1
    je near .empty
    mov [app_cur_slot], eax
    mov ecx, eax
    cmp dword [app_slot_used + ecx*4], 0
    je near .empty
    call app_slot_base
    mov [app_base], eax

    ; Virtualize a 320x200x8bpp buffer for the .APP
    mov eax, [cli_w]
    cmp eax, 320
    jbe .aw_ok
    mov eax, 320
.aw_ok:
    mov [app_w], eax
    mov ebx, [cli_h]
    cmp ebx, 200
    jbe .ah_ok
    mov ebx, 200
.ah_ok:
    mov [app_h], ebx
    mov ecx, [app_base]
    mov [ecx+AS_W], eax
    mov [ecx+AS_H], ebx

    ; Fill this app's back buffer with C_SILVER (7)
    mov edi, [app_base]
    add edi, AS_BACK
    mov eax, 0x07070707
    mov ecx, (320 * 200) / 4
    rep stosd

    mov dword [app_clip + 0], 0
    mov dword [app_clip + 4], 0
    mov eax, [app_w]
    mov [app_clip + 8], eax
    mov ebx, [app_h]
    mov [app_clip + 12], ebx

    mov dword [app_ctx + 0], 0
    mov dword [app_ctx + 4], 0
    mov [app_ctx + 8], eax
    mov [app_ctx + 12], ebx
    mov eax, [app_base]
    add eax, AS_BACK
    mov [app_ctx + 16], eax
    mov dword [app_ctx + 20], app_clip

    mov esi, app_ctx
    mov eax, APP_FN_DRAW
    call app_call_hook
    cld

    ; If window client area is larger than 320x200, stretch-blit to fill it
    cmp dword [cli_w], 320
    ja .stretch_blit
    cmp dword [cli_h], 200
    ja .stretch_blit

    ; Blit app back buffer -> shell back buffer, clipped to the window
    mov eax, [cli_x]
    cmp eax, [clip_l]
    jge .vl_ok
    mov eax, [clip_l]
.vl_ok:
    mov ebx, [cli_y]
    cmp ebx, [clip_t]
    jge .vt_ok
    mov ebx, [clip_t]
.vt_ok:
    mov ecx, [cli_x]
    add ecx, [app_w]
    cmp ecx, [clip_r]
    jle .vr_ok
    mov ecx, [clip_r]
.vr_ok:
    mov edx, [cli_y]
    add edx, [app_h]
    cmp edx, [clip_b]
    jle .vb_ok
    mov edx, [clip_b]
.vb_ok:
    cmp eax, ecx
    jge .done
    cmp ebx, edx
    jge .done

    sub ecx, eax                    ; ECX = copy_w
    sub edx, ebx                    ; EDX = copy_h
    mov esi, ebx
    sub esi, [cli_y]                ; src_y
    imul esi, esi, 320
    mov edi, eax
    sub edi, [cli_x]                ; src_x
    add esi, edi
    mov edi, [app_base]
    add esi, edi
    add esi, AS_BACK

    imul edi, ebx, SCR_W
    add edi, eax
    add edi, backbuf

.blit_row:
    push ecx
    push esi
    push edi
    rep movsb
    pop edi
    pop esi
    pop ecx
    add esi, 320
    add edi, SCR_W
    dec edx
    jnz .blit_row
    jmp near .done

.stretch_blit:
    mov eax, [cli_x]
    cmp eax, [clip_l]
    jge .sl_ok
    mov eax, [clip_l]
.sl_ok:
    mov ebx, [cli_y]
    cmp ebx, [clip_t]
    jge .st_ok
    mov ebx, [clip_t]
.st_ok:
    mov ecx, [cli_x]
    add ecx, [cli_w]
    cmp ecx, [clip_r]
    jle .sr_ok
    mov ecx, [clip_r]
.sr_ok:
    mov edx, [cli_y]
    add edx, [cli_h]
    cmp edx, [clip_b]
    jle .sb_ok
    mov edx, [clip_b]
.sb_ok:
    cmp eax, ecx
    jge .done
    cmp ebx, edx
    jge .done

    sub ecx, eax                    ; copy_w
    sub edx, ebx                    ; copy_h
    mov [app_copy_w], ecx
    mov [app_copy_h], edx

    ; dest = backbuf + vy0 * SCR_W + vx0
    imul edi, ebx, SCR_W
    add edi, eax
    add edi, backbuf
    mov [app_dst_ptr], edi

    ; src_back = app_base + AS_BACK
    mov esi, [app_base]
    add esi, AS_BACK
    mov [app_src_back], esi

    ; step_x = (app_w << 16) / cli_w
    push eax
    push ebx
    mov eax, [app_w]
    shl eax, 16
    xor edx, edx
    div dword [cli_w]
    mov [app_step_x], eax

    ; step_y = (app_h << 16) / cli_h
    mov eax, [app_h]
    shl eax, 16
    xor edx, edx
    div dword [cli_h]
    mov [app_step_y], eax
    pop ebx
    pop eax

    ; start_fx = (vx0 - cli_x) * step_x
    sub eax, [cli_x]
    imul eax, [app_step_x]
    mov [app_start_fx], eax

    ; cur_fy = (vy0 - cli_y) * step_y
    sub ebx, [cli_y]
    imul ebx, [app_step_y]

    mov edx, [app_copy_h]
.s_row:
    mov esi, ebx
    shr esi, 16
    imul esi, esi, 320
    add esi, [app_src_back]

    mov edi, [app_dst_ptr]
    mov ebp, [app_start_fx]
    mov ecx, [app_copy_w]
    push edx
    mov edx, [app_step_x]
.s_col:
    mov eax, ebp
    shr eax, 16
    mov al, [esi + eax]
    stosb
    add ebp, edx
    dec ecx
    jnz .s_col
    pop edx

    add dword [app_dst_ptr], SCR_W
    add ebx, [app_step_y]
    dec edx
    jnz .s_row
    jmp near .done

.empty:
    mov eax, [cli_x]
    add eax, 6
    mov ebx, [cli_y]
    add ebx, 6
    mov esi, str_app_empty
    mov edx, C_GRAY
    call draw_string
.done:
    popad
    ret

; eax = hook id (0=init, 1=key, 2=draw); target slot in [app_cur_slot]
app_call_hook:
    pushad
    mov edi, eax
    mov eax, [app_cur_slot]
    cmp eax, -1
    je .skip
    call app_slot_base
    mov eax, [eax+AS_CODE]
    test eax, eax
    jz .skip
    call eax
.skip:
    popad
    ret

; =============================================================================
;  Данные и шрифт
; =============================================================================
START_ITEMS     equ 9

str_boot_title  db 'Sphera GUI Startup', 0
str_boot_q1     db 'Select mouse / input mode:', 0
str_boot_q2     db 'Choose mode before desktop:', 0
str_opt_yes     db '1. PS/2 mouse & cursor', 0
str_opt_usb     db '2. USB mouse (UHCI boot)', 0
str_opt_no      db '3. Keyboard only (no mouse)', 0
str_boot_hint   db '1-3 or Up/Dn + Enter, Esc: shell', 0

str_s95_mark    db 'SpheraGUI', 0
str_move_mode   db 'MOVE', 0
str_resize_mode db 'SIZE', 0
str_icons_mode  db 'ICONS', 0
str_icons_cfg   db 'ICONS.CFG', 0
str_key_1       db '1', 0
str_key_4       db '4', 0
str_key_3       db '3', 0
str_key_7       db '7', 0
str_sphera_btn  db 'Sphera', 0
str_ic_sphera   db 'FilesF1', 0
str_ic_pad      db 'PadF4', 0
str_ic_paint    db 'PaintF3', 0
str_ic_term     db 'TermF7', 0
str_empty       db '(no files)', 0
str_files_hint  db 'Ent:Open P:Pin B:Wall', 0, 0
str_notes_hint  db 'Type text, Ctrl+S:save', 0
str_setup_hdr   db 'Sphera GUI Control Panel', 0
str_setup_info  db 'System: SpheraOS/32', 0
str_setup_move_tip db 'F9:move/size  Arrows/WASD', 0
str_setup_keys_tip db 'F1-F8:Apps F5:Max F9:Move F10', 0
str_sphera_clock db 'Sphera GUI Clock', 0
str_paint_hint     db '1-8:col G:pick O:open S:save F:name C:clr', 0
str_paint_open     db 'Open', 0
str_paint_save     db 'Save', 0
str_paint_ok_open  db 'BMP loaded (O:open S:save G:pick)', 0
str_paint_ok_save  db 'Saved BMP!', 0
str_paint_err_read db 'Err: cannot read file', 0
str_paint_err_fmt  db 'Err: need 8-bit BMP <=320x200', 0
str_paint_err_save db 'Err: cannot save BMP', 0
str_term_banner db 'SpheraOS/32 Terminal v1.2', 0
str_term_help_tip db 'HELP, PgUp/PgDn scroll, CD/CAT/OPEN', 0
str_term_prompt db '> ', 0

str_cmd_help1   db 'HELP CLS VER TIME DATE PWD', 0
str_cmd_help2   db 'LS DIR CD <d> CAT <f> WIN MAX', 0
str_cmd_help3   db 'OPEN/RUN <app> ECHO <txt> EXIT', 0
str_cmd_help4   db 'WRITE APPEND TOUCH MKDIR RMDIR', 0
str_cmd_help5   db 'DEL REN CP MOVE SYNC FREE DISK', 0
str_cmd_help6   db 'UNAME MEM WHOAMI UPTIME HEAD', 0
str_cmd_help7   db 'TAIL WC HD SEC FSCK POWEROFF', 0
str_cmd_help8   db 'REBOOT HALT DMESG UNPACK-BASEFS', 0
str_cmd_ver     db 'SpheraOS/32 0.95', 0
str_cmd_ok      db 'OK', 0
str_cmd_unknown db 'Unknown command', 0
str_cmd_nofile  db 'File not found', 0
str_cmd_usage_cat db 'Usage: CAT <filename>', 0
str_cmd_usage_open db 'Apps: files clock paint notes setup term', 0
str_cmd_usage_run db 'Usage: RUN <app|file.app>', 0
str_term_trunc  db '[output truncated]', 0
str_term_shell_err db 'Shell bridge unavailable', 0
str_term_unsupported db 'Not available in GUI: EDIT SU LOGOUT INSTALL', 0
str_app_empty   db 'No .APP loaded', 0
str_app_bad     db 'Bad .APP file', 0

cmd_help        db 'HELP', 0
cmd_cls         db 'CLS', 0
cmd_ver         db 'VER', 0
cmd_time        db 'TIME', 0
cmd_date        db 'DATE', 0
cmd_ls          db 'LS', 0
cmd_dir         db 'DIR', 0
cmd_pwd         db 'PWD', 0
cmd_cd          db 'CD', 0
cmd_cat         db 'CAT', 0
cmd_open        db 'OPEN', 0
cmd_win         db 'WIN', 0
cmd_max         db 'MAX', 0
cmd_echo        db 'ECHO', 0
cmd_exit        db 'EXIT', 0
cmd_run         db 'RUN', 0
cmd_exec        db 'EXEC', 0
cmd_edit        db 'EDIT', 0
cmd_pulsar      db 'PULSAR', 0
cmd_su          db 'SU', 0
cmd_logout      db 'LOGOUT', 0
cmd_sph_install db 'SPH-INSTALL', 0

app_files       db 'FILES', 0
app_clock       db 'CLOCK', 0
app_paint       db 'PAINT', 0
app_notes       db 'NOTES', 0
app_setup       db 'SETUP', 0
app_term        db 'TERM', 0

paint_palette   db C_BLACK, C_BLUE, C_GREEN, C_LCYAN, C_RED, C_MAGENTA, C_YELLOW, C_WHITE

sm_0            db 'Explorer', 0
sm_1            db 'Clock', 0
sm_2            db 'Paint', 0
sm_3            db 'Pad', 0
sm_4            db 'Term', 0
sm_5            db 'Control', 0
sm_6            db 'Cascade', 0
sm_7            db 'Tile', 0
sm_8            db 'Exit Sphera', 0

start_labels:
    dd sm_0, sm_1, sm_2, sm_3, sm_4, sm_5, sm_6, sm_7, sm_8

wt_none         db 'Sphera', 0
wt_files        db 'Sphera Explorer', 0
wt_clock        db 'Sphera Clock', 0
wt_notes        db 'Sphera Pad', 0
wt_setup        db 'Sphera Control', 0
wt_paint        db 'Sphera Paint', 0
wt_term         db 'Sphera Term', 0
wt_app          db 'Sphera App', 0

win_titles:
    dd wt_none, wt_files, wt_clock, wt_notes, wt_setup, wt_paint, wt_term, wt_app

root_path       db '/', 0
parent_path     db '..', 0
notes_path      db 'NOTES.TXT', 0

def_rects:
    dd 0,   0, 120, 80
    dd 52,  6, 176, 128
    dd 232, 6, 82,  64
    dd 64,  18, 210, 136
    dd 68,  22, 226, 216
    dd 48,  12, 340, 256
    dd 54,  12, 224, 122
    dd 32,  18, 256, 144

theme_idx       dd 0
str_theme_cfg   db 'THEME.CFG', 0
theme_cfg_buf   dd 0, 0, 0
autostart_mask  dd 3
autostart_sel   dd 0
str_auto_cfg    db 'AUTO.CFG', 0
auto_cfg_buf    dd 0, 0
str_autostart_lbl db 'Autostart:', 0
str_as_files    db 'Files', 0
str_as_clock    db 'Clock', 0
str_as_pad      db 'Pad', 0
str_as_paint    db 'Paint', 0
str_as_term     db 'Term', 0
str_as_ctrl     db 'Control', 0
autostart_btn_ptrs dd str_as_files, str_as_clock, str_as_pad, str_as_paint, str_as_term, str_as_ctrl

str_theme_lbl   db 'Theme:', 0
str_th_95_n     db '95 (Classic)', 0
str_th_xp_n     db 'XP (Luna Blue)', 0
str_th_aur_n    db 'Aurora (Sphera OS)', 0
str_th_emb_n    db 'Ember (Sphera OS)', 0
str_th_ubu_n    db 'Ubuntu (Yaru)', 0
str_th_bsd_n    db 'FreeBSD (Beastie)', 0
str_th_mnt_n    db 'Linux Mint', 0
str_th_kde_n    db 'KDE Plasma Breeze', 0
str_th_mac_n    db 'macOS Waves', 0

str_th_95_b     db '1:95', 0
str_th_xp_b     db '2:XP', 0
str_th_aur_b    db '3:Aurora', 0
str_th_emb_b    db '4:Ember', 0
str_th_ubu_b    db '5:Ubuntu', 0
str_th_bsd_b    db '6:FreeBSD', 0
str_th_mnt_b    db '7:Mint', 0
str_th_kde_b    db '8:KDE', 0
str_th_mac_b    db '9:macOS', 0

theme_name_ptrs dd str_th_95_n, str_th_xp_n, str_th_aur_n, str_th_emb_n
                dd str_th_ubu_n, str_th_bsd_n, str_th_mnt_n, str_th_kde_n
                dd str_th_mac_n
theme_btn_ptrs  dd str_th_95_b, str_th_xp_b, str_th_aur_b, str_th_emb_b
                dd str_th_ubu_b, str_th_bsd_b, str_th_mnt_b, str_th_kde_b
                dd str_th_mac_b

theme_pals:
s95_pal:
    ; 0: 95 (Classic)
    db 0,0,0,       0,0,42,      0,42,0,      0,42,42
    db 42,0,0,      42,0,42,     42,21,0,     49,49,49
    db 28,28,28,    0,0,63,      0,63,0,      0,63,63
    db 63,0,0,      63,0,63,     63,63,0,     63,63,63
    ; 1: XP (Luna Blue)
    db 4,6,10,      0,14,42,     12,42,12,    14,34,58
    db 40,10,10,    36,16,44,    46,36,12,    59,58,54
    db 36,40,46,    0,22,60,     22,54,18,    24,52,63
    db 58,16,12,    54,22,48,    62,56,20,    63,63,63
    ; 2: Aurora (Modern Arctic Slate)
    db 6,8,12,      14,24,36,    22,42,28,    11,20,28
    db 40,16,20,    34,26,42,    44,38,22,    54,56,60
    db 32,36,42,    22,38,52,    36,54,36,    32,56,54
    db 50,22,24,    46,32,48,    58,52,30,    61,62,63
    ; 3: Ember (Modern Graphite & Amber)
    db 6,5,8,       22,10,36,    18,38,24,    18,12,28
    db 42,12,14,    38,18,48,    48,32,12,    55,52,50
    db 34,30,34,    32,18,54,    30,52,28,    62,44,18
    db 58,18,16,    56,22,44,    63,56,22,    63,62,60
    ; 4: Ubuntu (Yaru Aubergine & Orange)
    db 8,6,8,       14,12,14,    20,42,22,    22,6,20
    db 46,14,18,    34,10,28,    48,28,10,    58,56,54
    db 32,28,30,    58,24,8,     32,52,30,    63,36,12
    db 56,16,14,    50,20,40,    63,54,20,    63,62,61
    ; 5: FreeBSD (Beastie Crimson)
    db 6,4,5,       20,6,8,      18,38,20,    16,4,6
    db 38,8,10,     34,12,24,    46,30,12,    56,54,54
    db 34,26,26,    48,8,8,      28,50,26,    62,22,18
    db 60,12,12,    52,18,32,    62,52,18,    63,61,61
    ; 6: Linux Mint (Cinnamon Emerald)
    db 6,8,7,       14,18,16,    16,40,22,    10,22,16
    db 42,14,16,    30,24,40,    44,38,18,    57,59,57
    db 32,38,34,    20,46,26,    36,62,38,    34,60,40
    db 54,18,18,    46,26,44,    60,56,24,    62,63,62
    ; 7: KDE Plasma Breeze
    db 6,8,10,      12,16,22,    18,40,26,    8,18,34
    db 44,14,18,    22,20,44,    44,36,18,    58,59,61
    db 32,36,42,    14,38,58,    28,54,36,    20,52,63
    db 56,18,18,    46,24,48,    62,54,22,    63,63,63
    ; 8: macOS Waves Smooth
    db 6,7,9,       13,15,20,    16,44,28,    18,22,32
    db 42,16,20,    28,22,42,    48,36,18,    59,59,60
    db 38,39,43,    14,34,58,    18,50,26,    26,46,61
    db 60,20,18,    42,26,48,    61,46,14,    63,63,63

mac_sin64:
    db 0, 6, 12, 19, 24, 30, 36, 41, 45, 49, 53, 56, 59, 61, 63, 64
    db 64, 64, 63, 61, 59, 56, 53, 49, 45, 41, 36, 30, 24, 19, 12, 6
    db 0, -6, -12, -19, -24, -30, -36, -41, -45, -49, -53, -56, -59, -61, -63, -64
    db -64, -64, -63, -61, -59, -56, -53, -49, -45, -41, -36, -30, -24, -19, -12, -6

font5x7:
    db 0x00,0x00,0x00,0x00,0x00 ; 32 ' '
    db 0x00,0x00,0x5F,0x00,0x00 ; 33 '!'
    db 0x00,0x07,0x00,0x07,0x00 ; 34 '"'
    db 0x14,0x7F,0x14,0x7F,0x14 ; 35 '#'
    db 0x24,0x2A,0x7F,0x2A,0x12 ; 36 '$'
    db 0x23,0x13,0x08,0x64,0x62 ; 37 '%'
    db 0x36,0x49,0x55,0x22,0x50 ; 38 '&'
    db 0x00,0x05,0x03,0x00,0x00 ; 39 '''
    db 0x00,0x1C,0x22,0x41,0x00 ; 40 '('
    db 0x00,0x41,0x22,0x1C,0x00 ; 41 ')'
    db 0x14,0x08,0x3E,0x08,0x14 ; 42 '*'
    db 0x08,0x08,0x3E,0x08,0x08 ; 43 '+'
    db 0x00,0x50,0x30,0x00,0x00 ; 44 ','
    db 0x08,0x08,0x08,0x08,0x08 ; 45 '-'
    db 0x00,0x60,0x60,0x00,0x00 ; 46 '.'
    db 0x20,0x10,0x08,0x04,0x02 ; 47 '/'
    db 0x3E,0x51,0x49,0x45,0x3E ; 48 '0'
    db 0x00,0x42,0x7F,0x40,0x00 ; 49 '1'
    db 0x42,0x61,0x51,0x49,0x46 ; 50 '2'
    db 0x21,0x41,0x45,0x4B,0x31 ; 51 '3'
    db 0x18,0x14,0x12,0x7F,0x10 ; 52 '4'
    db 0x27,0x45,0x45,0x45,0x39 ; 53 '5'
    db 0x3C,0x4A,0x49,0x49,0x30 ; 54 '6'
    db 0x01,0x71,0x09,0x05,0x03 ; 55 '7'
    db 0x36,0x49,0x49,0x49,0x36 ; 56 '8'
    db 0x06,0x49,0x49,0x29,0x1E ; 57 '9'
    db 0x00,0x36,0x36,0x00,0x00 ; 58 ':'
    db 0x00,0x56,0x36,0x00,0x00 ; 59 ';'
    db 0x08,0x14,0x22,0x41,0x00 ; 60 '<'
    db 0x14,0x14,0x14,0x14,0x14 ; 61 '='
    db 0x00,0x41,0x22,0x14,0x08 ; 62 '>'
    db 0x02,0x01,0x51,0x09,0x06 ; 63 '?'
    db 0x32,0x49,0x79,0x41,0x3E ; 64 '@'
    db 0x7E,0x11,0x11,0x11,0x7E ; 65 'A'
    db 0x7F,0x49,0x49,0x49,0x36 ; 66 'B'
    db 0x3E,0x41,0x41,0x41,0x22 ; 67 'C'
    db 0x7F,0x41,0x41,0x22,0x1C ; 68 'D'
    db 0x7F,0x49,0x49,0x49,0x41 ; 69 'E'
    db 0x7F,0x09,0x09,0x09,0x01 ; 70 'F'
    db 0x3E,0x41,0x49,0x49,0x7A ; 71 'G'
    db 0x7F,0x08,0x08,0x08,0x7F ; 72 'H'
    db 0x00,0x41,0x7F,0x41,0x00 ; 73 'I'
    db 0x20,0x40,0x41,0x3F,0x01 ; 74 'J'
    db 0x7F,0x08,0x14,0x22,0x41 ; 75 'K'
    db 0x7F,0x40,0x40,0x40,0x40 ; 76 'L'
    db 0x7F,0x02,0x0C,0x02,0x7F ; 77 'M'
    db 0x7F,0x04,0x08,0x10,0x7F ; 78 'N'
    db 0x3E,0x41,0x41,0x41,0x3E ; 79 'O'
    db 0x7F,0x09,0x09,0x09,0x06 ; 80 'P'
    db 0x3E,0x41,0x51,0x21,0x5E ; 81 'Q'
    db 0x7F,0x09,0x19,0x29,0x46 ; 82 'R'
    db 0x46,0x49,0x49,0x49,0x31 ; 83 'S'
    db 0x01,0x01,0x7F,0x01,0x01 ; 84 'T'
    db 0x3F,0x40,0x40,0x40,0x3F ; 85 'U'
    db 0x1F,0x20,0x40,0x20,0x1F ; 86 'V'
    db 0x3F,0x40,0x38,0x40,0x3F ; 87 'W'
    db 0x63,0x14,0x08,0x14,0x63 ; 88 'X'
    db 0x07,0x08,0x70,0x08,0x07 ; 89 'Y'
    db 0x61,0x51,0x49,0x45,0x43 ; 90 'Z'
    db 0x00,0x7F,0x41,0x41,0x00 ; 91 '['
    db 0x02,0x04,0x08,0x10,0x20 ; 92 '\'
    db 0x00,0x41,0x41,0x7F,0x00 ; 93 ']'
    db 0x04,0x02,0x01,0x02,0x04 ; 94 '^'
    db 0x40,0x40,0x40,0x40,0x40 ; 95 '_'
    db 0x00,0x03,0x07,0x00,0x00 ; 96 '`'
    db 0x20,0x54,0x54,0x54,0x78 ; 97 'a'
    db 0x7F,0x48,0x44,0x44,0x38 ; 98 'b'
    db 0x38,0x44,0x44,0x44,0x20 ; 99 'c'
    db 0x38,0x44,0x44,0x48,0x7F ; 100 'd'
    db 0x38,0x54,0x54,0x54,0x18 ; 101 'e'
    db 0x08,0x7E,0x09,0x01,0x02 ; 102 'f'
    db 0x0C,0x52,0x52,0x52,0x3E ; 103 'g'
    db 0x7F,0x08,0x04,0x04,0x78 ; 104 'h'
    db 0x00,0x44,0x7D,0x40,0x00 ; 105 'i'
    db 0x20,0x40,0x44,0x3D,0x00 ; 106 'j'
    db 0x7F,0x10,0x28,0x44,0x00 ; 107 'k'
    db 0x00,0x41,0x7F,0x40,0x00 ; 108 'l'
    db 0x7C,0x04,0x18,0x04,0x78 ; 109 'm'
    db 0x7C,0x08,0x04,0x04,0x78 ; 110 'n'
    db 0x38,0x44,0x44,0x44,0x38 ; 111 'o'
    db 0x7C,0x14,0x14,0x14,0x08 ; 112 'p'
    db 0x08,0x14,0x14,0x18,0x7C ; 113 'q'
    db 0x7C,0x08,0x04,0x04,0x08 ; 114 'r'
    db 0x48,0x54,0x54,0x54,0x20 ; 115 's'
    db 0x04,0x3F,0x44,0x40,0x20 ; 116 't'
    db 0x3C,0x40,0x40,0x20,0x7C ; 117 'u'
    db 0x1C,0x20,0x40,0x20,0x1C ; 118 'v'
    db 0x3C,0x40,0x30,0x40,0x3C ; 119 'w'
    db 0x44,0x28,0x10,0x28,0x44 ; 120 'x'
    db 0x0C,0x50,0x50,0x50,0x3C ; 121 'y'
    db 0x44,0x64,0x54,0x4C,0x44 ; 122 'z'
    db 0x00,0x08,0x36,0x41,0x00 ; 123 '{'
    db 0x00,0x00,0x7F,0x00,0x00 ; 124 '|'
    db 0x00,0x41,0x36,0x08,0x00 ; 125 '}'
    db 0x08,0x04,0x08,0x10,0x08 ; 126 '~'

align 4
boot_done       dd 0
boot_sel        dd 0
mouse_enabled   dd 0
mouse_mode      dd 0
mouse_x         dd 160
mouse_y         dd 100
prev_btn        dd 0
m_tmp_btn       dd 0
dragging_win    dd -1
resizing_win    dd -1
resize_off_x    dd 0
resize_off_y    dd 0
drag_off_x      dd 0
drag_off_y      dd 0
ctrl_held       dd 0

dirty           dd 1
clip_l          dd 0
clip_t          dd 0
clip_r          dd SCR_W
clip_b          dd SCR_H

nwin            dd 0
wins            times MAX_WIN*WIN_SIZE db 0
win_tmp         times WIN_SIZE db 0
bf_index        dd 0
sw_type         dd 0
wn_type         dd 0
wn_slot         dd -1
wn_off          dd 0
tile_w          dd 0

start_open      dd 0
start_sel       dd 0
sm_h            dd 0

clock_div       dd 0
last_sec        dd -1
cur_time        dd 0
cur_date        dd 0
time_str        times 16 db 0
tray_str        times 16 db 0
date_str        times 16 db 0

bv_x            dd 0
bv_y            dd 0
bv_w            dd 0
bv_h            dd 0
dc_x            dd 0
dc_y            dd 0
dc_col          dd 0
dc_glyph        dd 0

ic_x            dd 0
ic_y            dd 0
ic_lbl          dd 0
ic_col          dd 0

dw_idx          dd 0
dw_x            dd 0
dw_y            dd 0
dw_w            dd 0
dw_h            dd 0
dw_type         dd 0
dw_flags        dd 0
dw_app          dd -1
dw_active       dd 0
cli_x           dd 0
cli_y           dd 0
cli_w           dd 0
cli_h           dd 0

path            times 128 db 0
files_nent      dd 0
files_sel       dd 0
files_scroll    dd 0
files_vis_rows  dd 8
raw_dir_idx     dd 0
f_col           dd C_BLACK
f_ent_ptr       dd 0
fe_name_ptr     dd 0
dir_entry_buf   times 20 db 0
name83_fmt      times 16 db 0
dir_tmp_name    times 16 db 0
files_list      times MAX_ENT*16 db 0
files_buf       times MAX_ENT*ENT_SIZE db 0

notes_loaded    dd 0
notes_len       dd 0
notes_cur       dd 0
notes_scroll    dd 0
notes_xoff      dd 0
notes_modified  db 0
                times 3 db 0
notes_max_x     dd 0
notes_vis_cols  dd 28
notes_vis_rows  dd 10
notes_draw_cur_done dd 0
notes_cur_file  times 64 db 0
notes_buf       times NOTES_MAX db 0

paint_w          dd PAINT_DEF_W
paint_h          dd PAINT_DEF_H
paint_col_idx    dd 0
paint_cx         dd 0
paint_cy         dd 0
paint_has_bmp    dd 0
paint_status_ptr dd str_paint_hint
paint_fname_len  dd 8
paint_fname      db 'TEST.BMP', 0
                 times 55 db 0
paint_edit_mode  db 0
paint_custom_col db 0
paint_picked_col db 0
paint_best_idx   db 0
paint_best_dist  dd 0
paint_save_total dd 0
paint_save_imgsz dd 0
paint_gui_to_bmp times 16 db 0
paint_bmp_pal    times 256*4 db 0

term_in_len     dd 0
term_in         times TERM_IN_MAX db 0
term_hist_cnt   dd 0
term_hist_pos   dd -1
term_hist       times TERM_HIST_MAX*TERM_IN_MAX db 0
cat_buf         times CAT_BUF_MAX db 0

; console-buffer terminal state with a runtime-sized grid
SHELL_BUF_MAX   equ 8192
term_cols       dd 34
term_vis_rows   dd 10
term_screen     times TERM_LINES*TERM_MAX_COLS db 0
term_snap       times TERM_LINES*TERM_MAX_COLS db 0
term_cur_x      dd 0
term_cur_y      dd 0
term_top_line   dd 0
term_in_buf2    times 64 db 0
term_cmd_buf    times 16 db 0
term_arg_buf    times 64 db 0
t_row           dd 0
t_col           dd 0
tr_new_cols     dd 0
tr_new_rows     dd 0
tr_old_cols     dd 0
tr_old_cur_x    dd 0
tr_old_cur_y    dd 0
tr_last_row     dd 0
term_shell_len  dd 0
term_shell_buf  times SHELL_BUF_MAX db 0

; .APP host state (multi-instance)
app_name_ptr    dd 0
app_cur_slot    dd -1
app_base        dd 0
app_ctx         times 6 dd 0
app_clip        times 4 dd 0
app_w           dd 0
app_h           dd 0
app_step_x      dd 0
app_step_y      dd 0
app_start_fx    dd 0
app_copy_w      dd 0
app_copy_h      dd 0
app_dst_ptr     dd 0
app_src_back    dd 0
app_slot_used   times MAX_APP dd 0
app_heap_ptr    dd APP_HEAP_BASE

anim_div        dd 0
move_mode       dd 0
resize_mode     dd 0
app_kbd_grab    dd 0
str_grab_badge  db '[GRAB]', 0

; custom desktop shortcuts (.APP files from /GAMES)
DESK_MAX        equ 24
desk_n          dd 0
desk_names      times DESK_MAX*12 db 0
icon_move_mode  dd 0
icon_sel        dd 0
dragging_icon   dd -1
icon_drag_moved dd 0
icon_drag_sx    dd 0
icon_drag_sy    dd 0
icon_drag_ox    dd 0
icon_drag_oy    dd 0
icon_x          dd 8, 8, 8, 8
                times DESK_MAX dd 0
icon_y          dd 8, 52, 96, 140
                times DESK_MAX dd 0
icons_cfg_buf   times 512 db 0
desk_path_tmp   times 64 db 0
desk_lbl_tmp    times 16 db 0
fb_addr         dd 0xA0000
backbuf         equ 0x500000
paint_buf       equ 0x5C0000    ; 320*200 = 64000 bytes (free before 0x5D0000)
paint_file_buf  equ 0x690000    ; 70000 bytes BMP I/O (free above APP slots)


; =============================================================================
;  UHCI USB HID Boot Mouse Driver (standalone)
; =============================================================================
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

UHCI_TERM       equ 1
UHCI_QH         equ 2

UHCI_TD_ACTLEN  equ 0x000007FF
UHCI_TD_NAK     equ 0x00080000
UHCI_TD_FATAL   equ 0x00760000      ; bitstuff|crc|babble|dberr|stalled
UHCI_TD_ERR     equ 0x007E0000      ; bitstuff|crc|nak|babble|dberr|stalled
UHCI_TD_ACTIVE  equ 0x00800000

pci_read32:
    push edx
    mov dx, 0xCF8
    out dx, eax
    mov dx, 0xCFC
    in eax, dx
    pop edx
    ret

pci_write32:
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

usb_delay:
    pushad
    imul ecx, ebx, 12000
    test ecx, ecx
    jnz .loop
    mov ecx, 12000
.loop:
    pause
    loop .loop
    popad
    ret

usb_scan_pci:
    pushad
    mov byte [usb_present], 0
    mov dword [usb_hc_base], 0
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
    cmp eax, 0x000C0300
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

    mov eax, [usb_pci_addr]
    or eax, 0x80000004
    call pci_read32
    or ax, 0x0005
    mov ebx, eax
    mov eax, [usb_pci_addr]
    or eax, 0x80000004
    call pci_write32

    mov byte [usb_present], 1
    popad
    ret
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

usb_control:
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

usb_arm_interrupt:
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

usb_enumerate:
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
    call usb_control
    jc .fail
    cmp byte [USB_DESC], 18
    jb .fail
    cmp byte [USB_DESC+1], 1
    jne .fail
    mov ax, [USB_DESC+8]
    mov [usb_vendor], ax
    mov ax, [USB_DESC+10]
    mov [usb_product], ax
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
    call usb_control
    jc .fail
    mov byte [usb_addr], 1
    mov ebx, 10
    call usb_delay

    mov byte [usb_req_type], 0x80
    mov byte [usb_req], 6
    mov word [usb_req_val], 0x0200
    mov word [usb_req_idx], 0
    mov word [usb_req_len], 9
    mov dword [usb_req_data], USB_DESC
    call usb_control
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
    call usb_control
    jc .fail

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
    cmp dl, 4
    jne .not_iface
    mov byte [usb_iface_found], 0
    cmp byte [edi+5], 3
    jne .next_desc
    cmp byte [edi+6], 1
    jne .next_desc
    cmp byte [edi+7], 2
    jne .next_desc
    mov al, [edi+2]
    mov [usb_iface], al
    mov byte [usb_iface_found], 1
    jmp .next_desc
.not_iface:
    cmp dl, 5
    jne .next_desc
    cmp byte [usb_iface_found], 0
    je .next_desc
    mov al, [edi+2]
    test al, 0x80
    jz .next_desc
    mov dl, [edi+3]
    and dl, 3
    cmp dl, 3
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

    mov byte [usb_req_type], 0x00
    mov byte [usb_req], 9
    mov word [usb_req_val], 1
    mov word [usb_req_idx], 0
    mov word [usb_req_len], 0
    mov dword [usb_req_data], 0
    call usb_control
    jc .fail

    mov byte [usb_req_type], 0x21
    mov byte [usb_req], 0x0B
    mov word [usb_req_val], 0
    movzx eax, byte [usb_iface]
    mov [usb_req_idx], ax
    mov word [usb_req_len], 0
    mov dword [usb_req_data], 0
    call usb_control
    jc .fail

    mov byte [usb_req_type], 0x21
    mov byte [usb_req], 0x0A
    mov word [usb_req_val], 0
    movzx eax, byte [usb_iface]
    mov [usb_req_idx], ax
    mov word [usb_req_len], 0
    mov dword [usb_req_data], 0
    call usb_control
    jc .fail

    call usb_arm_interrupt
    mov byte [usb_mouse_ready], 1
    mov byte [usb_mouse_present], 1
    mov byte [usb_mouse_type], 2
    popad
    clc
    ret
.fail:
    mov byte [usb_mouse_ready], 0
    popad
    stc
    ret

usb_mouse_init:
    pushad
    mov byte [usb_mouse_ready], 0
    mov byte [usb_present], 0

    call usb_scan_pci
    cmp byte [usb_present], 0
    je .none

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
    mov ebx, 10
    call usb_delay

    in ax, dx
    or ax, 0x000A
    out dx, ax
    in ax, dx
    test ax, 0x0004
    jnz .enabled
    or ax, 0x0004
    out dx, ax
    mov ebx, 10
    call usb_delay
    in ax, dx
    test ax, 0x0004
    jz .next_port
.enabled:
    call usb_enumerate
    jnc .found

.next_port:
    inc byte [usb_port]
    cmp byte [usb_port], 2
    jb .port

.none:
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

    mov eax, [USB_TD_INT+4]
    test eax, UHCI_TD_ACTIVE
    jnz .ret

    test eax, UHCI_TD_ERR
    jnz .rearm

    mov ecx, eax
    inc ecx
    and ecx, UHCI_TD_ACTLEN
    cmp ecx, 3
    jb .rearm

    mov al, [USB_REPORT]
    and eax, 0x07
    mov [usb_mbtn], eax

    movsx eax, byte [USB_REPORT+1]
    add [usb_mx], eax
    cmp dword [usb_mx], 0
    jge .dx_min
    mov dword [usb_mx], 0
.dx_min:
    cmp dword [usb_mx], SCR_W - 1
    jle .dy
    mov dword [usb_mx], SCR_W - 1

.dy:
    movsx eax, byte [USB_REPORT+2]
    add [usb_my], eax
    cmp dword [usb_my], 0
    jge .dy_min
    mov dword [usb_my], 0
.dy_min:
    cmp dword [usb_my], SCR_H - 1
    jle .wheel
    mov dword [usb_my], SCR_H - 1
.wheel:
    cmp ecx, 4
    jb .packet_done
    movsx eax, byte [USB_REPORT+3]
    add [usb_mwheel], eax
.packet_done:
    inc dword [usb_pkt_count]
    xor dword [usb_int_toggle], 1

.rearm:
    call usb_arm_interrupt
.ret:
    ret

align 4
usb_mx              dd 160
usb_my              dd 100
usb_mbtn            dd 0
usb_mwheel          dd 0
usb_pkt_count       dd 0
usb_last_pkt        dd 0
usb_hc_base         dd 0
usb_pci_addr        dd 0
usb_present         db 0
usb_low_speed       db 0
usb_mouse_ready     db 0
usb_mouse_present   db 0
usb_mouse_type      db 0
usb_addr            db 0
usb_ep_max          db 8
usb_ep              db 0
usb_ep_maxpkt       dw 8
usb_interval        db 0
usb_iface           db 0
usb_iface_found     db 0
usb_endpoint_found  db 0
usb_port            db 0
usb_vendor          dw 0
usb_product         dw 0
usb_config_len      dd 0
usb_int_toggle      dd 0
usb_req_type        db 0
usb_req             db 0
usb_req_val         dw 0
usb_req_idx         dw 0
usb_req_len         dw 0
usb_req_data        dd 0
usb_td_chunk        dw 0


; =============================================================================
;  macOS Top Menu Bar & Floating Bottom Dock (theme_idx == 8)
; =============================================================================
mac_dark_mode   dd 0
mac_menu_open   dd 0                ; 0=none, 1=File, 2=View, 3=Go, 4=Window, 5=Help
mac_menu_sel    dd 0
mac_help_open   dd 0
dock_kbd_active dd 0
dock_kbd_sel    dd 0

str_mac_menus   db 'File   View   Go   Window   Help', 0
str_mac_term    db '>_', 0
str_mac_dk_hint db 'Ctrl+G:Dock  1-9:Pin  <-/->  Enter', 0

; Dropdown menu items (each menu has 2-4 entries)
str_m_file_1    db 'New Pad', 0
str_m_file_2    db 'Open Files', 0
str_m_file_3    db 'Terminal', 0
str_m_file_4    db 'Close Window', 0

str_m_view_1    db 'Toggle Dark', 0
str_m_view_2    db 'Control Panel', 0
str_m_view_3    db 'Refresh', 0

str_m_go_1      db 'Root (/)', 0
str_m_go_2      db 'Files', 0
str_m_go_3      db 'Terminal', 0
str_m_go_4      db 'Paint', 0

str_m_win_1     db 'Next Window', 0
str_m_win_2     db 'Max / Restore', 0
str_m_win_3     db 'Close Active', 0

str_m_help_1    db 'Shortcuts', 0
str_m_help_2    db 'About Sphera', 0

str_help_t1     db 'SpheraOS / macOS Waves Shortcuts', 0
str_help_t2     db 'F1..F8:Apps  F9:Move  Ctrl+K:Close', 0
str_help_t3     db 'Ctrl+D : Toggle Dark / Light Mode', 0
str_help_t4     db 'Ctrl+G : Dock & Pinned Apps Keys', 0
str_help_t5     db 'Click anywhere or press Esc', 0

mac_menu_xs     dd 64, 104, 146, 176, 232
mac_menu_cnts   dd 4, 3, 4, 3, 2
mac_menu_items:
    dd str_m_file_1, str_m_file_2, str_m_file_3, str_m_file_4
    dd str_m_view_1, str_m_view_2, str_m_view_3, 0
    dd str_m_go_1,   str_m_go_2,   str_m_go_3,   str_m_go_4
    dd str_m_win_1,  str_m_win_2,  str_m_win_3,  0
    dd str_m_help_1, str_m_help_2, 0,            0

toggle_mac_dark_mode:
    xor dword [mac_dark_mode], 1
    call palette_set
    call save_theme_cfg
    mov dword [dirty], 1
    ret

draw_macos_bars:
    ; Top Menu Bar (Light or Dark frosted)
    xor eax, eax
    xor ebx, ebx
    mov ecx, SCR_W
    mov edx, TASKBAR_H
    mov esi, 246
    call fill_rect

    xor eax, eax
    mov ebx, TASKBAR_H - 1
    mov ecx, SCR_W
    mov edx, 1
    mov esi, 247
    call fill_rect

    ; Active menu highlight pill on topbar
    mov eax, [mac_menu_open]
    test eax, eax
    jz .no_top_hi
    dec eax
    cmp eax, 5
    jae .no_top_hi
    mov eax, [mac_menu_xs + eax*4]
    sub eax, 4
    mov ebx, 1
    mov ecx, 42
    mov edx, TASKBAR_H - 2
    mov esi, C_BLUE
    call draw_pill
.no_top_hi:

    ; Logo dot + 'Sphera' + 'File   View   Go   Window   Help'
    mov edx, C_BLACK
    cmp dword [mac_dark_mode], 0
    je .top_txt_ok
    mov edx, C_WHITE
.top_txt_ok:
    push edx
    mov eax, 8
    mov ebx, 2
    mov esi, edx
    call draw_circle_9x9
    pop edx

    mov eax, 21
    mov ebx, 3
    mov esi, str_sphera_btn
    call draw_string

    mov eax, 68
    mov ebx, 3
    mov esi, str_mac_menus
    call draw_string

    ; Top-right clock
    mov eax, SCR_W - 56
    mov ebx, 3
    mov esi, time_str
    call draw_string

    ; Floating Bottom Dock (y = SCR_H - 34, h = 30)
    mov eax, [dock_count]
    imul eax, 58
    add eax, 160 + 6 + 12
    cmp dword [dock_count], MAX_DOCK
    jae .dk_no_plus
    add eax, 34
.dk_no_plus:
    mov [dock_w], eax
    mov ebx, SCR_W
    sub ebx, eax
    shr ebx, 1
    mov [dock_x], ebx

    ; Dock rounded pill
    mov eax, [dock_x]
    mov ebx, SCR_H - 34
    mov ecx, [dock_w]
    mov edx, 30
    mov esi, 247
    call draw_pill

    mov eax, [dock_x]
    inc eax
    mov ebx, SCR_H - 33
    mov ecx, [dock_w]
    sub ecx, 2
    mov edx, 28
    mov esi, 246
    call draw_pill

    ; 4 graphical app icons
    mov edi, [dock_x]
    add edi, 6

    ; 0: Files
    lea eax, [edi + 5]
    mov ebx, SCR_H - 30
    mov ecx, 26
    mov edx, 22
    mov esi, 248
    call draw_pill
    lea eax, [edi + 7]
    mov ebx, SCR_H - 27
    mov ecx, 10
    mov edx, 3
    mov esi, C_LCYAN
    call fill_rect
    lea eax, [edi + 7]
    mov ebx, SCR_H - 24
    mov ecx, 22
    mov edx, 13
    mov esi, C_WHITE
    call draw_pill
    add edi, 40

    ; 1: Term
    lea eax, [edi + 5]
    mov ebx, SCR_H - 30
    mov ecx, 26
    mov edx, 22
    mov esi, 249
    call draw_pill
    lea eax, [edi + 10]
    mov ebx, SCR_H - 24
    mov esi, str_mac_term
    mov edx, C_LGREEN
    call draw_string
    add edi, 40

    ; 2: Pad
    lea eax, [edi + 5]
    mov ebx, SCR_H - 30
    mov ecx, 26
    mov edx, 22
    mov esi, C_WHITE
    call draw_pill
    lea eax, [edi + 5]
    mov ebx, SCR_H - 30
    mov ecx, 26
    mov edx, 6
    mov esi, 250
    call draw_pill
    lea eax, [edi + 9]
    mov ebx, SCR_H - 21
    mov ecx, 18
    mov edx, 1
    mov esi, 247
    call fill_rect
    lea eax, [edi + 9]
    mov ebx, SCR_H - 17
    mov ecx, 14
    mov edx, 1
    mov esi, 247
    call fill_rect
    add edi, 40

    ; 3: Paint
    lea eax, [edi + 5]
    mov ebx, SCR_H - 30
    mov ecx, 26
    mov edx, 22
    mov esi, 251
    call draw_pill
    lea eax, [edi + 9]
    mov ebx, SCR_H - 26
    mov ecx, 5
    mov edx, 5
    mov esi, C_YELLOW
    call fill_rect
    lea eax, [edi + 17]
    mov ebx, SCR_H - 26
    mov ecx, 5
    mov edx, 5
    mov esi, C_LCYAN
    call fill_rect
    lea eax, [edi + 13]
    mov ebx, SCR_H - 18
    mov ecx, 6
    mov edx, 5
    mov esi, C_WHITE
    call fill_rect
    add edi, 40

.dk_div:
    mov eax, edi
    mov ebx, SCR_H - 29
    mov ecx, 1
    mov edx, 20
    mov esi, 247
    call fill_rect
    add edi, 6

    ; Pinned file pills
    xor ecx, ecx
.dk_pin_lp:
    cmp ecx, [dock_count]
    jae .dk_plus
    push ecx
    mov eax, edi
    mov ebx, SCR_H - 29
    mov ecx, 54
    mov edx, 20
    mov esi, 252
    call draw_pill
    pop ecx
    push ecx
    mov eax, ecx
    imul eax, 12
    lea esi, [dock_labels + eax]
    mov eax, edi
    add eax, 4
    mov ebx, SCR_H - 23
    mov edx, C_WHITE
    call draw_string
    pop ecx
    add edi, 58
    inc ecx
    jmp .dk_pin_lp

.dk_plus:
    cmp dword [dock_count], MAX_DOCK
    jae .dk_kbd_ui
    mov eax, edi
    mov ebx, SCR_H - 29
    mov ecx, 30
    mov edx, 20
    mov esi, C_GREEN
    call draw_pill
    mov eax, edi
    add eax, 4
    mov ebx, SCR_H - 23
    mov esi, str_dk_pin
    mov edx, C_WHITE
    call draw_string

.dk_kbd_ui:
    ; Dock keyboard launcher indicator
    cmp dword [dock_kbd_active], 0
    je .dk_draw_menu
    mov ecx, [dock_kbd_sel]
    mov eax, [dock_x]
    add eax, 6
    cmp ecx, 4
    jae .dk_sel_pin
    imul ecx, 40
    add eax, ecx
    mov ecx, 36
    jmp .dk_sel_bar
.dk_sel_pin:
    sub ecx, 4
    imul ecx, 58
    add eax, 166
    add eax, ecx
    mov ecx, 54
.dk_sel_bar:
    mov ebx, SCR_H - 36
    mov edx, 2
    mov esi, C_YELLOW
    call fill_rect
    mov eax, [dock_x]
    mov ebx, SCR_H - 46
    mov esi, str_mac_dk_hint
    mov edx, C_WHITE
    call draw_string

.dk_draw_menu:
    ; Open dropdown menu from topbar
    mov eax, [mac_menu_open]
    test eax, eax
    jz .dk_draw_help
    dec eax
    cmp eax, 5
    jae .dk_draw_help
    mov edi, [mac_menu_xs + eax*4]
    mov ecx, [mac_menu_cnts + eax*4]
    imul edx, ecx, 16
    add edx, 8
    push eax
    push ecx
    mov eax, edi
    mov ebx, TASKBAR_H + 1
    mov ecx, 118
    mov esi, 247
    call draw_pill
    pop ecx
    pop eax
    push eax
    push ecx
    mov eax, edi
    inc eax
    mov ebx, TASKBAR_H + 2
    mov ecx, 116
    sub edx, 2
    mov esi, 253
    call fill_rect
    pop ecx
    pop eax

    shl eax, 2
    xor ebx, ebx
.mm_row:
    cmp ebx, ecx
    jae .dk_draw_help
    push eax
    push ebx
    push ecx
    mov edx, ebx
    imul edx, 16
    add edx, TASKBAR_H + 5
    cmp ebx, [mac_menu_sel]
    jne .mm_no_hi
    push edx
    lea eax, [edi + 3]
    mov ebx, edx
    sub ebx, 2
    mov ecx, 112
    mov edx, 14
    mov esi, C_BLUE
    call draw_pill
    pop edx
.mm_no_hi:
    mov eax, [esp + 8]
    add eax, [esp + 4]
    mov esi, [mac_menu_items + eax*4]
    lea eax, [edi + 8]
    mov ebx, edx
    mov edx, C_BLACK
    cmp dword [mac_dark_mode], 0
    je .mm_col_ok
    mov edx, C_WHITE
.mm_col_ok:
    mov ecx, [esp + 4]
    cmp ecx, [mac_menu_sel]
    jne .mm_draw_str
    mov edx, C_WHITE
.mm_draw_str:
    call draw_string
    pop ecx
    pop ebx
    pop eax
    inc ebx
    jmp .mm_row

.dk_draw_help:
    cmp dword [mac_help_open], 0
    je .dk_done
    mov eax, 330
    mov ebx, 220
    mov ecx, 364
    mov edx, 112
    mov esi, 247
    call draw_pill
    mov eax, 332
    mov ebx, 222
    mov ecx, 360
    mov edx, 108
    mov esi, 253
    call fill_rect
    mov edx, C_BLACK
    cmp dword [mac_dark_mode], 0
    je .hlp_col_ok
    mov edx, C_WHITE
.hlp_col_ok:
    mov eax, 348
    mov ebx, 236
    mov esi, str_help_t1
    call draw_string
    mov eax, 348
    mov ebx, 254
    mov esi, str_help_t2
    call draw_string
    mov eax, 348
    mov ebx, 270
    mov esi, str_help_t3
    call draw_string
    mov eax, 348
    mov ebx, 286
    mov esi, str_help_t4
    call draw_string
    mov eax, 348
    mov ebx, 306
    mov esi, str_help_t5
    mov edx, C_BLUE
    call draw_string

.dk_done:
    popad
    ret

; Topbar click (EAX=mouse_x)
mac_topbar_click:
    pushad
    cmp eax, 62
    ja .chk_file
    xor dword [start_open], 1
    mov dword [start_sel], 0
    mov dword [mac_menu_open], 0
    jmp .done
.chk_file:
    mov dword [start_open], 0
    cmp eax, 102
    ja .chk_view
    mov ecx, 1
    jmp .tog
.chk_view:
    cmp eax, 144
    ja .chk_go
    mov ecx, 2
    jmp .tog
.chk_go:
    cmp eax, 174
    ja .chk_win
    mov ecx, 3
    jmp .tog
.chk_win:
    cmp eax, 230
    ja .chk_help
    mov ecx, 4
    jmp .tog
.chk_help:
    cmp eax, 272
    ja .close
    mov ecx, 5
.tog:
    cmp [mac_menu_open], ecx
    je .close
    mov [mac_menu_open], ecx
    mov dword [mac_menu_sel], 0
    jmp .done
.close:
    mov dword [mac_menu_open], 0
.done:
    popad
    ret

; Dropdown click (EAX=mouse_x, EBX=mouse_y) -> EAX=1 if handled, 0 otherwise
mac_menu_click:
    push ebx
    push ecx
    push edx
    push edi
    mov ecx, [mac_menu_open]
    test ecx, ecx
    jz .miss
    dec ecx
    mov edi, [mac_menu_xs + ecx*4]
    cmp eax, edi
    jl .miss
    add edi, 118
    cmp eax, edi
    jg .miss
    mov edx, [mac_menu_cnts + ecx*4]
    mov eax, ebx
    sub eax, TASKBAR_H + 3
    jl .miss
    shr eax, 4
    cmp eax, edx
    jae .miss
    mov [mac_menu_sel], eax
    call mac_menu_exec
    mov eax, 1
    jmp .ret
.miss:
    xor eax, eax
.ret:
    pop edi
    pop edx
    pop ecx
    pop ebx
    ret

mac_menu_handle_key:
    push ebx
    push ecx
    mov ecx, [mac_menu_open]
    test ecx, ecx
    jz .no
    dec ecx
    mov ebx, [mac_menu_cnts + ecx*4]
    cmp ebp, 27
    je .esc
    cmp ebp, 13
    je .ent
    cmp ebp, 0x148
    je .up
    cmp ebp, 0x150
    je .dn
    cmp ebp, 0x14B
    je .lt
    cmp ebp, 0x14D
    je .rt
.no:
    xor eax, eax
    pop ecx
    pop ebx
    ret
.up:
    cmp dword [mac_menu_sel], 0
    jle .handled
    dec dword [mac_menu_sel]
    jmp .handled
.dn:
    mov eax, [mac_menu_sel]
    inc eax
    cmp eax, ebx
    jae .handled
    mov [mac_menu_sel], eax
    jmp .handled
.lt:
    cmp dword [mac_menu_open], 1
    jle .handled
    dec dword [mac_menu_open]
    mov dword [mac_menu_sel], 0
    jmp .handled
.rt:
    cmp dword [mac_menu_open], 5
    jae .handled
    inc dword [mac_menu_open]
    mov dword [mac_menu_sel], 0
    jmp .handled
.ent:
    call mac_menu_exec
    jmp .handled
.esc:
    mov dword [mac_menu_open], 0
.handled:
    mov eax, 1
    pop ecx
    pop ebx
    ret

mac_menu_exec:
    pushad
    mov eax, [mac_menu_open]
    mov ebx, [mac_menu_sel]
    mov dword [mac_menu_open], 0
    cmp eax, 1
    je .m_file
    cmp eax, 2
    je .m_view
    cmp eax, 3
    je .m_go
    cmp eax, 4
    je .m_win
    cmp eax, 5
    je .m_help
    jmp .done
.m_file:
    cmp ebx, 0
    je .act_pad
    cmp ebx, 1
    je .act_files
    cmp ebx, 2
    je .act_term
    jmp .act_close
.m_view:
    cmp ebx, 0
    je .act_dark
    cmp ebx, 1
    je .act_ctrl
    jmp .done
.m_go:
    cmp ebx, 0
    je .act_root
    cmp ebx, 1
    je .act_files
    cmp ebx, 2
    je .act_term
    jmp .act_paint
.m_win:
    cmp ebx, 0
    je .act_next
    cmp ebx, 1
    je .act_max
    jmp .act_close
.m_help:
    mov dword [mac_help_open], 1
    jmp .done

.act_pad:
    mov eax, T_NOTES
    call show_window
    jmp .done
.act_files:
    mov eax, T_FILES
    call show_window
    jmp .done
.act_term:
    mov eax, T_TERM
    call show_window
    jmp .done
.act_paint:
    mov eax, T_PAINT
    call show_window
    jmp .done
.act_ctrl:
    mov eax, T_SETUP
    call show_window
    jmp .done
.act_root:
    mov byte [path], '/'
    mov byte [path + 1], 0
    call files_load_dir
    mov eax, T_FILES
    call show_window
    jmp .done
.act_dark:
    call toggle_mac_dark_mode
    jmp .done
.act_close:
    cmp dword [nwin], 0
    je .done
    mov eax, [nwin]
    dec eax
    call close_win
    jmp .done
.act_next:
    cmp dword [nwin], 1
    jbe .done
    xor eax, eax
    call bring_front
    jmp .done
.act_max:
    call toggle_max
.done:
    popad
    ret

; Dock Keyboard Launcher (F12 / Ctrl+G)
dock_kbd_handle_key:
    push ebx
    push ecx
    mov ebx, 4
    add ebx, [dock_count]           ; total selectable dock items
    cmp ebp, 27
    je .esc
    cmp ebp, 13
    je .ent
    cmp ebp, 0x14B                  ; Left
    je .lt
    cmp ebp, 0x14D                  ; Right
    je .rt
    cmp ebp, '1'
    jl .no
    cmp ebp, '9'
    jg .no
    mov ecx, ebp
    sub ecx, '1'
    cmp ecx, [dock_count]
    jae .handled
    call dock_open_item
    mov dword [dock_kbd_active], 0
    jmp .handled
.lt:
    cmp dword [dock_kbd_sel], 0
    jle .handled
    dec dword [dock_kbd_sel]
    jmp .handled
.rt:
    mov eax, [dock_kbd_sel]
    inc eax
    cmp eax, ebx
    jae .handled
    mov [dock_kbd_sel], eax
    jmp .handled
.ent:
    mov ecx, [dock_kbd_sel]
    cmp ecx, 4
    jae .launch_pin
    mov eax, [dock_app_types + ecx*4]
    call show_window
    mov dword [dock_kbd_active], 0
    jmp .handled
.launch_pin:
    sub ecx, 4
    cmp ecx, [dock_count]
    jae .esc
    call dock_open_item
    mov dword [dock_kbd_active], 0
    jmp .handled
.esc:
    mov dword [dock_kbd_active], 0
.handled:
    mov eax, 1
    pop ecx
    pop ebx
    ret
.no:
    xor eax, eax
    pop ecx
    pop ebx
    ret

dock_handle_click:
    pushad
    mov eax, [mouse_x]
    mov ebx, [dock_x]
    cmp eax, ebx
    jl .done
    add ebx, [dock_w]
    cmp eax, ebx
    jge .done

    mov esi, [dock_x]
    add esi, 6
    xor ecx, ecx
.chk_apps:
    cmp ecx, 4
    jae .chk_pins
    mov edx, esi
    add edx, 36
    cmp eax, esi
    jl .next_app
    cmp eax, edx
    jge .next_app
    mov eax, [dock_app_types + ecx*4]
    call show_window
    jmp .done
.next_app:
    add esi, 40
    inc ecx
    jmp .chk_apps

.chk_pins:
    add esi, 6
    xor ecx, ecx
.chk_pin_lp:
    cmp ecx, [dock_count]
    jae .chk_plus
    mov edx, esi
    add edx, 54
    cmp eax, esi
    jl .next_pin
    cmp eax, edx
    jge .next_pin
    call dock_open_item
    jmp .done
.next_pin:
    add esi, 58
    inc ecx
    jmp .chk_pin_lp

.chk_plus:
    cmp dword [dock_count], MAX_DOCK
    jae .done
    mov edx, esi
    add edx, 30
    cmp eax, esi
    jl .done
    cmp eax, edx
    jge .done
    call dock_toggle_selected_file
.done:
    popad
    ret

; Build full path of selected file in Files into tmp_full_path, short label in tmp_short_lbl
files_build_sel_path:
    pushad
    mov eax, [files_nent]
    test eax, eax
    jz .fail
    mov eax, [files_sel]
    cmp eax, [files_nent]
    jae .fail
    imul eax, eax, 16
    add eax, files_list
    test byte [eax+11], 0x10        ; ignore directories
    jnz .fail
    mov esi, eax
    mov edi, name83_fmt
    call format_83_name

    ; Copy up to 8 chars into tmp_short_lbl
    mov esi, name83_fmt
    mov edi, tmp_short_lbl
    mov ecx, 8
.lbl_lp:
    lodsb
    stosb
    test al, al
    jz .lbl_ok
    loop .lbl_lp
    mov byte [edi], 0
.lbl_ok:
    ; Build full path: path + ('/' if needed) + name83_fmt
    mov esi, path
    mov edi, tmp_full_path
.p_lp:
    lodsb
    test al, al
    jz .p_done
    stosb
    jmp .p_lp
.p_done:
    cmp edi, tmp_full_path
    je .add_sl
    cmp byte [edi-1], '/'
    je .no_sl
.add_sl:
    mov byte [edi], '/'
    inc edi
.no_sl:
    mov esi, name83_fmt
.f_lp:
    lodsb
    stosb
    test al, al
    jnz .f_lp
    popad
    mov eax, 1
    ret
.fail:
    popad
    xor eax, eax
    ret

dock_toggle_selected_file:
    pushad
    call files_build_sel_path
    test eax, eax
    jz .done

    ; Check if already pinned -> remove
    xor ecx, ecx
.find_lp:
    cmp ecx, [dock_count]
    jae .add_new
    mov eax, ecx
    shl eax, 6                      ; * 64
    lea esi, [dock_paths + eax]
    mov edi, tmp_full_path
    call str_eq
    test eax, eax
    jnz .remove_idx
    inc ecx
    jmp .find_lp

.remove_idx:
    mov eax, ecx
    inc eax
    cmp eax, [dock_count]
    jae .dec_cnt
.shift_lp:
    mov esi, eax
    shl esi, 6
    lea esi, [dock_paths + esi]
    mov edi, eax
    dec edi
    shl edi, 6
    lea edi, [dock_paths + edi]
    push ecx
    mov ecx, 64
    rep movsb
    pop ecx

    mov esi, eax
    imul esi, 12
    lea esi, [dock_labels + esi]
    mov edi, eax
    dec edi
    imul edi, 12
    lea edi, [dock_labels + edi]
    push ecx
    mov ecx, 12
    rep movsb
    pop ecx

    inc eax
    cmp eax, [dock_count]
    jb .shift_lp
.dec_cnt:
    dec dword [dock_count]
    call save_dock_cfg
    jmp .done

.add_new:
    mov ecx, [dock_count]
    cmp ecx, MAX_DOCK
    jae .done
    mov eax, ecx
    shl eax, 6
    lea edi, [dock_paths + eax]
    mov esi, tmp_full_path
    push ecx
    mov ecx, 64
    rep movsb
    pop ecx
    mov eax, ecx
    imul eax, 12
    lea edi, [dock_labels + eax]
    mov esi, tmp_short_lbl
    mov ecx, 12
    rep movsb
    inc dword [dock_count]
    call save_dock_cfg
.done:
    popad
    ret

; ECX = pinned item index
dock_open_item:
    pushad
    cmp ecx, [dock_count]
    jae .done
    mov eax, ecx
    shl eax, 6
    lea esi, [dock_paths + eax]

    ; Split into dir (tmp_dir_buf) and filename (tmp_file_buf)
    mov edi, tmp_dir_buf
    xor ebx, ebx                    ; last slash pos in tmp_dir_buf
    xor edx, edx
.scan_sl:
    lodsb
    mov [edi + edx], al
    cmp al, '/'
    jne .not_sl
    mov ebx, edx
.not_sl:
    test al, al
    jz .split_done
    inc edx
    jmp .scan_sl
.split_done:
    test ebx, ebx
    jnz .has_sub
    mov byte [tmp_dir_buf], '/'
    mov byte [tmp_dir_buf + 1], 0
    jmp .cp_fname
.has_sub:
    mov byte [tmp_dir_buf + ebx], 0
.cp_fname:
    mov eax, ecx
    shl eax, 6
    lea esi, [dock_paths + eax]
    add esi, ebx
    cmp byte [esi], '/'
    jne .fn_go
    inc esi
.fn_go:
    mov edi, tmp_file_buf
.fn_lp:
    lodsb
    stosb
    test al, al
    jnz .fn_lp

    mov ebx, tmp_dir_buf
    SPH_CALL API_CHDIR

    mov esi, tmp_file_buf
    call is_app_ext
    test eax, eax
    jnz .open_app

    mov esi, tmp_file_buf
    call is_bmp_ext
    test eax, eax
    jnz .open_bmp

    mov esi, tmp_file_buf
    call is_spg_ext
    test eax, eax
    jnz .open_spg

    mov esi, tmp_file_buf
    call notes_open_file
    mov eax, T_NOTES
    call show_window
    jmp .restore_dir

.open_app:
    mov esi, tmp_file_buf
    call app_launch
    jmp .restore_dir

.open_bmp:
    mov esi, tmp_file_buf
    call paint_open_file
    mov eax, T_PAINT
    call show_window
    jmp .restore_dir

.open_spg:
    mov eax, T_TERM
    call show_window
    call term_cls_screen
    call redraw
    mov esi, tmp_file_buf
    call spg_launch
    call term_prompt
    mov dword [dirty], 1

.restore_dir:
    mov ebx, path
    SPH_CALL API_CHDIR
.done:
    popad
    ret

str_eq:
    push esi
    push edi
.lp:
    mov al, [esi]
    cmp al, [edi]
    jne .ne
    test al, al
    jz .eq
    inc esi
    inc edi
    jmp .lp
.eq:
    pop edi
    pop esi
    mov eax, 1
    ret
.ne:
    pop edi
    pop esi
    xor eax, eax
    ret

save_dock_cfg:
    pushad
    mov dword [dock_cfg_hdr + 0], 0x4B434453 ; 'SDCK'
    mov eax, [dock_count]
    mov [dock_cfg_hdr + 4], eax
    mov ebx, root_path
    SPH_CALL API_CHDIR
    mov ebx, str_dock_cfg
    mov ecx, dock_cfg_hdr
    mov edx, 8 + (MAX_DOCK * 64) + (MAX_DOCK * 12)
    SPH_CALL API_WRITEFILE
    mov ebx, path
    SPH_CALL API_CHDIR
    popad
    ret

load_dock_cfg:
    pushad
    mov dword [dock_count], 0
    mov ebx, root_path
    SPH_CALL API_CHDIR
    mov ebx, str_dock_cfg
    mov ecx, dock_cfg_hdr
    mov edx, 8 + (MAX_DOCK * 64) + (MAX_DOCK * 12)
    SPH_CALL API_READFILE
    push eax
    mov ebx, path
    SPH_CALL API_CHDIR
    pop eax
    cmp eax, 8
    jl .done
    cmp dword [dock_cfg_hdr + 0], 0x4B434453
    jne .done
    mov eax, [dock_cfg_hdr + 4]
    cmp eax, MAX_DOCK
    jbe .cnt_ok
    mov eax, MAX_DOCK
.cnt_ok:
    mov [dock_count], eax
.done:
    popad
    ret

; =============================================================================
;  Custom .BMP Wallpaper Loader & Persistence (WALL.CFG -> WALL_BUF)
; =============================================================================
wall_set_from_files:
    pushad
    call files_build_sel_path
    test eax, eax
    jz .done
    mov esi, tmp_full_path
    call is_bmp_ext
    test eax, eax
    jz .done
    mov esi, tmp_full_path
    mov edi, wall_path
    mov ecx, 64
    rep movsb
    call wall_load_bmp
    test eax, eax
    jz .done
    mov dword [wall_enabled], 1
    call wall_apply_dac
    call save_wall_cfg
.done:
    popad
    ret

wall_apply_dac:
    pushad
    mov esi, wall_pal
    mov dx, 0x3C8
    mov al, 16
    out dx, al
    mov dx, 0x3C9
    mov ecx, 240 * 3
.lp:
    lodsb
    out dx, al
    loop .lp
    popad
    ret

; Reads wall_path, scales 8-bit or 24-bit BI_RGB BMP into WALL_BUF (1024x768)
wall_load_bmp:
    pushad
    ; Split wall_path into dir + filename to API_CHDIR + API_READFILE
    mov esi, wall_path
    mov edi, tmp_dir_buf
    xor ebx, ebx
    xor edx, edx
.w_sl:
    lodsb
    mov [edi + edx], al
    cmp al, '/'
    jne .w_ns
    mov ebx, edx
.w_ns:
    test al, al
    jz .w_sp
    inc edx
    jmp .w_sl
.w_sp:
    test ebx, ebx
    jnz .w_sub
    mov byte [tmp_dir_buf], '/'
    mov byte [tmp_dir_buf + 1], 0
    jmp .w_fn
.w_sub:
    mov byte [tmp_dir_buf + ebx], 0
.w_fn:
    mov esi, wall_path
    add esi, ebx
    cmp byte [esi], '/'
    jne .w_fn2
    inc esi
.w_fn2:
    mov edi, tmp_file_buf
.w_fn_lp:
    lodsb
    stosb
    test al, al
    jnz .w_fn_lp

    mov ebx, tmp_dir_buf
    SPH_CALL API_CHDIR
    mov ebx, tmp_file_buf
    mov ecx, WALL_FILE_BUF
    mov edx, 1048576
    SPH_CALL API_READFILE
    push eax
    mov ebx, path
    SPH_CALL API_CHDIR
    pop eax
    cmp eax, 54
    jl .fail

    cmp word [WALL_FILE_BUF], 0x4D42  ; 'BM'
    jne .fail
    cmp dword [WALL_FILE_BUF + 0x1E], 0 ; BI_RGB
    jne .fail

    mov eax, [WALL_FILE_BUF + 0x12]
    test eax, eax
    jle .fail
    mov [wall_bmp_w], eax
    mov ebx, [WALL_FILE_BUF + 0x16]
    test ebx, ebx
    jle .fail
    mov [wall_bmp_h], ebx

    movzx ecx, word [WALL_FILE_BUF + 0x1C]
    mov [wall_bmp_bpp], ecx
    cmp ecx, 8
    je .init_8bpp
    cmp ecx, 24
    je .init_24bpp
    jmp .fail

.init_8bpp:
    ; Load BMP palette into wall_pal (DAC 16..255, 6-bit)
    mov esi, WALL_FILE_BUF + 14
    add esi, [WALL_FILE_BUF + 0x0E]
    mov edi, wall_pal
    xor ecx, ecx
.pal8_lp:
    cmp ecx, 240
    jae .scale_go
    mov al, [esi + 2]
    shr al, 2
    mov [edi + 0], al
    mov al, [esi + 1]
    shr al, 2
    mov [edi + 1], al
    mov al, [esi + 0]
    shr al, 2
    mov [edi + 2], al
    add esi, 4
    add edi, 3
    inc ecx
    jmp .pal8_lp

.init_24bpp:
    ; Build 6x6x6 RGB cube in wall_pal (216 colors at DAC 16..231)
    mov edi, wall_pal
    xor ebx, ebx                    ; r = 0..5
.c_r:
    xor ecx, ecx                    ; g = 0..5
.c_g:
    xor edx, edx                    ; b = 0..5
.c_b:
    mov eax, ebx
    imul eax, 63
    push edx
    xor edx, edx
    mov ebp, 5
    div ebp
    mov [edi + 0], al
    mov eax, ecx
    imul eax, 63
    xor edx, edx
    div ebp
    mov [edi + 1], al
    pop edx
    mov eax, edx
    imul eax, 63
    push edx
    xor edx, edx
    div ebp
    mov [edi + 2], al
    pop edx
    add edi, 3
    inc edx
    cmp edx, 6
    jb .c_b
    inc ecx
    cmp ecx, 6
    jb .c_g
    inc ebx
    cmp ebx, 6
    jb .c_r

.scale_go:
    ; Stride = ((w * bpp + 31) / 32) * 4
    mov eax, [wall_bmp_w]
    imul eax, [wall_bmp_bpp]
    add eax, 31
    shr eax, 5
    shl eax, 2
    mov [wall_stride], eax

    mov ebp, WALL_FILE_BUF
    add ebp, [WALL_FILE_BUF + 0x0A] ; pixel base

    xor edi, edi                    ; dst y = 0 .. SCR_H - 1
.row_lp:
    cmp edi, SCR_H
    jae .ok
    ; src_y = wall_bmp_h - 1 - (y * wall_bmp_h / SCR_H)
    mov eax, edi
    imul eax, [wall_bmp_h]
    xor edx, edx
    mov ecx, SCR_H
    div ecx
    mov ebx, [wall_bmp_h]
    dec ebx
    sub ebx, eax
    imul ebx, [wall_stride]
    add ebx, ebp                    ; ebx = src row ptr

    mov esi, edi
    imul esi, SCR_W
    add esi, WALL_BUF               ; esi = dst row ptr

    xor ecx, ecx                    ; dst x = 0 .. SCR_W - 1
.col_lp:
    cmp ecx, SCR_W
    jae .next_row
    mov eax, ecx
    imul eax, [wall_bmp_w]
    push edx
    xor edx, edx
    push ecx
    mov ecx, SCR_W
    div ecx                         ; eax = src_x
    pop ecx
    pop edx

    cmp dword [wall_bmp_bpp], 8
    jne .px24
    mov al, [ebx + eax]
    cmp al, 240
    jb .px8_ok
    mov al, 239
.px8_ok:
    add al, 16
    mov [esi + ecx], al
    inc ecx
    jmp .col_lp

.px24:
    imul eax, 3
    push ebx
    add ebx, eax
    ; R=[ebx+2], G=[ebx+1], B=[ebx+0] -> 6x6x6 cube index = 16 + r*36 + g*6 + b
    movzx eax, byte [ebx + 2]
    imul eax, 5
    add eax, 127
    xor edx, edx
    push ecx
    mov ecx, 255
    div ecx
    imul eax, 36
    push eax

    movzx eax, byte [ebx + 1]
    imul eax, 5
    add eax, 127
    xor edx, edx
    div ecx
    imul eax, 6
    pop edx
    add edx, eax
    push edx

    movzx eax, byte [ebx + 0]
    imul eax, 5
    add eax, 127
    xor edx, edx
    div ecx
    pop edx
    add eax, edx
    add eax, 16
    pop ecx
    pop ebx
    mov [esi + ecx], al
    inc ecx
    jmp .col_lp

.next_row:
    inc edi
    jmp .row_lp

.ok:
    popad
    mov eax, 1
    ret
.fail:
    popad
    xor eax, eax
    ret

save_wall_cfg:
    pushad
    mov dword [wall_cfg_hdr + 0], 0x4C415753 ; 'SWAL'
    mov eax, [wall_enabled]
    mov [wall_cfg_hdr + 4], eax
    mov ebx, root_path
    SPH_CALL API_CHDIR
    mov ebx, str_wall_cfg
    mov ecx, wall_cfg_hdr
    mov edx, 72
    SPH_CALL API_WRITEFILE
    mov ebx, path
    SPH_CALL API_CHDIR
    popad
    ret

load_wall_cfg:
    pushad
    mov dword [wall_enabled], 0
    mov ebx, root_path
    SPH_CALL API_CHDIR
    mov ebx, str_wall_cfg
    mov ecx, wall_cfg_hdr
    mov edx, 72
    SPH_CALL API_READFILE
    push eax
    mov ebx, path
    SPH_CALL API_CHDIR
    pop eax
    cmp eax, 72
    jl .done
    cmp dword [wall_cfg_hdr + 0], 0x4C415753
    jne .done
    cmp dword [wall_cfg_hdr + 4], 0
    je .done
    call wall_load_bmp
    test eax, eax
    jz .done
    mov dword [wall_enabled], 1
    call wall_apply_dac
.done:
    popad
    ret

files_mouse_click:
    pushad
    mov eax, [mouse_x]
    sub eax, [edi+W_X]
    sub eax, BORDER_W + 2           ; rx in client
    mov ebx, [mouse_y]
    sub ebx, [edi+W_Y]
    sub ebx, BORDER_W + TITLE_H + 1 ; ry in client

    mov ecx, [edi+W_H]
    sub ecx, BORDER_W + TITLE_H + BORDER_W + 2 ; cli_h
    mov edx, [edi+W_W]
    sub edx, (BORDER_W + 2) * 2     ; cli_w

    ; Check bottom status row buttons: [Pin] at cli_w-68..cli_w-38, [Wall] at cli_w-34..cli_w
    mov esi, ecx
    sub esi, ROW_H
    cmp ebx, esi
    jl .chk_list_row
    mov esi, edx
    sub esi, 68
    cmp eax, esi
    jl .done
    mov esi, edx
    sub esi, 38
    cmp eax, esi
    jge .chk_wall_btn
    call dock_toggle_selected_file
    jmp .done
.chk_wall_btn:
    mov esi, edx
    sub esi, 34
    cmp eax, esi
    jl .done
    cmp eax, edx
    jge .done
    call wall_set_from_files
    jmp .done

.chk_list_row:
    ; Click row in file list (ry >= ROW_H + 2)
    cmp ebx, ROW_H + 2
    jl .done
    sub ebx, ROW_H + 2
    mov eax, ebx
    xor edx, edx
    mov ecx, ROW_H
    div ecx
    cmp eax, [files_vis_rows]
    jae .done
    add eax, [files_scroll]
    cmp eax, [files_nent]
    jae .done
    mov [files_sel], eax
.done:
    popad
    ret

str_btn_pin     db 'Pin', 0
str_btn_wall    db 'Wall', 0
str_dk_files    db 'Files', 0
str_dk_term     db 'Term', 0
str_dk_pad      db 'Pad', 0
str_dk_setup    db 'Setup', 0
str_dk_pin      db '+Pin', 0
dock_app_ptrs   dd str_dk_files, str_dk_term, str_dk_pad, str_dk_setup
dock_app_types  dd T_FILES, T_TERM, T_NOTES, T_SETUP
str_dock_cfg    db 'DOCK.CFG', 0
str_wall_cfg    db 'WALL.CFG', 0

dock_x          dd 0
dock_w          dd 0
dock_cfg_hdr    dd 0
dock_count      dd 0
dock_paths      times (MAX_DOCK * 64) db 0
dock_labels     times (MAX_DOCK * 12) db 0

wall_enabled    dd 0
wall_cfg_hdr    dd 0, 0
wall_path       times 64 db 0
wall_bmp_w      dd 0
wall_bmp_h      dd 0
wall_bmp_bpp    dd 0
wall_stride     dd 0
wall_pal        times (240 * 3) db 0

tmp_full_path   times 64 db 0
tmp_short_lbl   times 12 db 0
tmp_dir_buf     times 64 db 0
tmp_file_buf    times 32 db 0


term_cls_screen:
    pushad
    mov edi, term_screen
    mov ecx, TERM_LINES
    imul ecx, [term_cols]
    mov al, ' '
    rep stosb
    mov dword [term_cur_x], 0
    mov dword [term_cur_y], 0
    mov dword [term_top_line], 0
    popad
    ret

; EDI = T_TERM window ptr
save_term_size_from_edi:
    pushad
    mov eax, [edi+W_W]
    mov ebx, [edi+W_H]
    mov [def_rects + T_TERM * 16 + 8], eax
    mov [def_rects + T_TERM * 16 + 12], ebx
    mov dword [term_cfg_buf + 0], 0x4D525453 ; 'STRM'
    mov [term_cfg_buf + 4], eax
    mov [term_cfg_buf + 8], ebx

    mov ebx, root_path
    SPH_CALL API_CHDIR
    mov ebx, str_term_cfg
    mov ecx, term_cfg_buf
    mov edx, 12
    SPH_CALL API_WRITEFILE
    mov ebx, path
    SPH_CALL API_CHDIR
    popad
    ret

load_term_cfg:
    pushad
    mov ebx, root_path
    SPH_CALL API_CHDIR
    mov ebx, str_term_cfg
    mov ecx, term_cfg_buf
    mov edx, 12
    SPH_CALL API_READFILE
    push eax
    mov ebx, path
    SPH_CALL API_CHDIR
    pop eax
    cmp eax, 12
    jl .done
    cmp dword [term_cfg_buf + 0], 0x4D525453
    jne .done
    mov eax, [term_cfg_buf + 4]
    cmp eax, 160
    jl .done
    cmp eax, SCR_W
    jg .done
    mov ebx, [term_cfg_buf + 8]
    cmp ebx, 80
    jl .done
    cmp ebx, DESKTOP_H
    jg .done
    mov [def_rects + T_TERM * 16 + 8], eax
    mov [def_rects + T_TERM * 16 + 12], ebx
.done:
    popad
    ret

str_term_cfg    db 'TERM.CFG', 0
term_cfg_buf    dd 0, 0, 0

sph_end:
sph_mem_end:
