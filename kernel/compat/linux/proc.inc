; kernel/compat/linux/proc.inc — getpid / exit / uname / clock_gettime
lx_sys_getpid:
    mov eax, [sched_current]
    imul eax, TCB_SIZE
    mov eax, [sched_tasks + eax + TCB_PID]
    ret

lx_sys_exit:
    mov eax, [sched_current]
    imul eax, TCB_SIZE
    mov dword [sched_tasks + eax + TCB_STATE], TASK_ZOMBIE
    mov [sched_tasks + eax + TCB_EXIT_CODE], ebx
    xor eax, eax
    ret

lx_sys_uname:
    xor eax, eax
    ret

lx_sys_clock_gettime:
    xor eax, eax
    ret
