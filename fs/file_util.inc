; SPDX-License-Identifier: Proprietary
; fs/file_util.inc - File loading, hex dump & text helpers

; -----------------------------------------------------------------------------
;  File loading / hex dump / text helpers used by the commands
; -----------------------------------------------------------------------------
load_file_buf:                      ; ESI=path -> CF, file_size
    pushad
    call split_path
    jc .fail
    mov eax, [sp_parent]
    mov esi, NAME83
    mov edi, ENTRY_OUT
    call dir_find
    test eax, eax
    jz .fail
    test byte [ENTRY_OUT + E_ATTR], 0x10
    jnz .fail
    mov eax, [ENTRY_OUT + E_SIZE]
    mov [file_real_size], eax
    cmp eax, FILE_MAX
    jbe .size_ok
    mov eax, FILE_MAX
.size_ok:
    mov [file_size], eax
    mov eax, [ENTRY_OUT + E_CLUSTER]
    mov edx, [file_size]
    mov edi, FILE_BUF
    call read_file_to_buf
    cmp eax, [file_size]
    jb .fail
    popad
    clc
    ret
.fail:
    popad
    stc
    ret

hex_dump_buf:                       ; ESI=buffer, ECX=length
    pushad
    mov [hd_ptr], esi
    mov [hd_len], ecx
    xor ebp, ebp
.line:
    cmp ebp, [hd_len]
    jae .done
    mov eax, ebp
    call print_hex32
    mov al, ':'
    call print_char
    mov al, ' '
    call print_char
    xor ebx, ebx
.hex:
    cmp ebx, 16
    jae .ascii
    mov eax, ebp
    add eax, ebx
    cmp eax, [hd_len]
    jae .pad
    mov edx, [hd_ptr]
    add edx, eax
    movzx eax, byte [edx]
    call print_hex8
    mov al, ' '
    call print_char
    jmp .hex_next
.pad:
    mov esi, msg_hex_pad
    call print_string
.hex_next:
    inc ebx
    jmp .hex
.ascii:
    mov al, ' '
    call print_char
    mov al, '|'
    call print_char
    xor ebx, ebx
.ascii_loop:
    cmp ebx, 16
    jae .ascii_end
    mov eax, ebp
    add eax, ebx
    cmp eax, [hd_len]
    jae .ascii_end
    mov edx, [hd_ptr]
    add edx, eax
    movzx eax, byte [edx]
    cmp al, 32
    jb .dot
    cmp al, 126
    ja .dot
    jmp .put
.dot:
    mov al, '.'
.put:
    call print_char
    inc ebx
    jmp .ascii_loop
.ascii_end:
    mov al, '|'
    call print_char
    call print_nl
    add ebp, 16
    jmp .line
.done:
    popad
    ret

