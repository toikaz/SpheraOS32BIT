; SPDX-License-Identifier: Proprietary
; security/perms.inc - Permission checks

; -----------------------------------------------------------------------------
;  Permissions
; -----------------------------------------------------------------------------
perm_path_denied:                   ; ESI=path -> CF=1 denied
    pushad
    cmp dword [cur_is_admin], 0
    jne .allow
    mov edi, esi
.scan:
    mov al, [edi]
    test al, al
    jz .globs
    cmp edi, esi
    je .component
    mov al, [edi-1]
    cmp al, '/'
    je .component
    cmp al, 92
    je .component
    inc edi
    jmp .scan
.component:
    mov al, [edi]
    or al, 32
    cmp al, 's'
    jne .advance
    mov al, [edi+1]
    or al, 32
    cmp al, 'y'
    jne .advance
    mov al, [edi+2]
    or al, 32
    cmp al, 's'
    jne .advance
    mov al, [edi+3]
    test al, al
    jz .deny
    cmp al, '/'
    je .deny
    cmp al, 92
    je .deny
.advance:
    inc edi
    jmp .scan
.globs:
    mov edi, cur_hide_globs
    cmp byte [edi], 0
    je .allow
    call glob_list_match
    test eax, eax
    jnz .deny
.allow:
    popad
    clc
    ret
.deny:
    popad
    stc
    ret

perm_name_denied:                   ; ESI=name -> CF=1 denied
    pushad
    cmp dword [cur_is_admin], 0
    jne .allow
    mov edi, sys_name_str
    call stricmp
    test eax, eax
    jz .globs
    jmp .deny
.globs:
    mov edi, cur_hide_globs
    cmp byte [edi], 0
    je .allow
    call glob_list_match
    test eax, eax
    jnz .deny
.allow:
    popad
    clc
    ret
.deny:
    popad
    stc
    ret

perm_build_name83:                  ; ESI=11-byte entry, EDI=output
    push eax
    push ecx
    push edx
    push esi
    push edi
    mov edx, 8
.trim:
    test edx, edx
    jz .base
    cmp byte [esi + edx - 1], ' '
    jne .base
    dec edx
    jmp .trim
.base:
    xor ecx, ecx
.base_loop:
    cmp ecx, edx
    jae .ext
    mov al, [esi + ecx]
    mov [edi], al
    inc edi
    inc ecx
    jmp .base_loop
.ext:
    cmp byte [esi+8], ' '
    je .done
    mov byte [edi], '.'
    inc edi
    xor ecx, ecx
.ext_loop:
    cmp ecx, 3
    jae .done
    mov al, [esi + 8 + ecx]
    cmp al, ' '
    je .done
    mov [edi], al
    inc edi
    inc ecx
    jmp .ext_loop
.done:
    mov byte [edi], 0
    pop edi
    pop esi
    pop edx
    pop ecx
    pop eax
    ret

perm_entry_hidden:                  ; EAX=dir cluster, ESI=entry -> EAX=1 hidden
    push ebx
    push esi
    push edi
    cmp dword [cur_is_admin], 0
    jne .visible
    cmp eax, [sys_dir_cluster]
    je .hidden
    mov edi, perm_name_buf
    call perm_build_name83
    mov esi, perm_name_buf
    mov edi, sys_name_str
    call stricmp
    test eax, eax
    jz .globs
    jmp .hidden
.globs:
    mov edi, cur_hide_globs
    cmp byte [edi], 0
    je .visible
    mov esi, perm_name_buf
    call glob_list_match
    test eax, eax
    jnz .hidden
.visible:
    xor eax, eax
    jmp .out
.hidden:
    mov eax, 1
.out:
    pop edi
    pop esi
    pop ebx
    ret

