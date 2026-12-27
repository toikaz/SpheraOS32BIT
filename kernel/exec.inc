; SPDX-License-Identifier: Proprietary
; kernel/exec.inc - Sphera .sph program loader / executor

; =============================================================================
;  Sphera program loader / executor
; =============================================================================
sph_validate:
    pushad
    cmp dword [PROG_LOAD+PH_MAGIC], PH_MAGIC_VALUE
    jne .bad
    cmp word [PROG_LOAD+PH_VERSION], 1
    jne .bad
    cmp word [PROG_LOAD+PH_HDRSIZE], PH_SIZE
    jne .bad
    mov eax, [PROG_LOAD+PH_LOAD]
    cmp eax, PROG_LOAD
    je .load_high
    cmp eax, PROG_LOAD_LOW
    jne .bad
    mov [prog_load_base], eax
    mov edi, PROG_LOW_MAX
    jmp .load_checked
.load_high:
    mov [prog_load_base], eax
    mov edi, PROG_MAX
.load_checked:
    mov eax, [PROG_LOAD+PH_IMGSIZE]
    cmp eax, [prog_file_size]
    jne .bad
    cmp eax, PH_SIZE
    jb .bad
    mov edx, [PROG_LOAD+PH_MEMSIZE]
    cmp edx, eax
    jb .bad
    cmp edx, edi
    ja .bad
    mov eax, [PROG_LOAD+PH_ENTRY]
    cmp eax, PH_SIZE
    jb .bad
    cmp eax, [PROG_LOAD+PH_IMGSIZE]
    jae .bad
    test dword [PROG_LOAD+PH_FLAGS], 1
    jz .bad

    mov esi, PROG_LOAD
    mov ecx, [prog_file_size]
    xor ebx, ebx
    xor edx, edx
.csum:
    cmp edx, PH_CHKSUM
    jb .csum_add
    cmp edx, PH_CHKSUM+4
    jb .csum_skip
.csum_add:
    movzx eax, byte [esi+edx]
    add ebx, eax
.csum_skip:
    inc edx
    cmp edx, ecx
    jb .csum
    cmp ebx, [PROG_LOAD+PH_CHKSUM]
    jne .bad

    mov ebp, [prog_load_base]
    cmp ebp, PROG_LOAD_LOW
    jne .no_reloc
    cld
    mov esi, PROG_LOAD
    mov edi, PROG_LOAD_LOW
    mov ecx, [PROG_LOAD+PH_IMGSIZE]
    call memcpy
.no_reloc:
    mov eax, [ebp+PH_IMGSIZE]
    mov edx, [ebp+PH_MEMSIZE]
    sub edx, eax
    jz .csum_ok
    mov edi, ebp
    add edi, eax
    mov ecx, edx
    xor al, al
    call memset
.csum_ok:
    mov eax, [ebp+PH_ENTRY]
    add eax, ebp
    mov [prog_entry], eax
    mov eax, [ebp+PH_MEMSIZE]
    add eax, ebp
    add eax, PROG_STACK_SIZE
    and eax, 0xFFFFFFF0
    cmp ebp, PROG_LOAD_LOW
    jne .esp_ok
    cmp eax, 0x200000
    jbe .esp_ok
    mov eax, 0x200000
.esp_ok:
    mov [prog_exec_esp], eax
    popad
    mov eax, [prog_entry]
    clc
    ret
.bad:
    popad
    stc
    ret

prog_execute:
    mov [prog_kernel_esp], esp
    mov dword [prog_active], 1
    mov esp, [prog_exec_esp]
    push dword prog_return
    jmp dword [prog_entry]

prog_return:
    mov dword [prog_active], 0
    mov esp, [prog_kernel_esp]
    ret

