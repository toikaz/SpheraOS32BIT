; kernel/compat/linux/mm.inc — brk / mmap2 / munmap
LX_BRK_BASE equ 0x20800000
LX_MMAP_BASE equ 0x1C000000

lx_brk_cur:  dd LX_BRK_BASE
lx_mmap_cur: dd LX_MMAP_BASE

lx_sys_brk:
    test ebx, ebx
    jz .ret_cur
    cmp ebx, LX_BRK_BASE
    jb .ret_cur
    mov [lx_brk_cur], ebx
.ret_cur:
    mov eax, [lx_brk_cur]
    ret

lx_sys_mmap2:
    ; ECX = length
    mov eax, [lx_mmap_cur]
    add ecx, 4095
    and ecx, ~4095
    add [lx_mmap_cur], ecx
    ret

lx_sys_munmap:
    xor eax, eax
    ret
