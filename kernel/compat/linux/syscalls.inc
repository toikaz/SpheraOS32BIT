; =============================================================================
; kernel/compat/linux/syscalls.inc — Modular Linux i386 (int 0x80) Dispatcher
; Split into: mm.inc, fs.inc, proc.inc
; =============================================================================

LX_SYS_EXIT         equ 1
LX_SYS_READ         equ 3
LX_SYS_WRITE        equ 4
LX_SYS_OPEN         equ 5
LX_SYS_CLOSE        equ 6
LX_SYS_LSEEK        equ 19
LX_SYS_GETPID       equ 20
LX_SYS_BRK          equ 45
LX_SYS_MMAP2        equ 192
LX_SYS_MUNMAP       equ 91
LX_SYS_UNAME        equ 122
LX_SYS_GETDENTS64   equ 220
LX_SYS_EXIT_GROUP   equ 252
LX_SYS_CLOCK_GETTIME equ 265

%include "kernel/compat/linux/mm.inc"
%include "kernel/compat/linux/fs.inc"
%include "kernel/compat/linux/proc.inc"

; linux_syscall_dispatch: EAX=nr, EBX/ECX/EDX/ESI/EDI=args -> EAX=ret
linux_syscall_dispatch:
    cmp eax, LX_SYS_EXIT
    je lx_sys_exit
    cmp eax, LX_SYS_EXIT_GROUP
    je lx_sys_exit
    cmp eax, LX_SYS_READ
    je lx_sys_read
    cmp eax, LX_SYS_WRITE
    je lx_sys_write
    cmp eax, LX_SYS_OPEN
    je lx_sys_open
    cmp eax, LX_SYS_CLOSE
    je lx_sys_close
    cmp eax, LX_SYS_LSEEK
    je lx_sys_lseek
    cmp eax, LX_SYS_GETPID
    je lx_sys_getpid
    cmp eax, LX_SYS_BRK
    je lx_sys_brk
    cmp eax, LX_SYS_MMAP2
    je lx_sys_mmap2
    cmp eax, LX_SYS_MUNMAP
    je lx_sys_munmap
    cmp eax, LX_SYS_UNAME
    je lx_sys_uname
    cmp eax, LX_SYS_GETDENTS64
    je lx_sys_getdents64
    cmp eax, LX_SYS_CLOCK_GETTIME
    je lx_sys_clock_gettime
    mov eax, -38            ; -ENOSYS
    ret
