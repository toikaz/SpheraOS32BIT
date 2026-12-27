; SPDX-License-Identifier: Proprietary
; shell/sp_script/cond.inc - SP condition evaluator

; -----------------------------------------------------------------------------
;  Condition evaluator
; -----------------------------------------------------------------------------
; ESI=condition -> EAX=1 true / 0 false
sp_eval_cond:
    push ebx
    push ecx
    push edx
    push esi
    push edi
.lead:
    mov al, [esi]
    cmp al, ' '
    je .lead_one
    cmp al, 9
    je .lead_one
    jmp .check_not
.lead_one:
    inc esi
    jmp .lead
.check_not:
    cmp byte [esi], '!'
    jne .parse
    cmp byte [esi + 1], '='
    je .parse
    inc esi
    call sp_eval_cond
    xor eax, 1
    jmp .out

.parse:
    mov edi, sp_cw1
    mov ecx, 255
    call sp_take_arg
    cmp byte [sp_cw1], 0
    je .false
    mov esi, eax
    call sp_skip_ws
    jc .one_word

    mov edi, sp_cw2
    mov ecx, 255
    call sp_take_arg
    mov esi, eax
    call sp_skip_ws
    jc .two_words

    mov edi, sp_cw3
    mov ecx, 255
    call sp_take_arg
    jmp .compare

.one_word:
    mov esi, sp_cw1
    mov edi, str_sp_exists
    call stricmp
    test eax, eax
    jnz .false
    mov esi, sp_cw1
    mov edi, str_sp_isdir
    call stricmp
    test eax, eax
    jnz .false
    mov esi, sp_cw1
    mov edi, str_sp_isfile
    call stricmp
    test eax, eax
    jnz .false
    mov esi, sp_cw1
    mov edi, str_sp_empty
    call stricmp
    test eax, eax
    jnz .false
    mov esi, sp_cw1
    mov edi, str_sp_not
    call stricmp
    test eax, eax
    jnz .false
    jmp .truth

.two_words:
    mov esi, sp_cw1
    mov edi, str_sp_not
    call stricmp
    test eax, eax
    jnz .two_not
    mov esi, sp_cw1
    mov edi, str_sp_exists
    call stricmp
    test eax, eax
    jnz .two_exists
    mov esi, sp_cw1
    mov edi, str_sp_isdir
    call stricmp
    test eax, eax
    jnz .two_isdir
    mov esi, sp_cw1
    mov edi, str_sp_isfile
    call stricmp
    test eax, eax
    jnz .two_isfile
    mov esi, sp_cw1
    mov edi, str_sp_empty
    call stricmp
    test eax, eax
    jnz .two_empty
    jmp .false

.two_not:
    mov esi, sp_cw2
    call sp_truth
    xor eax, 1
    jmp .out

.two_exists:
    xor eax, eax
    jmp .fs_two
.two_isdir:
    mov eax, 2
    jmp .fs_two
.two_isfile:
    mov eax, 1
    jmp .fs_two
.two_empty:
    mov eax, 3
.fs_two:
    mov esi, sp_cw2
    call sp_fs_test
    jmp .out

.compare:
    ; identify operator in sp_cw2 -> sp_cmpres 0..5
    mov esi, sp_cw2
    mov edi, str_sp_eq
    call stricmp
    test eax, eax
    jnz .op_eq
    mov esi, sp_cw2
    mov edi, str_sp_assign
    call stricmp
    test eax, eax
    jnz .op_eq
    mov esi, sp_cw2
    mov edi, str_sp_ne
    call stricmp
    test eax, eax
    jnz .op_ne
    mov esi, sp_cw2
    mov edi, str_sp_lt
    call stricmp
    test eax, eax
    jnz .op_lt
    mov esi, sp_cw2
    mov edi, str_sp_gt
    call stricmp
    test eax, eax
    jnz .op_gt
    mov esi, sp_cw2
    mov edi, str_sp_le
    call stricmp
    test eax, eax
    jnz .op_le
    mov esi, sp_cw2
    mov edi, str_sp_ge
    call stricmp
    test eax, eax
    jnz .op_ge
    jmp .false
.op_eq:
    mov eax, 0
    jmp .have_op
.op_ne:
    mov eax, 1
    jmp .have_op
.op_lt:
    mov eax, 2
    jmp .have_op
.op_gt:
    mov eax, 3
    jmp .have_op
.op_le:
    mov eax, 4
    jmp .have_op
.op_ge:
    mov eax, 5
.have_op:
    mov [sp_cmpres], eax

    mov esi, sp_cw1
    call sp_parse_int
    test edx, edx
    jz .str_cmp
    mov [sp_num1], eax
    mov esi, sp_cw3
    call sp_parse_int
    test edx, edx
    jz .str_cmp
    mov ecx, [sp_num1]
    cmp ecx, eax
    jl .num_less
    jg .num_greater
    xor eax, eax
    jmp .have_cmp
.num_less:
    mov eax, -1
    jmp .have_cmp
.num_greater:
    mov eax, 1
    jmp .have_cmp
.str_cmp:
    mov esi, sp_cw1
    mov edi, sp_cw3
    call sp_str_cmp
.have_cmp:
    mov edx, [sp_cmpres]
    test edx, edx
    jz .want_eq
    cmp edx, 1
    je .want_ne
    cmp edx, 2
    je .want_lt
    cmp edx, 3
    je .want_gt
    cmp edx, 4
    je .want_le
    cmp eax, 0
    jl .false
    jmp .true
.want_eq:
    test eax, eax
    jz .true
    jmp .false
.want_ne:
    test eax, eax
    jnz .true
    jmp .false
.want_lt:
    cmp eax, -1
    je .true
    jmp .false
.want_gt:
    cmp eax, 1
    je .true
    jmp .false
.want_le:
    cmp eax, 1
    jne .true
    jmp .false

.truth:
    mov esi, sp_cw1
    call sp_truth
    test eax, eax
    jz .false
.true:
    mov eax, 1
    jmp .out
.false:
    xor eax, eax
.out:
    pop edi
    pop esi
    pop edx
    pop ecx
    pop ebx
    ret

