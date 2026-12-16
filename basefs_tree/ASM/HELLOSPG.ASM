use32
org 700000h
db 'SPG1'

        pushad
        mov     ebx, esi
        mov     esi, msg
        call    dword [ebx]
        popad
        ret

msg     db 'Hello from FASM on SpheraOS!', 10, 0