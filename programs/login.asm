; =============================================================================
;  SpheraOS/32 macOS-style Graphical Login Screen  -  programs/login.asm
;  Build via buildQEMU.sh (programs/*.asm -> LOGIN.SPH)
;  Requires API_SKIP_AUTH (22) in kernel.asm / sdk.inc
; =============================================================================
[BITS 32]
[ORG 0x100000]

%include "sdk.inc"

%ifndef API_SKIP_AUTH
%define API_SKIP_AUTH 22
%endif
%ifndef API_LOGIN_USER
%define API_LOGIN_USER 23
%endif

MAX_USERS       equ 8

SPH_HEADER

SCR_W           equ 1024
SCR_H           equ 768
BACKBUF         equ 0x500000            ; 1024*768 = 768 KiB
WALLBUF         equ 0x600000            ; pre-rendered wallpaper (768 KiB)
CFG_BUF         equ 0x480000            ; /SYS/USERS.CFG scratch (16 KiB)

; Palette indices (custom 256-color DAC)
COL_BLACK       equ 0
COL_WHITE       equ 15
COL_GRAD_BASE   equ 16                  ; 64 smooth wallpaper gradient colors (16..79)
COL_GLOW_1      equ 80                  ; soft orb highlight
COL_GLOW_2      equ 81
COL_HILL_1      equ 82                  ; far mountain silhouette
COL_HILL_2      equ 83                  ; near mountain silhouette
COL_BAR_BG      equ 84                  ; top menu bar dark slate
COL_PILL_BG     equ 85                  ; frosted pill background
COL_PILL_BDR    equ 86                  ; frosted pill border
COL_PILL_FOCUS  equ 87                  ; focused pill border
COL_PILL_ERR    equ 88                  ; error red border
COL_AVATAR_BG   equ 89                  ; avatar circle fill
COL_AVATAR_RING equ 90                  ; avatar outer ring
COL_AVATAR_FG   equ 91                  ; avatar silhouette
COL_TEXT_DIM    equ 92                  ; muted placeholder / subtitle
COL_BTN_BG      equ 93                  ; bottom dock circle bg
COL_BTN_HOV     equ 94                  ; bottom dock circle hover
COL_SHADOW      equ 95                  ; soft drop shadow

; UI Geometry
AV_CX           equ 512
AV_CY           equ 345
AV_R            equ 46

PILL_W          equ 236
PILL_H          equ 32
PILL_X          equ (SCR_W - PILL_W) / 2
PILL_Y          equ 432

BTN_Y           equ 684
BTN_R           equ 18
BTN2_X          equ 462                 ; Restart
BTN3_X          equ 562                 ; Shut Down

; =============================================================================
; Entry Point
; =============================================================================
sph_entry:
        ; Enter 1024x768 graphics mode
        mov     ebx, 2
        SPH_CALL API_VIDEO
        test    eax, eax
        jnz     .got_fb
        mov     eax, 0xA0000
.got_fb:
        mov     [fb_addr], eax

        call    init_palette
        call    load_user_cfg
        call    render_wallpaper

        mov     dword [pass_len], 0
        mov     byte [pass_buf], 0
        mov     dword [shake_timer], 0
        mov     dword [shake_dx], 0
        mov     dword [prev_btn], 0

.main_loop:
        ; 1. Poll mouse
        SPH_CALL API_MOUSEPOS
        mov     edx, eax
        and     eax, 0xFFFF
        shr     edx, 16
        cmp     eax, SCR_W - 1
        jbe     .mx_ok
        mov     eax, SCR_W - 1
.mx_ok:
        cmp     edx, SCR_H - 1
        jbe     .my_ok
        mov     edx, SCR_H - 1
.my_ok:
        mov     [cur_mx], eax
        mov     [cur_my], edx

        SPH_CALL API_MOUSE
        and     eax, 1
        mov     edx, [prev_btn]
        mov     [prev_btn], eax
        ; Rising edge click?
        test    eax, eax
        jz      .no_click
        test    edx, edx
        jnz     .no_click
        call    handle_click
.no_click:

        ; 2. Poll keyboard
        SPH_CALL API_KEY
        cmp     eax, -1
        je      .no_key
        call    handle_key
.no_key:

        ; 3. Update shake animation
        cmp     dword [shake_timer], 0
        je      .no_shake
        dec     dword [shake_timer]
        mov     eax, [shake_timer]
        and     eax, 3
        mov     eax, [shake_table + eax*4]
        mov     [shake_dx], eax
        jmp     .draw
.no_shake:
        mov     dword [shake_dx], 0

.draw:
        ; Copy pre-rendered wallpaper to backbuffer
        mov     esi, WALLBUF
        mov     edi, BACKBUF
        mov     ecx, (SCR_W * SCR_H) / 4
        rep     movsd

        call    draw_topbar
        call    draw_clock
        call    draw_login_card
        call    draw_bottom_dock
        call    draw_cursor

        ; Blit backbuffer to LFB
        mov     esi, BACKBUF
        mov     edi, [fb_addr]
        mov     ecx, (SCR_W * SCR_H) / 4
        rep     movsd

        mov     ebx, 16
        SPH_CALL API_SLEEP
        jmp     .main_loop

; =============================================================================
; Input Handlers
; =============================================================================
handle_key:
        cmp     eax, 13                 ; Enter
        je      try_login
        cmp     eax, 10
        je      try_login
        cmp     eax, 27                 ; Esc -> clear password (no bypass!)
        je      .clear_pass
        cmp     eax, 9                  ; Tab -> switch user
        je      next_user
        cmp     eax, 8                  ; Backspace
        je      .bksp
        cmp     eax, 32
        jb      .done
        cmp     eax, 126
        ja      .done
        mov     ecx, [pass_len]
        cmp     ecx, 30
        jae     .done
        mov     [pass_buf + ecx], al
        inc     ecx
        mov     [pass_len], ecx
        mov     byte [pass_buf + ecx], 0
        mov     dword [err_flag], 0
.done:
        ret
.clear_pass:
        mov     dword [pass_len], 0
        mov     byte [pass_buf], 0
        mov     dword [err_flag], 0
        ret
.bksp:
        mov     ecx, [pass_len]
        test    ecx, ecx
        jz      .done
        dec     ecx
        mov     [pass_len], ecx
        mov     byte [pass_buf + ecx], 0
        mov     dword [err_flag], 0
        ret

handle_click:
        mov     eax, [cur_mx]
        mov     ebx, [cur_my]

        ; Check submit arrow button inside pill (right side)
        mov     ecx, PILL_X + PILL_W - 28
        cmp     eax, ecx
        jb      .chk_switch
        cmp     eax, PILL_X + PILL_W
        ja      .chk_switch
        cmp     ebx, PILL_Y
        jb      .chk_switch
        cmp     ebx, PILL_Y + PILL_H
        ja      .chk_switch
        jmp     try_login

.chk_switch:
        ; Click on avatar -> next user
        mov     ecx, AV_CX
        sub     ecx, eax
        imul    ecx, ecx
        mov     edx, AV_CY
        sub     edx, ebx
        imul    edx, edx
        add     ecx, edx
        cmp     ecx, (AV_R + 6) * (AV_R + 6)
        jbe     next_user

        ; Click on username row (< name >)
        cmp     ebx, AV_CY + AV_R + 10
        jb      .chk_chips
        cmp     ebx, AV_CY + AV_R + 42
        ja      .chk_chips
        cmp     eax, SCR_W / 2 - 140
        jb      .chk_chips
        cmp     eax, SCR_W / 2 - 80
        jbe     prev_user
        cmp     eax, SCR_W / 2 + 140
        ja      .chk_chips
        jmp     next_user

.chk_chips:
        ; Click on account selector chips below password pill
        cmp     dword [user_count], 1
        jbe     .chk_dock
        cmp     ebx, PILL_Y + PILL_H + 14
        jb      .chk_dock
        cmp     ebx, PILL_Y + PILL_H + 38
        ja      .chk_dock
        xor     ecx, ecx
.chip_lp:
        cmp     ecx, [user_count]
        jae     .chk_dock
        cmp     eax, [chip_x1 + ecx*4]
        jb      .chip_next
        cmp     eax, [chip_x2 + ecx*4]
        ja      .chip_next
        mov     [cur_user_idx], ecx
        mov     dword [pass_len], 0
        mov     byte [pass_buf], 0
        mov     dword [err_flag], 0
        ret
.chip_next:
        inc     ecx
        jmp     .chip_lp

.chk_dock:
        ; Check bottom dock buttons (y in BTN_Y-BTN_R .. BTN_Y+BTN_R)
        cmp     ebx, BTN_Y - BTN_R - 4
        jb      .done
        cmp     ebx, BTN_Y + BTN_R + 4
        ja      .done

        ; Button 2: Restart (reboot via shell or exit)
        mov     ecx, BTN2_X
        sub     ecx, eax
        imul    ecx, ecx
        mov     edx, BTN_Y
        sub     edx, ebx
        imul    edx, edx
        add     ecx, edx
        cmp     ecx, BTN_R * BTN_R
        jbe     do_reboot

        ; Button 3: Shut Down
        mov     ecx, BTN3_X
        sub     ecx, eax
        imul    ecx, ecx
        mov     edx, BTN_Y
        sub     edx, ebx
        imul    edx, edx
        add     ecx, edx
        cmp     ecx, BTN_R * BTN_R
        jbe     do_poweroff
.done:
        ret

; =============================================================================
; Auth Verification & Exit Actions
; =============================================================================
prev_user:
        mov     eax, [user_count]
        cmp     eax, 1
        jbe     .done
        mov     ecx, [cur_user_idx]
        test    ecx, ecx
        jnz     .ok
        mov     ecx, eax
.ok:
        dec     ecx
        mov     [cur_user_idx], ecx
        mov     dword [pass_len], 0
        mov     byte [pass_buf], 0
        mov     dword [err_flag], 0
.done:
        ret

next_user:
        mov     eax, [user_count]
        cmp     eax, 1
        jbe     .done
        mov     ecx, [cur_user_idx]
        inc     ecx
        cmp     ecx, eax
        jb      .ok
        xor     ecx, ecx
.ok:
        mov     [cur_user_idx], ecx
        mov     dword [pass_len], 0
        mov     byte [pass_buf], 0
        mov     dword [err_flag], 0
.done:
        ret

try_login:
        ; Verify credentials & log into kernel account via API_LOGIN_USER (23)
        mov     eax, [cur_user_idx]
        shl     eax, 5                  ; * 32
        lea     ebx, [user_names + eax]
        mov     ecx, pass_buf
        SPH_CALL API_LOGIN_USER
        test    eax, eax
        jnz     .ok

        ; Wrong password -> shake animation + red border
        mov     dword [pass_len], 0
        mov     byte [pass_buf], 0
        mov     dword [shake_timer], 18
        mov     dword [err_flag], 1
        ret
.ok:
        mov     ebx, 0
        SPH_CALL API_VIDEO
        xor     eax, eax
        SPH_CALL API_EXIT
        ret

do_reboot:
        mov     ebx, 0
        SPH_CALL API_VIDEO
        mov     ebx, cmd_reboot
        mov     ecx, CFG_BUF
        mov     edx, 256
        SPH_CALL API_SHELL
        xor     eax, eax
        SPH_CALL API_EXIT
        ret

do_poweroff:
        mov     ebx, 0
        SPH_CALL API_VIDEO
        mov     ebx, cmd_poweroff
        mov     ecx, CFG_BUF
        mov     edx, 256
        SPH_CALL API_SHELL
        xor     eax, eax
        SPH_CALL API_EXIT
        ret

; =============================================================================
; Load /SYS/USERS.CFG (all users: user:pass:role)
; =============================================================================
load_user_cfg:
        mov     byte [has_cfg], 0
        mov     dword [user_count], 1
        mov     dword [cur_user_idx], 0
        mov     byte [user_admins], 1
        mov     byte [user_passes], 0
        mov     esi, def_user
        mov     edi, user_names
        mov     ecx, 5
        rep     movsb

        mov     ebx, sys_dir_path
        SPH_CALL API_CHDIR
        cmp     eax, -1
        je      .done

        mov     ebx, cfg_name
        mov     ecx, CFG_BUF
        mov     edx, 4095
        SPH_CALL API_READFILE
        push    eax
        mov     ebx, root_dir_path
        SPH_CALL API_CHDIR
        pop     eax

        cmp     eax, -1
        je      .done
        test    eax, eax
        jz      .done

        mov     byte [CFG_BUF + eax], 0
        mov     esi, CFG_BUF
        xor     ebp, ebp                ; parsed user count
.next_line:
        cmp     ebp, MAX_USERS
        jae     .finish_parse
.skip_ws:
        lodsb
        cmp     al, ' '
        je      .skip_ws
        cmp     al, 9
        je      .skip_ws
        cmp     al, 10
        je      .skip_ws
        cmp     al, 13
        je      .skip_ws
        test    al, al
        jz      .finish_parse
        cmp     al, '#'
        jne     .parse_user
.skip_comment:
        lodsb
        test    al, al
        jz      .finish_parse
        cmp     al, 10
        jne     .skip_comment
        jmp     .skip_ws

.parse_user:
        dec     esi
        mov     eax, ebp
        shl     eax, 5
        lea     edi, [user_names + eax]
        mov     ecx, 31
.rd_u:
        lodsb
        test    al, al
        jz      .finish_parse
        cmp     al, ':'
        je      .u_done
        cmp     al, 10
        je      .next_line
        cmp     al, 13
        je      .next_line
        stosb
        loop    .rd_u
.skip_u_rest:
        lodsb
        test    al, al
        jz      .finish_parse
        cmp     al, ':'
        je      .u_done
        cmp     al, 10
        je      .next_line
        cmp     al, 13
        je      .next_line
        jmp     .skip_u_rest
.u_done:
        mov     byte [edi], 0

        ; Password field
        mov     eax, ebp
        shl     eax, 5
        lea     edi, [user_passes + eax]
        mov     ecx, 31
.rd_p:
        lodsb
        test    al, al
        jz      .p_done_eof
        cmp     al, ':'
        je      .p_done_role
        cmp     al, 10
        je      .p_done_eol
        cmp     al, 13
        je      .p_done_eol
        stosb
        loop    .rd_p
.skip_p_rest:
        lodsb
        test    al, al
        jz      .p_done_eof
        cmp     al, ':'
        je      .p_done_role
        cmp     al, 10
        je      .p_done_eol
        cmp     al, 13
        je      .p_done_eol
        jmp     .skip_p_rest

.p_done_role:
        mov     byte [edi], 0
        ; Check if role starts with 'admin' (case-insensitive 'a'/'A')
        mov     byte [user_admins + ebp], 0
        lodsb
        cmp     al, 'a'
        je      .is_adm
        cmp     al, 'A'
        jne     .skip_role_eol
.is_adm:
        mov     byte [user_admins + ebp], 1
.skip_role_eol:
        test    al, al
        jz      .rec_ok_eof
        cmp     al, 10
        je      .rec_ok
        lodsb
        jmp     .skip_role_eol

.p_done_eol:
        mov     byte [edi], 0
        mov     byte [user_admins + ebp], 0
.rec_ok:
        inc     ebp
        jmp     .next_line

.p_done_eof:
        mov     byte [edi], 0
        mov     byte [user_admins + ebp], 0
.rec_ok_eof:
        inc     ebp

.finish_parse:
        test    ebp, ebp
        jz      .done
        mov     [user_count], ebp
        mov     byte [has_cfg], 1
.done:
        ret

; =============================================================================
; VGA DAC Palette Setup (macOS Sonoma Twilight Palette)
; =============================================================================
set_dac:
        ; AL = index, AH = R (0..63), BL = G (0..63), BH = B (0..63)
        push    eax
        push    edx
        mov     dx, 0x3C8
        out     dx, al
        inc     dx
        mov     al, ah
        out     dx, al
        mov     al, bl
        out     dx, al
        mov     al, bh
        out     dx, al
        pop     edx
        pop     eax
        ret

init_palette:
        pushad
        ; White
        mov     al, COL_WHITE
        mov     ah, 63
        mov     bl, 63
        mov     bh, 63
        call    set_dac

        ; 64-step vertical twilight gradient (COL_GRAD_BASE .. +63)
        ; Top (deep midnight teal 4,10,24) -> Mid (indigo 14,18,38) -> Bottom (warm dusk 34,20,42)
        xor     ecx, ecx
.g_lp:
        mov     al, COL_GRAD_BASE
        add     al, cl
        ; R = 4 + (ecx * 30) / 63
        mov     edx, ecx
        imul    edx, 30
        shr     edx, 6
        add     edx, 4
        mov     ah, dl
        ; G = 10 + (ecx * 14) / 63
        mov     edx, ecx
        imul    edx, 14
        shr     edx, 6
        add     edx, 10
        mov     bl, dl
        ; B = 22 + (ecx * 22) / 63
        mov     edx, ecx
        imul    edx, 22
        shr     edx, 6
        add     edx, 22
        mov     bh, dl
        call    set_dac
        inc     ecx
        cmp     ecx, 64
        jb      .g_lp

        ; Glow orbs & mountains
        mov     al, COL_GLOW_1
        mov     ah, 16
        mov     bl, 34
        mov     bh, 52
        call    set_dac

        mov     al, COL_GLOW_2
        mov     ah, 40
        mov     bl, 22
        mov     bh, 48
        call    set_dac

        mov     al, COL_HILL_1
        mov     ah, 12
        mov     bl, 14
        mov     bh, 28
        call    set_dac

        mov     al, COL_HILL_2
        mov     ah, 7
        mov     bl, 9
        mov     bh, 20
        call    set_dac

        ; UI Glass colors
        mov     al, COL_BAR_BG
        mov     ah, 7
        mov     bl, 10
        mov     bh, 18
        call    set_dac

        mov     al, COL_PILL_BG
        mov     ah, 20
        mov     bl, 24
        mov     bh, 36
        call    set_dac

        mov     al, COL_PILL_BDR
        mov     ah, 34
        mov     bl, 38
        mov     bh, 50
        call    set_dac

        mov     al, COL_PILL_FOCUS
        mov     ah, 48
        mov     bl, 52
        mov     bh, 62
        call    set_dac

        mov     al, COL_PILL_ERR
        mov     ah, 60
        mov     bl, 20
        mov     bh, 22
        call    set_dac

        mov     al, COL_AVATAR_BG
        mov     ah, 16
        mov     bl, 36
        mov     bh, 56
        call    set_dac

        mov     al, COL_AVATAR_RING
        mov     ah, 52
        mov     bl, 55
        mov     bh, 62
        call    set_dac

        mov     al, COL_AVATAR_FG
        mov     ah, 58
        mov     bl, 60
        mov     bh, 63
        call    set_dac

        mov     al, COL_TEXT_DIM
        mov     ah, 38
        mov     bl, 41
        mov     bh, 49
        call    set_dac

        mov     al, COL_BTN_BG
        mov     ah, 16
        mov     bl, 19
        mov     bh, 30
        call    set_dac

        mov     al, COL_BTN_HOV
        mov     ah, 26
        mov     bl, 30
        mov     bh, 44
        call    set_dac

        mov     al, COL_SHADOW
        mov     ah, 3
        mov     bl, 5
        mov     bh, 11
        call    set_dac

        popad
        ret

; =============================================================================
; Pre-render macOS Wallpaper to WALLBUF
; =============================================================================
render_wallpaper:
        pushad
        mov     edi, WALLBUF
        xor     ebx, ebx                ; y = 0..767
.row:
        ; Color = COL_GRAD_BASE + (y * 63) / 768
        mov     eax, ebx
        imul    eax, 63
        mov     ecx, SCR_H
        xor     edx, edx
        div     ecx
        add     eax, COL_GRAD_BASE
        ; Broadcast AL to 4 bytes
        mov     ah, al
        mov     dx, ax
        shl     eax, 16
        mov     ax, dx
        mov     ecx, SCR_W / 4
        rep     stosd
        inc     ebx
        cmp     ebx, SCR_H
        jb      .row

        ; Soft glow orbs on WALLBUF
        mov     dword [draw_target], WALLBUF
        mov     eax, 210
        mov     ebx, 210
        mov     ecx, 130
        mov     dl, COL_GLOW_1
        call    fill_circle_dither

        mov     eax, 820
        mov     ebx, 260
        mov     ecx, 155
        mov     dl, COL_GLOW_2
        call    fill_circle_dither

        ; Layered mountain silhouettes at bottom
        xor     ebx, ebx                ; x = 0..1023
.hill_lp:
        ; Far hill y1 = 590 + ((x-350)^2 / 2200) - ((x/8)&7)
        mov     eax, ebx
        sub     eax, 360
        imul    eax, eax
        xor     edx, edx
        mov     ecx, 2200
        div     ecx
        add     eax, 575
        cmp     eax, SCR_H
        jae     .h2
        mov     ecx, SCR_H
        sub     ecx, eax
        mov     esi, eax
.h1_col:
        mov     edi, esi
        shl     edi, 10
        add     edi, ebx
        mov     byte [WALLBUF + edi], COL_HILL_1
        inc     esi
        loop    .h1_col

.h2:
        ; Near hill y2 = 640 + ((x-720)^2 / 1400)
        mov     eax, ebx
        sub     eax, 720
        imul    eax, eax
        xor     edx, edx
        mov     ecx, 1400
        div     ecx
        add     eax, 625
        cmp     eax, SCR_H
        jae     .h_next
        mov     ecx, SCR_H
        sub     ecx, eax
        mov     esi, eax
.h2_col:
        mov     edi, esi
        shl     edi, 10
        add     edi, ebx
        mov     byte [WALLBUF + edi], COL_HILL_2
        inc     esi
        loop    .h2_col

.h_next:
        inc     ebx
        cmp     ebx, SCR_W
        jb      .hill_lp

        mov     dword [draw_target], BACKBUF
        popad
        ret

; =============================================================================
; Draw UI Components
; =============================================================================
draw_topbar:
        pushad
        mov     eax, 0
        mov     ebx, 0
        mov     ecx, SCR_W
        mov     edx, 24
        mov     esi, COL_BAR_BG
        call    fill_rect

        ; Bottom hairline
        mov     eax, 0
        mov     ebx, 24
        mov     ecx, SCR_W
        mov     edx, 1
        mov     esi, COL_PILL_BDR
        call    fill_rect

        ; Left: SpheraOS title
        mov     eax, 18
        mov     ebx, 8
        mov     esi, str_brand
        mov     dl, COL_WHITE
        call    draw_str_1x

        ; Right: Live RTC time (HH:MM) + US badge
        SPH_CALL API_TIME
        mov     ecx, eax
        shr     eax, 16
        and     eax, 0xFF
        call    fmt_2d
        mov     [str_time_buf], ax
        mov     byte [str_time_buf+2], ':'
        mov     eax, ecx
        shr     eax, 8
        and     eax, 0xFF
        call    fmt_2d
        mov     [str_time_buf+3], ax
        mov     byte [str_time_buf+5], 0

        mov     eax, SCR_W - 92
        mov     ebx, 8
        mov     esi, str_lang
        mov     dl, COL_TEXT_DIM
        call    draw_str_1x

        mov     eax, SCR_W - 54
        mov     ebx, 8
        mov     esi, str_time_buf
        mov     dl, COL_WHITE
        call    draw_str_1x
        popad
        ret

draw_clock:
        pushad
        SPH_CALL API_TIME
        mov     ecx, eax
        shr     eax, 16
        and     eax, 0xFF
        call    fmt_2d
        mov     [str_time_buf], ax
        mov     byte [str_time_buf+2], ':'
        mov     eax, ecx
        shr     eax, 8
        and     eax, 0xFF
        call    fmt_2d
        mov     [str_time_buf+3], ax
        mov     byte [str_time_buf+5], 0

        ; 5 chars * (8*4 + 4) = ~176 px -> centered at (1024-176)/2 = 424
        ; Shadow
        mov     eax, 434
        mov     ebx, 94
        mov     esi, str_time_buf
        mov     dl, COL_SHADOW
        call    draw_str_4x

        mov     eax, 432
        mov     ebx, 92
        mov     esi, str_time_buf
        mov     dl, COL_WHITE
        call    draw_str_4x


        popad
        ret

draw_login_card:
        pushad
        ; Avatar shadow
        mov     eax, AV_CX + 2
        mov     ebx, AV_CY + 4
        mov     ecx, AV_R + 2
        mov     dl, COL_SHADOW
        call    fill_circle

        ; Avatar outer ring
        mov     eax, AV_CX
        mov     ebx, AV_CY
        mov     ecx, AV_R + 2
        mov     dl, COL_AVATAR_RING
        call    fill_circle

        ; Avatar circle fill
        mov     eax, AV_CX
        mov     ebx, AV_CY
        mov     ecx, AV_R
        mov     dl, COL_AVATAR_BG
        call    fill_circle

        ; User silhouette (head + shoulders)
        mov     eax, AV_CX
        mov     ebx, AV_CY - 12
        mov     ecx, 14
        mov     dl, COL_AVATAR_FG
        call    fill_circle

        mov     eax, AV_CX
        mov     ebx, AV_CY + 24
        mov     ecx, 24
        mov     dl, COL_AVATAR_FG
        call    fill_circle_clipped_av

        ; Selected username centered below avatar
        mov     eax, [cur_user_idx]
        shl     eax, 5
        lea     esi, [user_names + eax]
        call    strlen
        imul    eax, 16                 ; 2x font = 16 px per char
        mov     ecx, SCR_W
        sub     ecx, eax
        shr     ecx, 1
        mov     eax, ecx
        mov     ebx, AV_CY + AV_R + 18
        mov     dl, COL_WHITE
        call    draw_str_2x

        ; If multiple accounts exist, show subtle < > switch arrows
        cmp     dword [user_count], 1
        jbe     .no_sw_arrows
        mov     eax, SCR_W / 2 - 120
        mov     ebx, AV_CY + AV_R + 22
        mov     esi, str_sw_left
        mov     dl, COL_TEXT_DIM
        call    draw_str_1x
        mov     eax, SCR_W / 2 + 112
        mov     ebx, AV_CY + AV_R + 22
        mov     esi, str_sw_right
        mov     dl, COL_TEXT_DIM
        call    draw_str_1x
.no_sw_arrows:

        ; Password Pill (with shake offset)
        mov     edi, PILL_X
        add     edi, [shake_dx]

        ; Pill drop shadow
        mov     eax, edi
        add     eax, 2
        mov     ebx, PILL_Y + 3
        mov     ecx, PILL_W
        mov     edx, PILL_H
        mov     esi, COL_SHADOW
        call    fill_pill

        ; Pill border
        mov     esi, COL_PILL_FOCUS
        cmp     dword [err_flag], 0
        je      .bdr_ok
        mov     esi, COL_PILL_ERR
.bdr_ok:
        mov     eax, edi
        mov     ebx, PILL_Y
        mov     ecx, PILL_W
        mov     edx, PILL_H
        call    fill_pill

        ; Pill inner fill
        mov     eax, edi
        add     eax, 2
        mov     ebx, PILL_Y + 2
        mov     ecx, PILL_W - 4
        mov     edx, PILL_H - 4
        mov     esi, COL_PILL_BG
        call    fill_pill

        ; Submit arrow circle inside right end of pill
        mov     eax, edi
        add     eax, PILL_W - 16
        mov     ebx, PILL_Y + 16
        mov     ecx, 11
        mov     dl, COL_PILL_BDR
        call    fill_circle

        mov     eax, edi
        add     eax, PILL_W - 20
        mov     ebx, PILL_Y + 12
        mov     esi, str_arrow
        mov     dl, COL_WHITE
        call    draw_str_1x

        ; Password dots or placeholder
        mov     ecx, [pass_len]
        test    ecx, ecx
        jnz     .draw_dots

        mov     eax, edi
        add     eax, 48
        mov     ebx, PILL_Y + 12
        mov     esi, str_placeholder
        mov     dl, COL_TEXT_DIM
        call    draw_str_1x
        jmp     .done_card

.draw_dots:
        cmp     ecx, 16
        jbe     .dots_ok
        mov     ecx, 16
.dots_ok:
        xor     ebx, ebx
.dot_lp:
        mov     eax, edi
        add     eax, 22
        mov     edx, ebx
        imul    edx, 11
        add     eax, edx
        push    ebx
        push    ecx
        mov     ebx, PILL_Y + 16
        mov     ecx, 3
        mov     dl, COL_WHITE
        call    fill_circle
        pop     ecx
        pop     ebx
        inc     ebx
        cmp     ebx, ecx
        jb      .dot_lp

.done_card:
        ; Draw account selector row below password pill if user_count > 1
        mov     ecx, [user_count]
        cmp     ecx, 1
        jbe     .card_exit

        ; Compute total width = sum(strlen*8 + 16) + (count-1)*8
        xor     edx, edx                ; total width
        xor     ebx, ebx                ; idx
.cw_lp:
        mov     eax, ebx
        shl     eax, 5
        lea     esi, [user_names + eax]
        call    strlen
        shl     eax, 3                  ; * 8
        add     eax, 16                 ; padding
        add     edx, eax
        inc     ebx
        cmp     ebx, ecx
        jb      .cw_lp
        mov     eax, ecx
        dec     eax
        shl     eax, 3                  ; (count-1)*8 gap
        add     edx, eax

        ; Starting X = (SCR_W - total_width) / 2
        mov     edi, SCR_W
        sub     edi, edx
        shr     edi, 1

        xor     ebx, ebx
.cd_lp:
        mov     eax, ebx
        shl     eax, 5
        lea     esi, [user_names + eax]
        call    strlen
        shl     eax, 3
        add     eax, 16                 ; chip_w in EAX
        mov     [chip_x1 + ebx*4], edi
        mov     edx, edi
        add     edx, eax
        mov     [chip_x2 + ebx*4], edx

        push    eax
        push    ebx
        push    ecx
        push    esi
        push    edi
        ; Draw chip pill
        mov     ecx, eax                ; w
        mov     eax, edi                ; x
        mov     ebx, PILL_Y + PILL_H + 16
        mov     edx, 20                 ; h
        mov     esi, COL_BTN_BG
        mov     ebp, [esp + 12]         ; saved idx (ebx)
        cmp     ebp, [cur_user_idx]
        jne     .chip_bg_ok
        mov     esi, COL_PILL_BDR
.chip_bg_ok:
        call    fill_pill
        pop     edi
        pop     esi
        pop     ecx
        pop     ebx
        pop     eax

        ; Draw username inside chip
        push    eax
        push    ebx
        push    ecx
        push    edi
        mov     edx, COL_TEXT_DIM
        cmp     ebx, [cur_user_idx]
        jne     .chip_fg_ok
        mov     edx, COL_WHITE
.chip_fg_ok:
        mov     eax, edi
        add     eax, 8
        mov     ebx, PILL_Y + PILL_H + 22
        call    draw_str_1x
        pop     edi
        pop     ecx
        pop     ebx
        pop     eax

        add     edi, eax
        add     edi, 8
        inc     ebx
        cmp     ebx, ecx
        jb      .cd_lp

.card_exit:
        popad
        ret

draw_bottom_dock:
        pushad
        ; Button 2: Restart
        mov     eax, BTN2_X
        mov     esi, str_btn_reb
        mov     edi, str_ico_reb
        call    draw_dock_btn

        ; Button 3: Shut Down
        mov     eax, BTN3_X
        mov     esi, str_btn_off
        mov     edi, str_ico_off
        call    draw_dock_btn
        popad
        ret

; EAX = center X, ESI = label, EDI = 2-char icon
draw_dock_btn:
        pushad
        mov     ebp, eax
        ; Hover check
        mov     ecx, ebp
        sub     ecx, [cur_mx]
        imul    ecx, ecx
        mov     edx, BTN_Y
        sub     edx, [cur_my]
        imul    edx, edx
        add     ecx, edx
        mov     dl, COL_BTN_BG
        cmp     ecx, BTN_R * BTN_R
        ja      .no_hov
        mov     dl, COL_BTN_HOV
.no_hov:
        push    edx
        mov     eax, ebp
        mov     ebx, BTN_Y
        mov     ecx, BTN_R + 1
        mov     dl, COL_PILL_BDR
        call    fill_circle
        pop     edx

        mov     eax, ebp
        mov     ebx, BTN_Y
        mov     ecx, BTN_R
        call    fill_circle

        ; Icon text
        mov     eax, ebp
        sub     eax, 8
        mov     ebx, BTN_Y - 4
        push    esi
        mov     esi, edi
        mov     dl, COL_WHITE
        call    draw_str_1x
        pop     esi

        ; Label centered below
        push    esi
        call    strlen
        shl     eax, 2                  ; half width (8*len/2)
        mov     ecx, ebp
        sub     ecx, eax
        mov     eax, ecx
        mov     ebx, BTN_Y + BTN_R + 10
        pop     esi
        mov     dl, COL_TEXT_DIM
        call    draw_str_1x
        popad
        ret

draw_cursor:
        pushad
        mov     eax, [cur_mx]
        mov     ebx, [cur_my]
        xor     esi, esi                ; row = 0..11
.cy:
        xor     edi, edi                ; col = 0..7
        mov     cl, [cursor_rows + esi]
.cx:
        test    cl, 80h
        jz      .skip_px
        mov     edx, eax
        add     edx, edi
        cmp     edx, SCR_W
        jae     .skip_px
        push    eax
        mov     eax, ebx
        add     eax, esi
        cmp     eax, SCR_H
        jae     .skip_px_pop
        shl     eax, 10
        add     eax, edx
        mov     byte [BACKBUF + eax], COL_WHITE
        ; 1px black outline right/down if empty
        cmp     edx, SCR_W - 1
        jae     .skip_px_pop
        mov     byte [BACKBUF + eax + 1], COL_BLACK
.skip_px_pop:
        pop     eax
.skip_px:
        shl     cl, 1
        inc     edi
        cmp     edi, 8
        jb      .cx
        inc     esi
        cmp     esi, 12
        jb      .cy
        popad
        ret

; =============================================================================
; 2D Drawing Primitives
; =============================================================================
; EAX=x, EBX=y, ECX=w, EDX=h, ESI=color
fill_rect:
        pushad
        mov     ebp, edx
.yr:
        test    ebp, ebp
        jz      .done
        cmp     ebx, SCR_H
        jae     .next_y
        mov     edi, ebx
        shl     edi, 10
        add     edi, eax
        add     edi, [draw_target]
        push    eax
        push    ecx
        mov     eax, esi
        rep     stosb
        pop     ecx
        pop     eax
.next_y:
        inc     ebx
        dec     ebp
        jmp     .yr
.done:
        popad
        ret

; EAX=x, EBX=y, ECX=w, EDX=h, ESI=color (rounded pill with r = h/2)
fill_pill:
        pushad
        mov     ebp, edx
        shr     ebp, 1                  ; r = h/2
        ; Center rectangle
        push    eax
        push    ecx
        add     eax, ebp
        sub     ecx, edx
        call    fill_rect
        pop     ecx
        pop     eax
        ; Left cap
        push    eax
        push    ecx
        add     eax, ebp
        add     ebx, ebp
        mov     ecx, ebp
        mov     edx, esi
        call    fill_circle
        pop     ecx
        pop     eax
        ; Right cap
        add     eax, ecx
        sub     eax, ebp
        mov     ecx, ebp
        mov     edx, esi
        call    fill_circle
        popad
        ret

; EAX=cx, EBX=cy, ECX=r, DL=color
fill_circle:
        pushad
        mov     [fc_cx], eax
        mov     [fc_cy], ebx
        mov     [fc_r], ecx
        mov     [fc_col], dl
        imul    ecx, ecx
        mov     [fc_r2], ecx
        mov     esi, [fc_r]
        neg     esi                     ; dy = -r..r
.dy_lp:
        cmp     esi, [fc_r]
        jg      .done
        mov     edi, [fc_cy]
        add     edi, esi
        cmp     edi, SCR_H
        jae     .next_dy
        mov     eax, esi
        imul    eax, eax
        mov     ebp, [fc_r2]
        sub     ebp, eax                ; r^2 - dy^2
        shl     edi, 10
        add     edi, [draw_target]
        mov     ecx, [fc_r]
        neg     ecx                     ; dx = -r..r
.dx_lp:
        cmp     ecx, [fc_r]
        jg      .next_dy
        mov     eax, ecx
        imul    eax, eax
        cmp     eax, ebp
        ja      .dx_next
        mov     eax, [fc_cx]
        add     eax, ecx
        cmp     eax, SCR_W
        jae     .dx_next
        mov     dl, [fc_col]
        mov     [edi + eax], dl
.dx_next:
        inc     ecx
        jmp     .dx_lp
.next_dy:
        inc     esi
        jmp     .dy_lp
.done:
        popad
        ret

; Clipped avatar lower shoulders inside circle (AV_CX, AV_CY, AV_R)
fill_circle_clipped_av:
        pushad
        mov     [fc_cx], eax
        mov     [fc_cy], ebx
        mov     [fc_r], ecx
        mov     [fc_col], dl
        imul    ecx, ecx
        mov     [fc_r2], ecx
        mov     esi, [fc_r]
        neg     esi
.dy_lp:
        cmp     esi, [fc_r]
        jg      .done
        mov     edi, [fc_cy]
        add     edi, esi
        cmp     edi, SCR_H
        jae     .next_dy
        mov     ecx, [fc_r]
        neg     ecx
.dx_lp:
        cmp     ecx, [fc_r]
        jg      .next_dy
        ; Inside shoulders circle?
        mov     eax, ecx
        imul    eax, eax
        mov     edx, esi
        imul    edx, edx
        add     eax, edx
        cmp     eax, [fc_r2]
        ja      .dx_next
        ; Check x in bounds and inside avatar circle (AV_CX, AV_CY, AV_R - 1)
        mov     eax, [fc_cx]
        add     eax, ecx
        cmp     eax, SCR_W
        jae     .dx_next
        mov     ebx, eax
        sub     ebx, AV_CX
        imul    ebx, ebx
        mov     edx, edi
        sub     edx, AV_CY
        imul    edx, edx
        add     ebx, edx
        cmp     ebx, (AV_R - 1) * (AV_R - 1)
        jae     .dx_next
        mov     edx, edi
        shl     edx, 10
        add     edx, eax
        add     edx, [draw_target]
        mov     al, [fc_col]
        mov     [edx], al
.dx_next:
        inc     ecx
        jmp     .dx_lp
.next_dy:
        inc     esi
        jmp     .dy_lp
.done:
        popad
        ret

; Soft dithered bokeh orb for wallpaper
fill_circle_dither:
        pushad
        mov     [fc_cx], eax
        mov     [fc_cy], ebx
        mov     [fc_r], ecx
        mov     [fc_col], dl
        imul    ecx, ecx
        mov     [fc_r2], ecx
        mov     esi, [fc_r]
        neg     esi
.dy_lp:
        cmp     esi, [fc_r]
        jg      .done
        mov     edi, [fc_cy]
        add     edi, esi
        cmp     edi, SCR_H
        jae     .next_dy
        mov     ecx, [fc_r]
        neg     ecx
.dx_lp:
        cmp     ecx, [fc_r]
        jg      .next_dy
        mov     eax, ecx
        imul    eax, eax
        mov     edx, esi
        imul    edx, edx
        add     eax, edx                ; dist^2
        mov     ebp, [fc_r2]
        cmp     eax, ebp
        ja      .dx_next
        ; Compute screen x
        mov     ebx, [fc_cx]
        add     ebx, ecx
        cmp     ebx, SCR_W
        jae     .dx_next
        ; Radial falloff dithering (core 50%, mid 25%, outer 12.5%)
        shr     ebp, 2                  ; r^2 / 4
        cmp     eax, ebp
        jbe     .dith_50
        mov     ebp, [fc_r2]
        shr     ebp, 1                  ; r^2 / 2
        cmp     eax, ebp
        jbe     .dith_25
        ; Outer 12.5%: (x & 3) == 0 && (y & 1) == 0
        test    ebx, 3
        jnz     .dx_next
        test    edi, 1
        jnz     .dx_next
        jmp     .plot
.dith_25:
        test    ebx, 1
        jnz     .dx_next
        test    edi, 1
        jnz     .dx_next
        jmp     .plot
.dith_50:
        mov     eax, ebx
        xor     eax, edi
        test    eax, 1
        jnz     .dx_next
.plot:
        mov     edx, edi
        shl     edx, 10
        add     edx, ebx
        add     edx, [draw_target]
        mov     al, [fc_col]
        mov     [edx], al
.dx_next:
        inc     ecx
        jmp     .dx_lp
.next_dy:
        inc     esi
        jmp     .dy_lp
.done:
        popad
        ret

; =============================================================================
; Text Rendering (1x, 2x, 4x using built-in 8x8 bitmap font)
; =============================================================================
draw_str_1x:
        mov     byte [font_scale], 1
        jmp     draw_str_scaled
draw_str_2x:
        mov     byte [font_scale], 2
        jmp     draw_str_scaled
draw_str_4x:
        mov     byte [font_scale], 4

; EAX=x, EBX=y, ESI=str, DL=color
draw_str_scaled:
        pushad
        mov     [str_x], eax
        mov     [str_y], ebx
        mov     [cur_col], dl
        movzx   ebp, byte [font_scale]
.ch_lp:
        lodsb
        test    al, al
        jz      .done
        cmp     al, 32
        jb      .next_ch
        cmp     al, 127
        jae     .next_ch
        sub     al, 32
        movzx   ecx, al
        shl     ecx, 3
        add     ecx, font_8x8

        ; Draw 8x8 glyph scaled by EBP (LSB-first: bit 0 = leftmost pixel)
        xor     edi, edi                ; row = 0..7
.row_lp:
        mov     bl, [ecx + edi]
        xor     edx, edx                ; col = 0..7
.col_lp:
        test    bl, 1
        jz      .no_px
        push    ebx
        push    ecx
        push    edx
        push    esi
        mov     eax, edx
        imul    eax, ebp
        add     eax, [str_x]
        mov     ebx, edi
        imul    ebx, ebp
        add     ebx, [str_y]
        mov     ecx, ebp
        mov     edx, ebp
        movzx   esi, byte [cur_col]
        call    fill_rect
        pop     esi
        pop     edx
        pop     ecx
        pop     ebx
.no_px:
        shr     bl, 1
        inc     edx
        cmp     edx, 8
        jb      .col_lp
        inc     edi
        cmp     edi, 8
        jb      .row_lp

.next_ch:
        mov     eax, ebp
        shl     eax, 3
        add     [str_x], eax
        jmp     .ch_lp
.done:
        popad
        ret

; =============================================================================
; Helpers
; =============================================================================
strlen:
        push    esi
        xor     eax, eax
.lp:
        cmp     byte [esi + eax], 0
        je      .done
        inc     eax
        jmp     .lp
.done:
        pop     esi
        ret

fmt_2d:
        push    ebx
        push    edx
        xor     edx, edx
        mov     ebx, 10
        div     ebx
        add     al, '0'
        add     dl, '0'
        mov     ah, dl
        pop     edx
        pop     ebx
        ret

; =============================================================================
; Data & Built-in 8x8 Font (ASCII 32..126)
; =============================================================================
str_brand       db 'SpheraOS', 0
str_lang        db 'ENG', 0
str_placeholder db 'Enter Password', 0
str_arrow       db '>', 0
str_sw_left     db '<', 0
str_sw_right    db '>', 0
str_btn_reb     db 'Restart', 0
str_btn_off     db 'Power Off', 0
str_ico_reb     db '()', 0
str_ico_off     db '[]', 0

sys_dir_path    db '/SYS', 0
root_dir_path   db '/', 0
cfg_name        db 'USERS.CFG', 0
def_user        db 'root', 0
cmd_reboot      db 'reboot', 0
cmd_poweroff    db 'poweroff', 0

shake_table     dd -8, 8, -5, 5

cursor_rows:
        db 10000000b
        db 11000000b
        db 11100000b
        db 11110000b
        db 11111000b
        db 11111100b
        db 11111110b
        db 11111000b
        db 11011000b
        db 10001100b
        db 00001100b
        db 00000110b

; Standard 8x8 BIOS-style ASCII font (32..126)
font_8x8:
        db 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00 ; ' '
        db 0x18,0x3C,0x3C,0x18,0x18,0x00,0x18,0x00 ; '!'
        db 0x36,0x36,0x00,0x00,0x00,0x00,0x00,0x00 ; '"'
        db 0x36,0x36,0x7F,0x36,0x7F,0x36,0x36,0x00 ; '#'
        db 0x0C,0x3E,0x03,0x1E,0x30,0x1F,0x0C,0x00 ; '$'
        db 0x00,0x63,0x33,0x18,0x0C,0x66,0x63,0x00 ; '%'
        db 0x1C,0x36,0x1C,0x6E,0x3B,0x33,0x6E,0x00 ; '&'
        db 0x06,0x06,0x03,0x00,0x00,0x00,0x00,0x00 ; '''
        db 0x18,0x0C,0x06,0x06,0x06,0x0C,0x18,0x00 ; '('
        db 0x06,0x0C,0x18,0x18,0x18,0x0C,0x06,0x00 ; ')'
        db 0x00,0x66,0x3C,0xFF,0x3C,0x66,0x00,0x00 ; '*'
        db 0x00,0x0C,0x0C,0x3F,0x0C,0x0C,0x00,0x00 ; '+'
        db 0x00,0x00,0x00,0x00,0x00,0x0C,0x0C,0x06 ; ','
        db 0x00,0x00,0x00,0x3F,0x00,0x00,0x00,0x00 ; '-'
        db 0x00,0x00,0x00,0x00,0x00,0x0C,0x0C,0x00 ; '.'
        db 0x60,0x30,0x18,0x0C,0x06,0x03,0x01,0x00 ; '/'
        db 0x3E,0x63,0x73,0x7B,0x6F,0x67,0x3E,0x00 ; '0'
        db 0x0C,0x0E,0x0C,0x0C,0x0C,0x0C,0x3F,0x00 ; '1'
        db 0x1E,0x33,0x30,0x1C,0x06,0x33,0x3F,0x00 ; '2'
        db 0x1E,0x33,0x30,0x1C,0x30,0x33,0x1E,0x00 ; '3'
        db 0x38,0x3C,0x36,0x33,0x7F,0x30,0x78,0x00 ; '4'
        db 0x3F,0x03,0x1F,0x30,0x30,0x33,0x1E,0x00 ; '5'
        db 0x1C,0x06,0x03,0x1F,0x33,0x33,0x1E,0x00 ; '6'
        db 0x3F,0x33,0x30,0x18,0x0C,0x0C,0x0C,0x00 ; '7'
        db 0x1E,0x33,0x33,0x1E,0x33,0x33,0x1E,0x00 ; '8'
        db 0x1E,0x33,0x33,0x3E,0x30,0x18,0x0E,0x00 ; '9'
        db 0x00,0x0C,0x0C,0x00,0x00,0x0C,0x0C,0x00 ; ':'
        db 0x00,0x0C,0x0C,0x00,0x00,0x0C,0x0C,0x06 ; ';'
        db 0x18,0x0C,0x06,0x03,0x06,0x0C,0x18,0x00 ; '<'
        db 0x00,0x00,0x3F,0x00,0x00,0x3F,0x00,0x00 ; '='
        db 0x06,0x0C,0x18,0x30,0x18,0x0C,0x06,0x00 ; '>'
        db 0x1E,0x33,0x30,0x18,0x0C,0x00,0x0C,0x00 ; '?'
        db 0x3E,0x63,0x7B,0x7B,0x7B,0x03,0x1E,0x00 ; '@'
        db 0x0C,0x1E,0x33,0x33,0x3F,0x33,0x33,0x00 ; 'A'
        db 0x3F,0x66,0x66,0x3E,0x66,0x66,0x3F,0x00 ; 'B'
        db 0x3C,0x66,0x03,0x03,0x03,0x66,0x3C,0x00 ; 'C'
        db 0x1F,0x36,0x66,0x66,0x66,0x36,0x1F,0x00 ; 'D'
        db 0x7F,0x46,0x16,0x1E,0x16,0x46,0x7F,0x00 ; 'E'
        db 0x7F,0x46,0x16,0x1E,0x16,0x06,0x0F,0x00 ; 'F'
        db 0x3C,0x66,0x03,0x03,0x73,0x66,0x7C,0x00 ; 'G'
        db 0x33,0x33,0x33,0x3F,0x33,0x33,0x33,0x00 ; 'H'
        db 0x1E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00 ; 'I'
        db 0x78,0x30,0x30,0x30,0x33,0x33,0x1E,0x00 ; 'J'
        db 0x67,0x66,0x36,0x1E,0x36,0x66,0x67,0x00 ; 'K'
        db 0x0F,0x06,0x06,0x06,0x46,0x66,0x7F,0x00 ; 'L'
        db 0x63,0x77,0x7F,0x7F,0x6B,0x63,0x63,0x00 ; 'M'
        db 0x63,0x67,0x6F,0x7B,0x73,0x63,0x63,0x00 ; 'N'
        db 0x1C,0x36,0x63,0x63,0x63,0x36,0x1C,0x00 ; 'O'
        db 0x3F,0x66,0x66,0x3E,0x06,0x06,0x0F,0x00 ; 'P'
        db 0x1E,0x33,0x33,0x33,0x3B,0x1E,0x38,0x00 ; 'Q'
        db 0x3F,0x66,0x66,0x3E,0x36,0x66,0x67,0x00 ; 'R'
        db 0x1E,0x33,0x07,0x0E,0x38,0x33,0x1E,0x00 ; 'S'
        db 0x3F,0x2D,0x0C,0x0C,0x0C,0x0C,0x1E,0x00 ; 'T'
        db 0x33,0x33,0x33,0x33,0x33,0x33,0x3F,0x00 ; 'U'
        db 0x33,0x33,0x33,0x33,0x33,0x1E,0x0C,0x00 ; 'V'
        db 0x63,0x63,0x63,0x6B,0x7F,0x77,0x63,0x00 ; 'W'
        db 0x63,0x63,0x36,0x1C,0x1C,0x36,0x63,0x00 ; 'X'
        db 0x33,0x33,0x33,0x1E,0x0C,0x0C,0x1E,0x00 ; 'Y'
        db 0x7F,0x63,0x31,0x18,0x4C,0x66,0x7F,0x00 ; 'Z'
        db 0x1E,0x06,0x06,0x06,0x06,0x06,0x1E,0x00 ; '['
        db 0x03,0x06,0x0C,0x18,0x30,0x60,0x40,0x00 ; '\'
        db 0x1E,0x18,0x18,0x18,0x18,0x18,0x1E,0x00 ; ']'
        db 0x08,0x1C,0x36,0x63,0x00,0x00,0x00,0x00 ; '^'
        db 0x00,0x00,0x00,0x00,0x00,0x00,0x00,0xFF ; '_'
        db 0x0C,0x0C,0x18,0x00,0x00,0x00,0x00,0x00 ; '`'
        db 0x00,0x00,0x1E,0x30,0x3E,0x33,0x6E,0x00 ; 'a'
        db 0x07,0x06,0x06,0x3E,0x66,0x66,0x3B,0x00 ; 'b'
        db 0x00,0x00,0x1E,0x33,0x03,0x33,0x1E,0x00 ; 'c'
        db 0x38,0x30,0x30,0x3E,0x33,0x33,0x6E,0x00 ; 'd'
        db 0x00,0x00,0x1E,0x33,0x3F,0x03,0x1E,0x00 ; 'e'
        db 0x1C,0x36,0x06,0x0F,0x06,0x06,0x0F,0x00 ; 'f'
        db 0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x1F ; 'g'
        db 0x07,0x06,0x36,0x6E,0x66,0x66,0x67,0x00 ; 'h'
        db 0x0C,0x00,0x0E,0x0C,0x0C,0x0C,0x1E,0x00 ; 'i'
        db 0x30,0x00,0x30,0x30,0x30,0x33,0x33,0x1E ; 'j'
        db 0x07,0x06,0x66,0x36,0x1E,0x36,0x67,0x00 ; 'k'
        db 0x0E,0x0C,0x0C,0x0C,0x0C,0x0C,0x1E,0x00 ; 'l'
        db 0x00,0x00,0x33,0x7F,0x7F,0x6B,0x63,0x00 ; 'm'
        db 0x00,0x00,0x1F,0x33,0x33,0x33,0x33,0x00 ; 'n'
        db 0x00,0x00,0x1E,0x33,0x33,0x33,0x1E,0x00 ; 'o'
        db 0x00,0x00,0x3B,0x66,0x66,0x3E,0x06,0x0F ; 'p'
        db 0x00,0x00,0x6E,0x33,0x33,0x3E,0x30,0x78 ; 'q'
        db 0x00,0x00,0x3B,0x6E,0x66,0x06,0x0F,0x00 ; 'r'
        db 0x00,0x00,0x3E,0x03,0x1E,0x30,0x1F,0x00 ; 's'
        db 0x08,0x0C,0x3E,0x0C,0x0C,0x2C,0x18,0x00 ; 't'
        db 0x00,0x00,0x33,0x33,0x33,0x33,0x6E,0x00 ; 'u'
        db 0x00,0x00,0x33,0x33,0x33,0x1E,0x0C,0x00 ; 'v'
        db 0x00,0x00,0x63,0x6B,0x7F,0x7F,0x36,0x00 ; 'w'
        db 0x00,0x00,0x63,0x36,0x1C,0x36,0x63,0x00 ; 'x'
        db 0x00,0x00,0x33,0x33,0x33,0x3E,0x30,0x1F ; 'y'
        db 0x00,0x00,0x3F,0x19,0x0C,0x26,0x3F,0x00 ; 'z'
        db 0x38,0x0C,0x0C,0x07,0x0C,0x0C,0x38,0x00 ; '{'
        db 0x18,0x18,0x18,0x00,0x18,0x18,0x18,0x00 ; '|'
        db 0x07,0x0C,0x0C,0x38,0x0C,0x0C,0x07,0x00 ; '}'
        db 0x6E,0x3B,0x00,0x00,0x00,0x00,0x00,0x00 ; '~'

; =============================================================================
; Variables
; =============================================================================
align 4
fb_addr         dd 0
draw_target     dd BACKBUF
cur_mx          dd 512
cur_my          dd 384
prev_btn        dd 0
pass_len        dd 0
shake_timer     dd 0
shake_dx        dd 0
err_flag        dd 0
fc_cx           dd 0
fc_cy           dd 0
fc_r            dd 0
fc_r2           dd 0
fc_col          db 0
has_cfg         db 0
font_scale      db 1
cur_col         db 15
str_x           dd 0
str_y           dd 0
user_count      dd 1
cur_user_idx    dd 0
pass_buf        times 32 db 0
user_names      times (MAX_USERS * 32) db 0
user_passes     times (MAX_USERS * 32) db 0
user_admins     times MAX_USERS db 0
align 4
chip_x1         times MAX_USERS dd 0
chip_x2         times MAX_USERS dd 0
str_time_buf    times 8 db 0

sph_end:
sph_mem_end:
