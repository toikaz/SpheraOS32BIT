; =============================================================================
; kernel/sched/task.inc — Preemptive Multitasking Scaffold (SpheraOS v2)
; =============================================================================

MAX_TASKS       equ 16

TASK_FREE       equ 0
TASK_READY      equ 1
TASK_RUNNING    equ 2
TASK_BLOCKED    equ 3
TASK_ZOMBIE     equ 4

; Task Control Block (TCB) offsets
TCB_PID         equ 0           ; dd
TCB_STATE       equ 4           ; dd
TCB_ESP         equ 8           ; dd (saved kernel/task stack pointer)
TCB_EIP         equ 12          ; dd
TCB_CR3         equ 16          ; dd (future paging / per-process addr space)
TCB_PPID        equ 20          ; dd
TCB_EXIT_CODE   equ 24          ; dd
TCB_NAME        equ 28          ; db 16 dup(0)
TCB_SIZE        equ 48

; sched_init() — mark slot 0 as PID 1 (kernel/init)
sched_init:
    pushad
    mov edi, sched_tasks
    mov ecx, (MAX_TASKS * TCB_SIZE) / 4
    xor eax, eax
    rep stosd
    mov dword [sched_tasks + TCB_PID], 1
    mov dword [sched_tasks + TCB_STATE], TASK_RUNNING
    mov dword [sched_current], 0
    mov dword [sched_next_pid], 2
    popad
    ret

; sched_pick_next() -> EAX = next READY slot index (or current if none)
sched_pick_next:
    push ebx
    push ecx
    mov ebx, [sched_current]
    mov ecx, MAX_TASKS
.scan:
    inc ebx
    cmp ebx, MAX_TASKS
    jb .ok
    xor ebx, ebx
.ok:
    mov eax, ebx
    imul eax, TCB_SIZE
    cmp dword [sched_tasks + eax + TCB_STATE], TASK_READY
    je .found
    loop .scan
    mov eax, [sched_current]
    jmp .done
.found:
    mov eax, ebx
.done:
    pop ecx
    pop ebx
    ret

sched_current:  dd 0
sched_next_pid: dd 2
sched_tasks:    times (MAX_TASKS * TCB_SIZE) db 0
