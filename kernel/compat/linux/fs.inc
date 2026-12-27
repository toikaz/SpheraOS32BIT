; kernel/compat/linux/fs.inc — open / read / write / close / lseek / getdents64
; TODO: wire fd table directly to fs/fat32/{read,write}.inc and console tty

lx_sys_open:
    mov eax, -2             ; -ENOENT (wire to FAT32 open)
    ret

lx_sys_close:
    xor eax, eax
    ret

lx_sys_read:
    xor eax, eax
    ret

lx_sys_write:
    ; EBX=fd (1=stdout, 2=stderr), ECX=buf, EDX=len
    cmp ebx, 1
    je .con
    cmp ebx, 2
    je .con
    mov eax, -9             ; -EBADF
    ret
.con:
    push ebx
    push ecx
    push edx
    mov esi, ecx
    mov ecx, edx
.loop:
    test ecx, ecx
    jz .done
    lodsb
    push ecx
    push esi
    call print_char
    pop esi
    pop ecx
    dec ecx
    jmp .loop
.done:
    pop eax                 ; return EDX (bytes written)
    pop ecx
    pop ebx
    ret

lx_sys_lseek:
    mov eax, -29            ; -ESPIPE
    ret

lx_sys_getdents64:
    xor eax, eax
    ret
