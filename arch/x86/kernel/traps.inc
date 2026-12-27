; SPDX-License-Identifier: Proprietary
; arch/x86/kernel/traps.inc - IDT setup & CPU exception reporting

; =============================================================================
;  IDT + CPU exception reporting
; =============================================================================
%macro ISR_NOERR 1
isr%1:
    push dword 0
    push dword %1
    jmp isr_common
%endmacro

%macro ISR_ERR 1
isr%1:
    push dword %1
    jmp isr_common
%endmacro

ISR_NOERR 0
ISR_NOERR 1
ISR_NOERR 2
ISR_NOERR 3
ISR_NOERR 4
ISR_NOERR 5
ISR_NOERR 6
ISR_NOERR 7
ISR_ERR   8
ISR_NOERR 9
ISR_ERR   10
ISR_ERR   11
ISR_ERR   12
ISR_ERR   13
ISR_ERR   14
ISR_NOERR 15
ISR_NOERR 16
ISR_ERR   17
ISR_NOERR 18
ISR_NOERR 19
ISR_NOERR 20
ISR_ERR   21
ISR_NOERR 22
ISR_NOERR 23
ISR_NOERR 24
ISR_NOERR 25
ISR_NOERR 26
ISR_NOERR 27
ISR_NOERR 28
ISR_ERR   29
ISR_ERR   30
ISR_NOERR 31

isr_common:
    pushad
    mov ax, 0x10
    mov ds, ax
    mov es, ax
    mov fs, ax
    mov gs, ax
    call vga_leave_graphics
    cli
    mov esi, msg_exception
    call print_string
    mov eax, [esp+32]
    call print_u32
    mov esi, msg_exc_err
    call print_string
    mov eax, [esp+36]
    call print_u32
    mov esi, msg_exc_eip
    call print_string
    mov eax, [esp+40]
    call print_hex32
    call print_nl
    cli
.h:
    hlt
    jmp .h

dummy_iret:
    iret

set_idt_gate:
    push eax
    mov [edi], ax
    mov word [edi+2], 0x08
    mov byte [edi+4], 0
    mov byte [edi+5], 0x8E
    shr eax, 16
    mov [edi+6], ax
    pop eax
    ret

idt_init:
    push eax
    push ecx
    push esi
    push edi
    mov edi, idt_table
    mov ecx, 256
    mov eax, dummy_iret
.fill:
    call set_idt_gate
    add edi, 8
    loop .fill

    mov edi, idt_table
    mov esi, isr_table
    mov ecx, 32
.loop:
    mov eax, [esi]
    call set_idt_gate
    add edi, 8
    add esi, 4
    loop .loop

    mov eax, api_handler
    mov edi, idt_table + 0x60*8
    call set_idt_gate

    lidt [idt_desc]
    pop edi
    pop esi
    pop ecx
    pop eax
    ret

