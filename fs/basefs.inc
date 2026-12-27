; SPDX-License-Identifier: Proprietary
; fs/basefs.inc - BaseFS (SBF1) unpacker

; =============================================================================
;  BaseFS (SBF1) unpacker
; =============================================================================
; SBF1 header: magic u32, count u32, total_size u32, flags u32.
; Entry: path[64], type u8, pad[3], offset u32, size u32, pad[8].
; unpack_sbf1_core: распаковка SBF1 из [unpack_img_ptr] (макс. [unpack_img_max]).
unpack_sbf1_core:
    pushad
    mov dword [unpack_ok], 0
    mov dword [unpack_skipped], 0

    mov ebp, [unpack_img_ptr]
    cmp dword [ebp+0], 0x31464253                ; 'SBF1'
    jne .bad_image
    mov eax, [ebp+8]                             ; BF_TOTAL
    cmp eax, [unpack_img_max]
    ja .bad_image
    cmp eax, 16
    jb .bad_image
    mov ebx, [ebp+4]                             ; BF_COUNT
    mov edx, ebx
    imul edx, 84
    add edx, 16
    jc .bad_image
    cmp edx, eax
    ja .bad_image

    ; Грубая проверка: образ не должен быть больше всего целевого диска.
    mov ecx, [cur_drive]
    mov ecx, [drv_sectors + ecx*4]
    shl ecx, 9                                   ; sectors * 512
    jc .disk_check_ok                            ; >= 2 GiB overflows 32-bit, fits
    cmp eax, ecx
    ja .too_large
.disk_check_ok:

    mov [unpack_count], ebx
    mov [bfs_total], ebx
    mov dword [bfs_done], 0
    mov dword [unpack_entry], 16
.entry_loop:
    cmp dword [unpack_count], 0
    je .success
    mov esi, [unpack_img_ptr]
    add esi, [unpack_entry]
    mov [unpack_record], esi
    dec dword [unpack_count]

    ; Проверить тип записи. Каталоги создаём автоматически через helper.
    cmp byte [esi+64], 1
    je .file_entry
    cmp byte [esi+64], 2
    jne .skip_entry

    ; split_path портит строку, поэтому копируем path[64] в PATH_TMP.
    push esi
    mov edi, PATH_TMP
    mov ecx, 64
    call memcpy
    pop esi
    mov byte [PATH_TMP+63], 0
    mov esi, PATH_TMP
    call inst_mkdir_helper
    jc .skip_entry
    inc dword [unpack_ok]
    jmp .next_entry

.file_entry:
    ; Проверить offset+size внутри образа.
    mov eax, [esi+68]
    mov edx, [esi+72]
    mov ebx, eax
    add ebx, edx
    jc .skip_entry
    mov ebp, [unpack_img_ptr]
    cmp ebx, [ebp+8]
    ja .skip_entry

    ; split_path портит строку, поэтому копируем path[64] в PATH_TMP.
    push esi
    mov edi, PATH_TMP
    mov ecx, 64
    call memcpy
    pop esi
    mov byte [PATH_TMP+63], 0
    mov esi, PATH_TMP
    call split_path
    jc .skip_entry
    ; split_path оставляет родительский кластер в EAX и NAME83 в NAME83.
    push eax
    mov esi, NAME83
    xor edx, edx                               ; create/overwrite
    call fw_open
    pop eax
    jc .skip_entry

    ; fw_* могут портить регистры — параметры задаём непосредственно перед вызовом.
    mov esi, [unpack_img_ptr]
    mov eax, [unpack_record]
    mov edx, [eax+68]
    add esi, edx
    mov ecx, [eax+72]                             ; size из исходной записи
    call fw_write
    jc .write_failed
    call fw_close
    inc dword [unpack_ok]
    jmp .next_entry
.write_failed:
    call fw_close
    jmp .skip_counted
.skip_entry:
.skip_counted:
    inc dword [unpack_skipped]
.next_entry:
    inc dword [bfs_done]
    call bfs_draw_progress
    add dword [unpack_entry], 84
    jmp .entry_loop

.too_large:
    mov esi, msg_basefs_too_large
    call print_string
    jmp .fail
.bad_image:
    mov esi, msg_basefs_bad
    call print_string
.fail:
    popad
    stc
    ret
.success:
    call print_nl
    cmp dword [unpack_skipped], 0
    jne .succ_warn
    mov esi, bfs_str_ok_hdr
    call klog_ok
    jmp .succ_stats
.succ_warn:
    mov esi, bfs_str_warn_hdr
    call klog_warn
.succ_stats:
    mov esi, msg_basefs_result
    call print_string
    mov eax, [unpack_ok]
    call print_u32
    mov esi, msg_basefs_skipped
    call print_string
    mov eax, [unpack_skipped]
    call print_u32
    call print_nl
    popad
    clc
    ret

; Draw single-line progress bar: [############--------] 64% (60/94)
bfs_draw_progress:
    pushad
    mov eax, [bfs_total]
    test eax, eax
    jz .bp_done
    mov al, 13
    call print_char
    mov byte [vga_attr], 0x0F
    mov al, '['
    call print_char
    ; pct = done * 100 / total
    mov eax, [bfs_done]
    imul eax, 100
    xor edx, edx
    div dword [bfs_total]
    mov [bfs_pct], eax
    ; filled = pct / 5  (20 chars total)
    xor edx, edx
    mov ebx, 5
    div ebx
    mov ebx, eax                    ; filled count 0..20
    xor ecx, ecx
.bp_bar:
    cmp ecx, 20
    jae .bp_bar_end
    cmp ecx, ebx
    jae .bp_empty
    mov byte [vga_attr], 0x0A       ; bright green '#'
    mov al, '#'
    jmp .bp_emit
.bp_empty:
    mov byte [vga_attr], 0x08       ; dark gray '-'
    mov al, '-'
.bp_emit:
    call print_char
    inc ecx
    jmp .bp_bar
.bp_bar_end:
    mov byte [vga_attr], 0x0F
    mov al, ']'
    call print_char
    mov al, ' '
    call print_char
    mov eax, [bfs_pct]
    call print_u32
    mov al, '%'
    call print_char
    mov al, ' '
    call print_char
    mov byte [vga_attr], 0x07
    mov al, '('
    call print_char
    mov eax, [bfs_done]
    call print_u32
    mov al, '/'
    call print_char
    mov eax, [bfs_total]
    call print_u32
    mov al, ')'
    call print_char
    mov al, ' '
    call print_char
.bp_done:
    popad
    ret

bfs_total:        dd 0
bfs_done:         dd 0
bfs_pct:          dd 0
bfs_str_ok_hdr:   db 'BaseFS unpacked successfully', 0
bfs_str_warn_hdr: db 'BaseFS unpacked with skipped entries', 0

unpack_basefs_core:
    mov dword [unpack_img_ptr], basefs_image
    mov dword [unpack_img_max], (basefs_image_end - basefs_image)
    jmp unpack_sbf1_core

; Командная оболочка: проверка FAT32 остаётся снаружи core.
cmd_unpack_basefs:
    call require_fat32
    jc .done
    call unpack_basefs_core
.done:
    ret

