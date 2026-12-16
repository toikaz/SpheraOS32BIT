[BITS 32]
[ORG 0x100000]
%include "sdk.inc"

SPH_HEADER

sph_entry:
    SPH_CALL API_ARGC
    cmp eax, 2
    jb .usage

    ; Если передан 2-й аргумент (секунды), парсим его
    mov dword [timeout_sec], 0
    cmp eax, 3
    jb .no_timeout
    mov ebx, 2
    SPH_CALL API_ARGV
    mov esi, eax
    call parse_u32
    mov [timeout_sec], eax
.no_timeout:

    ; Читаем файл из argv[1]
    mov ebx, 1
    SPH_CALL API_ARGV
    mov ebx, eax
    mov ecx, bmp_buf
    mov edx, 70000
    SPH_CALL API_READFILE
    cmp eax, 54
    jl .err_read

    ; Проверка сигнатуры 'BM', 8 bpp, без сжатия (BI_RGB = 0)
    cmp word [bmp_buf], 0x4D42
    jne .err_fmt
    cmp word [bmp_buf + 0x1C], 8
    jne .err_fmt
    cmp dword [bmp_buf + 0x1E], 0
    jne .err_fmt

    ; Включаем режим 320x200x256
    mov ebx, 1
    SPH_CALL API_VIDEO

    ; Загружаем палитру (BGR0 -> 6-битный VGA DAC RGB)
    mov esi, bmp_buf + 14
    add esi, [bmp_buf + 0x0E]
    mov dx, 0x3C8
    xor al, al
    out dx, al
    mov dx, 0x3C9
    mov ecx, 256
.pal_loop:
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
    loop .pal_loop

    ; Размеры (до 320x200)
    mov eax, [bmp_buf + 0x12]
    mov [img_w], eax
    add eax, 3
    and eax, ~3
    mov [stride], eax

    mov eax, [bmp_buf + 0x16]
    mov [img_h], eax

    mov esi, bmp_buf
    add esi, [bmp_buf + 0x0A]

    mov ecx, [img_h]
    cmp ecx, 200
    jbe .h_ok
    mov ecx, 200
.h_ok:
    mov ebx, ecx
    dec ebx
.row_loop:
    mov edi, ebx
    imul edi, 320
    add edi, 0xA0000

    mov edx, [img_w]
    cmp edx, 320
    jbe .w_ok
    mov edx, 320
.w_ok:
    push esi
    push ecx
    mov ecx, edx
    rep movsb
    pop ecx
    pop esi

    add esi, [stride]
    dec ebx
    loop .row_loop

    ; Ожидание: по таймеру или до нажатия клавиши
    mov ecx, [timeout_sec]
    test ecx, ecx
    jz .wait_key

    imul ecx, 50                    ; 50 * 20 мс = 1 секунда
.wait_timer:
    SPH_CALL API_GETC_NB
    cmp eax, -1
    jne .exit_video                 ; досрочный выход по клавише
    mov ebx, 20
    SPH_CALL API_SLEEP
    dec ecx
    jnz .wait_timer
    jmp .exit_video

.wait_key:
    SPH_CALL API_GETC

.exit_video:
    xor ebx, ebx
    SPH_CALL API_VIDEO
    SPH_EXIT

.usage:
    mov ebx, msg_usage
    SPH_CALL API_PRINT
    SPH_EXIT
.err_read:
    mov ebx, msg_read
    SPH_CALL API_PRINT
    SPH_EXIT
.err_fmt:
    mov ebx, msg_fmt
    SPH_CALL API_PRINT
    SPH_EXIT

; ESI = строка -> EAX = число (останавливается на не-цифре)
parse_u32:
    xor eax, eax
.next:
    movzx edx, byte [esi]
    cmp dl, '0'
    jb .done
    cmp dl, '9'
    ja .done
    imul eax, 10
    sub dl, '0'
    add eax, edx
    inc esi
    jmp .next
.done:
    ret

msg_usage db "Usage: VIEW <file.bmp> [seconds]", 10, 0
msg_read  db "Error reading file", 10, 0
msg_fmt   db "Need uncompressed 8-bit BMP", 10, 0

align 4
sph_end:

section .bss
timeout_sec resd 1
img_w       resd 1
img_h       resd 1
stride      resd 1
bmp_buf     resb 70000
sph_mem_end: