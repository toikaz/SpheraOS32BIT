; =============================================================================
; LIBC.INC - SpheraOS/32 C Runtime & Standard Library (32-bit FASM, SPG1 ABI)
; =============================================================================
use32
org 700000h
db 'SPG1'

_libc_start:
    mov [_libc_ctx], esi
    mov [_libc_entry_esp], esp
    mov dword [_libc_heap_ptr], 800000h
    mov dword [_libc_heap_end], 0C00000h
    call _libc_init_args
    push _libc_argv
    push dword [_libc_argc]
    call _main
    add esp, 8
    ret

; --- Parse spg_api_args into argc / argv ---
_libc_init_args:
    push ebx
    push esi
    push edi
    mov dword [_libc_argv], _libc_prog_name
    mov dword [_libc_argc], 1
    mov ebx, [_libc_ctx]
    call dword [ebx + 12]       ; spg_api_args -> eax
    test eax, eax
    jz .done
    mov esi, eax
    mov edi, _libc_cmdline
    mov ecx, 63
.copy_cmd:
    lodsb
    stosb
    test al, al
    jz .copied
    dec ecx
    jnz .copy_cmd
    mov byte [edi], 0
.copied:
    mov esi, _libc_cmdline
.next_tok:
    mov al, [esi]
    test al, al
    jz .done
    cmp al, ' '
    je .skip_ws
    cmp al, 9
    je .skip_ws
    jmp .start_tok
.skip_ws:
    inc esi
    jmp .next_tok
.start_tok:
    cmp dword [_libc_argc], 16
    jge .done
    cmp byte [esi], '"'
    je .quoted_tok
    mov eax, [_libc_argc]
    mov [_libc_argv + eax*4], esi
    inc dword [_libc_argc]
.scan_tok:
    mov al, [esi]
    test al, al
    jz .done
    cmp al, ' '
    je .end_tok
    cmp al, 9
    je .end_tok
    inc esi
    jmp .scan_tok
.end_tok:
    mov byte [esi], 0
    inc esi
    jmp .next_tok
.quoted_tok:
    inc esi
    mov eax, [_libc_argc]
    mov [_libc_argv + eax*4], esi
    inc dword [_libc_argc]
.scan_q:
    mov al, [esi]
    test al, al
    jz .done
    cmp al, '"'
    je .end_tok
    inc esi
    jmp .scan_q
.done:
    mov eax, [_libc_argc]
    mov dword [_libc_argv + eax*4], 0
    pop edi
    pop esi
    pop ebx
    ret

; =============================================================================
; Console I/O (via spg_ctx)
; =============================================================================

; void exit(int code)
_exit:
    mov eax, [esp + 4]
    mov esp, [_libc_entry_esp]
    ret

; int putchar(int c)
_putchar:
    push ebx
    push esi
    push edi
    mov eax, [esp + 16]
    mov ebx, [_libc_ctx]
    push eax
    call dword [ebx + 4]        ; spg_api_putc (al)
    pop eax
    and eax, 0FFh
    pop edi
    pop esi
    pop ebx
    ret

; void putstr(const char *s)  -- prints string without newline
_putstr:
    push ebx
    push esi
    push edi
    mov esi, [esp + 16]
    test esi, esi
    jz .done
    mov ebx, [_libc_ctx]
    call dword [ebx + 0]        ; spg_api_puts (esi)
.done:
    xor eax, eax
    pop edi
    pop esi
    pop ebx
    ret

; int puts(const char *s)
_puts:
    push dword [esp + 4]
    call _putstr
    add esp, 4
    push 10
    call _putchar
    add esp, 4
    xor eax, eax
    ret

; void cls(void)
_cls:
    push ebx
    push esi
    push edi
    mov ebx, [_libc_ctx]
    call dword [ebx + 8]        ; spg_api_cls
    xor eax, eax
    pop edi
    pop esi
    pop ebx
    ret

; int getchar(void)
_getchar:
    push ebx
    push esi
    push edi
    mov ebx, [_libc_ctx]
    call dword [ebx + 20]       ; spg_api_wait_key -> eax
    pop edi
    pop esi
    pop ebx
    ret

; int pollkey(void)
_pollkey:
    push ebx
    push esi
    push edi
    mov ebx, [_libc_ctx]
    call dword [ebx + 16]       ; spg_api_poll_key -> eax (-1 if none)
    pop edi
    pop esi
    pop ebx
    ret

; char *gets(char *buf, int max_len)
_gets:
    push ebx
    push esi
    push edi
    mov edi, [esp + 16]         ; buf
    mov ebx, [esp + 20]         ; max_len
    cmp ebx, 1
    jle .fail
    dec ebx                     ; leave space for NUL
    xor esi, esi                ; count
.loop:
    call _getchar
    cmp eax, 13
    je .done
    cmp eax, 10
    je .done
    cmp eax, 8
    je .bksp
    cmp eax, 32
    jl .loop
    cmp eax, 126
    jg .loop
    cmp esi, ebx
    jge .loop
    mov [edi + esi], al
    inc esi
    push eax
    call _putchar
    add esp, 4
    jmp .loop
.bksp:
    test esi, esi
    jz .loop
    dec esi
    push 8
    call _putchar
    add esp, 4
    jmp .loop
.done:
    mov byte [edi + esi], 0
    push 10
    call _putchar
    add esp, 4
    mov eax, edi
    pop edi
    pop esi
    pop ebx
    ret
.fail:
    xor eax, eax
    pop edi
    pop esi
    pop ebx
    ret

; =============================================================================
; Formatted Output: printf & sprintf
; =============================================================================

_libc_out_char:
    ; al = char, edi = out_buf (or 0 for console)
    test edi, edi
    jz .console
    stosb
    ret
.console:
    push eax
    and eax, 0FFh
    push eax
    call _putchar
    add esp, 4
    pop eax
    ret

_libc_fmt_core:
    ; esi = fmt, ebp = ptr to first vararg, edi = out_buf (0 = console)
    push ebx
    mov dword [_libc_fmt_cnt], 0
.loop:
    lodsb
    test al, al
    jz .done
    cmp al, '%'
    je .fmt
    call _libc_out_char
    inc dword [_libc_fmt_cnt]
    jmp .loop
.fmt:
    xor ecx, ecx                ; width
    mov byte [_libc_pad_ch], ' '
    cmp byte [esi], '0'
    jne .parse_w
    mov byte [_libc_pad_ch], '0'
    inc esi
.parse_w:
    mov al, [esi]
    cmp al, '0'
    jb .check_spec
    cmp al, '9'
    ja .check_spec
    imul ecx, 10
    sub al, '0'
    movzx eax, al
    add ecx, eax
    inc esi
    jmp .parse_w
.check_spec:
    lodsb
    test al, al
    jz .done
    cmp al, '%'
    je .lit_pct
    cmp al, 'c'
    je .spec_c
    cmp al, 's'
    je .spec_s
    cmp al, 'd'
    je .spec_d
    cmp al, 'i'
    je .spec_d
    cmp al, 'u'
    je .spec_u
    cmp al, 'x'
    je .spec_x
    cmp al, 'X'
    je .spec_X
    ; unknown specifier: print as-is
    push eax
    mov al, '%'
    call _libc_out_char
    inc dword [_libc_fmt_cnt]
    pop eax
    call _libc_out_char
    inc dword [_libc_fmt_cnt]
    jmp .loop

.lit_pct:
    mov al, '%'
    call _libc_out_char
    inc dword [_libc_fmt_cnt]
    jmp .loop

.spec_c:
    mov eax, [ebp]
    add ebp, 4
    call _libc_out_char
    inc dword [_libc_fmt_cnt]
    jmp .loop

.spec_s:
    mov ebx, [ebp]
    add ebp, 4
    test ebx, ebx
    jnz .s_ok
    mov ebx, _libc_null_str
.s_ok:
    ; compute length of ebx in edx
    push esi
    mov esi, ebx
    xor edx, edx
.s_len:
    cmp byte [esi + edx], 0
    je .s_pad
    inc edx
    jmp .s_len
.s_pad:
    cmp edx, ecx
    jge .s_emit
    push ecx
    sub ecx, edx
.s_pad_lp:
    mov al, ' '
    call _libc_out_char
    inc dword [_libc_fmt_cnt]
    dec ecx
    jnz .s_pad_lp
    pop ecx
.s_emit:
    mov al, [ebx]
    test al, al
    jz .s_done
    call _libc_out_char
    inc dword [_libc_fmt_cnt]
    inc ebx
    jmp .s_emit
.s_done:
    pop esi
    jmp .loop

.spec_d:
    mov eax, [ebp]
    add ebp, 4
    xor edx, edx                ; sign flag = 0
    test eax, eax
    jge .d_pos
    neg eax
    mov edx, 1
.d_pos:
    push edx
    mov ebx, 10
    call _libc_fmt_num
    pop edx
    jmp .loop

.spec_u:
    mov eax, [ebp]
    add ebp, 4
    xor edx, edx
    mov ebx, 10
    call _libc_fmt_num
    jmp .loop

.spec_x:
    mov eax, [ebp]
    add ebp, 4
    xor edx, edx
    mov ebx, 16
    mov byte [_libc_hex_a], 'a'
    call _libc_fmt_num
    jmp .loop

.spec_X:
    mov eax, [ebp]
    add ebp, 4
    xor edx, edx
    mov ebx, 16
    mov byte [_libc_hex_a], 'A'
    call _libc_fmt_num
    jmp .loop

.done:
    test edi, edi
    jz .ret_cnt
    mov byte [edi], 0
.ret_cnt:
    mov eax, [_libc_fmt_cnt]
    pop ebx
    ret

; eax = unsigned val, ebx = base (10 or 16), edx = negative flag, ecx = width
_libc_fmt_num:
    push esi
    push edx                    ; save neg flag
    mov esi, _libc_num_buf + 31
    mov byte [esi], 0
.conv:
    xor edx, edx
    div ebx
    cmp dl, 10
    jb .dig
    sub dl, 10
    add dl, [_libc_hex_a]
    jmp .store
.dig:
    add dl, '0'
.store:
    dec esi
    mov [esi], dl
    test eax, eax
    jnz .conv

    ; length = (_libc_num_buf + 31) - esi
    mov eax, _libc_num_buf + 31
    sub eax, esi
    pop edx                     ; neg flag
    test edx, edx
    jz .no_minus_len
    inc eax
.no_minus_len:
    cmp byte [_libc_pad_ch], '0'
    je .zero_pad
    ; space pad before '-'
.sp_pad:
    cmp eax, ecx
    jge .emit_sign
    push eax
    mov al, ' '
    call _libc_out_char
    inc dword [_libc_fmt_cnt]
    pop eax
    inc eax
    jmp .sp_pad
.emit_sign:
    test edx, edx
    jz .emit_digits
    mov al, '-'
    call _libc_out_char
    inc dword [_libc_fmt_cnt]
    jmp .emit_digits
.zero_pad:
    test edx, edx
    jz .zp_loop
    push eax
    mov al, '-'
    call _libc_out_char
    inc dword [_libc_fmt_cnt]
    pop eax
.zp_loop:
    cmp eax, ecx
    jge .emit_digits
    push eax
    mov al, '0'
    call _libc_out_char
    inc dword [_libc_fmt_cnt]
    pop eax
    inc eax
    jmp .zp_loop
.emit_digits:
    mov al, [esi]
    test al, al
    jz .done
    call _libc_out_char
    inc dword [_libc_fmt_cnt]
    inc esi
    jmp .emit_digits
.done:
    pop esi
    ret

; int printf(const char *fmt, ...)
_printf:
    push ebp
    push esi
    push edi
    mov esi, [esp + 16]         ; fmt
    lea ebp, [esp + 20]         ; first vararg
    xor edi, edi                ; console output
    call _libc_fmt_core
    pop edi
    pop esi
    pop ebp
    ret

; int sprintf(char *buf, const char *fmt, ...)
_sprintf:
    push ebp
    push esi
    push edi
    mov edi, [esp + 16]         ; buf
    mov esi, [esp + 20]         ; fmt
    lea ebp, [esp + 24]         ; first vararg
    call _libc_fmt_core
    pop edi
    pop esi
    pop ebp
    ret

; =============================================================================
; Strings & Memory
; =============================================================================

; int strlen(const char *s)
_strlen:
    mov edx, [esp + 4]
    xor eax, eax
    test edx, edx
    jz .done
.lp:
    cmp byte [edx + eax], 0
    je .done
    inc eax
    jmp .lp
.done:
    ret

; int strcmp(const char *a, const char *b)
_strcmp:
    push esi
    push edi
    mov esi, [esp + 12]
    mov edi, [esp + 16]
.lp:
    movzx eax, byte [esi]
    movzx ecx, byte [edi]
    cmp eax, ecx
    jne .diff
    test eax, eax
    jz .eq
    inc esi
    inc edi
    jmp .lp
.diff:
    sub eax, ecx
    pop edi
    pop esi
    ret
.eq:
    xor eax, eax
    pop edi
    pop esi
    ret

; int strncmp(const char *a, const char *b, int n)
_strncmp:
    push esi
    push edi
    mov esi, [esp + 12]
    mov edi, [esp + 16]
    mov edx, [esp + 20]
    test edx, edx
    jle .eq
.lp:
    movzx eax, byte [esi]
    movzx ecx, byte [edi]
    cmp eax, ecx
    jne .diff
    test eax, eax
    jz .eq
    inc esi
    inc edi
    dec edx
    jnz .lp
.eq:
    xor eax, eax
    pop edi
    pop esi
    ret
.diff:
    sub eax, ecx
    pop edi
    pop esi
    ret

; char *strcpy(char *dst, const char *src)
_strcpy:
    push esi
    push edi
    mov edi, [esp + 12]
    mov esi, [esp + 16]
    mov edx, edi
.lp:
    lodsb
    stosb
    test al, al
    jnz .lp
    mov eax, edx
    pop edi
    pop esi
    ret

; char *strcat(char *dst, const char *src)
_strcat:
    push esi
    push edi
    mov edi, [esp + 12]
    mov esi, [esp + 16]
    mov edx, edi
.find_end:
    cmp byte [edi], 0
    je .cp
    inc edi
    jmp .find_end
.cp:
    lodsb
    stosb
    test al, al
    jnz .cp
    mov eax, edx
    pop edi
    pop esi
    ret

; char *strchr(const char *s, int c)
_strchr:
    mov edx, [esp + 4]
    mov ecx, [esp + 8]
.lp:
    mov al, [edx]
    cmp al, cl
    je .found
    test al, al
    jz .none
    inc edx
    jmp .lp
.found:
    mov eax, edx
    ret
.none:
    xor eax, eax
    ret

; void *memcpy(void *dst, const void *src, int n)
_memcpy:
    push esi
    push edi
    mov edi, [esp + 12]
    mov esi, [esp + 16]
    mov ecx, [esp + 20]
    mov eax, edi
    test ecx, ecx
    jle .done
    rep movsb
.done:
    pop edi
    pop esi
    ret

; void *memset(void *dst, int c, int n)
_memset:
    push edi
    mov edi, [esp + 8]
    mov eax, [esp + 12]
    mov ecx, [esp + 16]
    mov edx, edi
    test ecx, ecx
    jle .done
    rep stosb
.done:
    mov eax, edx
    pop edi
    ret

; int memcmp(const void *a, const void *b, int n)
_memcmp:
    push esi
    push edi
    mov esi, [esp + 12]
    mov edi, [esp + 16]
    mov edx, [esp + 20]
    test edx, edx
    jle .eq
.lp:
    movzx eax, byte [esi]
    movzx ecx, byte [edi]
    cmp eax, ecx
    jne .diff
    inc esi
    inc edi
    dec edx
    jnz .lp
.eq:
    xor eax, eax
    pop edi
    pop esi
    ret
.diff:
    sub eax, ecx
    pop edi
    pop esi
    ret

; =============================================================================
; Character Classification & Conversions
; =============================================================================

_isdigit:
    mov eax, [esp + 4]
    cmp eax, '0'
    jb .no
    cmp eax, '9'
    ja .no
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

_isalpha:
    mov eax, [esp + 4]
    cmp eax, 'A'
    jb .no
    cmp eax, 'Z'
    jbe .yes
    cmp eax, 'a'
    jb .no
    cmp eax, 'z'
    ja .no
.yes:
    mov eax, 1
    ret
.no:
    xor eax, eax
    ret

_isalnum:
    push dword [esp + 4]
    call _isalpha
    add esp, 4
    test eax, eax
    jnz .yes
    push dword [esp + 4]
    call _isdigit
    add esp, 4
    ret
.yes:
    mov eax, 1
    ret

_isspace:
    mov eax, [esp + 4]
    cmp eax, ' '
    je .yes
    cmp eax, 9
    je .yes
    cmp eax, 10
    je .yes
    cmp eax, 13
    je .yes
    xor eax, eax
    ret
.yes:
    mov eax, 1
    ret

_toupper:
    mov eax, [esp + 4]
    cmp eax, 'a'
    jb .done
    cmp eax, 'z'
    ja .done
    sub eax, 32
.done:
    ret

_tolower:
    mov eax, [esp + 4]
    cmp eax, 'A'
    jb .done
    cmp eax, 'Z'
    ja .done
    add eax, 32
.done:
    ret

_abs:
    mov eax, [esp + 4]
    test eax, eax
    jge .done
    neg eax
.done:
    ret

; int atoi(const char *s)
_atoi:
    push esi
    mov esi, [esp + 8]
    xor eax, eax
    mov ecx, 1
    test esi, esi
    jz .done
.ws:
    mov dl, [esi]
    cmp dl, ' '
    je .skip
    cmp dl, 9
    je .skip
    jmp .sign
.skip:
    inc esi
    jmp .ws
.sign:
    cmp byte [esi], '-'
    jne .plus
    mov ecx, -1
    inc esi
    jmp .digits
.plus:
    cmp byte [esi], '+'
    jne .digits
    inc esi
.digits:
    movzx edx, byte [esi]
    cmp dl, '0'
    jb .done
    cmp dl, '9'
    ja .done
    imul eax, 10
    sub dl, '0'
    add eax, edx
    inc esi
    jmp .digits
.done:
    imul eax, ecx
    pop esi
    ret

; =============================================================================
; Heap Allocator (0x800000 .. 0xC00000)
; =============================================================================

; void *malloc(int size)
_malloc:
    mov ecx, [esp + 4]
    test ecx, ecx
    jle .null
    add ecx, 3
    and ecx, 0FFFFFFFCh        ; 4-byte align
    mov eax, [_libc_heap_ptr]
    lea edx, [eax + ecx + 8]
    cmp edx, [_libc_heap_end]
    ja .null
    mov [eax], ecx              ; block size
    mov dword [eax + 4], 0      ; in use
    mov [_libc_heap_ptr], edx
    add eax, 8
    ret
.null:
    xor eax, eax
    ret

; void *calloc(int count, int size)
_calloc:
    mov eax, [esp + 4]
    imul eax, [esp + 8]
    push eax
    call _malloc
    add esp, 4
    test eax, eax
    jz .done
    mov ecx, [esp + 4]
    imul ecx, [esp + 8]
    push ecx
    push 0
    push eax
    call _memset
    add esp, 12
.done:
    ret

; void free(void *ptr)
_free:
    mov eax, [esp + 4]
    test eax, eax
    jz .done
    mov dword [eax - 4], 1      ; mark freed
.done:
    xor eax, eax
    ret

; =============================================================================
; SpheraOS Kernel Syscalls (int 0x60)
; =============================================================================

; int readfile(const char *name, void *buf, int max_bytes)
_readfile:
    push ebx
    mov eax, 15
    mov ebx, [esp + 8]
    mov ecx, [esp + 12]
    mov edx, [esp + 16]
    int 60h
    pop ebx
    ret

; int writefile(const char *name, const void *buf, int len)
_writefile:
    push ebx
    mov eax, 16
    mov ebx, [esp + 8]
    mov ecx, [esp + 12]
    mov edx, [esp + 16]
    int 60h
    pop ebx
    ret

; void sleep(int ms)
_sleep:
    push ebx
    mov eax, 7
    mov ebx, [esp + 8]
    int 60h
    xor eax, eax
    pop ebx
    ret

; int chdir(const char *path)
_chdir:
    push ebx
    mov eax, 17
    mov ebx, [esp + 8]
    int 60h
    pop ebx
    ret

; int direntry(void *entry_buf, int idx)
_direntry:
    push ebx
    mov eax, 14
    mov ebx, [esp + 8]
    mov ecx, [esp + 12]
    int 60h
    pop ebx
    ret

; int shell(const char *cmd, char *out_buf, int max_bytes)
_shell:
    push ebx
    mov eax, 21
    mov ebx, [esp + 8]
    mov ecx, [esp + 12]
    mov edx, [esp + 16]
    int 60h
    pop ebx
    ret

; =============================================================================
; LIBC Data
; =============================================================================
_libc_ctx       dd 0
_libc_entry_esp dd 0
_libc_heap_ptr  dd 800000h
_libc_heap_end  dd 0C00000h
_libc_argc      dd 1
_libc_argv:     times 17 dd 0
_libc_prog_name db 'SPG', 0
_libc_cmdline:  times 64 db 0
_libc_null_str  db '(null)', 0
_libc_num_buf:  times 32 db 0
_libc_fmt_cnt   dd 0
_libc_pad_ch    db ' '
_libc_hex_a     db 'a'
