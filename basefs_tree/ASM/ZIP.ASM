; =============================================================================
; ZIP.ASM - ZIP / Deflate (RFC 1951) archiver for SpheraOS/32 (.SPG)
; Written in FASM syntax (compiles on host FASM or inside SpheraOS FASM.SPG)
; Build:
;   run fasm.spg zip.asm zip.spg
; Usage:
;   run zip.spg out.zip file1 [file2 ...]  - create ZIP archive (Deflate/Store)
;   run zip.spg -l archive.zip              - list archive contents
; =============================================================================

        format  binary as 'SPG'
        use32
        org     700000h

        db      'SPG1'

SPG_PUTS        equ 0
SPG_PUTC        equ 4
SPG_GET_ARGS    equ 12

API_TIME        equ 12
API_DATE        equ 13
API_READFILE    equ 15
API_WRITEFILE   equ 16

IN_BUF          equ 800000h             ; 512 KB input file buffer
IN_MAX          equ 80000h
DEF_BUF         equ 880000h             ; 512 KB compressed temp buffer
DEF_MAX         equ 80100h
ZIP_BUF         equ 900000h             ; 1 MB output ZIP buffer
ZIP_MAX         equ 100000h
LZ_HEAD         equ 0A00000h            ; 64 KB hash table (16384 * dd)
HT_SIZE         equ 16384
HT_MASK         equ (HT_SIZE - 1)
MAX_ENTRIES     equ 32
ENT_SIZE        equ 84                  ; 64 name + 5 dwords (crc,comp,uncomp,off,meth)

; =============================================================================
; Entry Point
; =============================================================================
start:
        pushad
        mov     ebx, esi

        ; Zero BSS
        mov     edi, bss_start
        mov     ecx, bss_end - bss_start
        xor     eax, eax
        rep     stosb

        mov     [spg_ctx], ebx

        ; Get command-line arguments from gui.asm
        mov     eax, [spg_ctx]
        call    dword [eax + SPG_GET_ARGS]
        mov     esi, eax

        ; Copy args into arg_buf and tokenize into argv[0..31]
        mov     edi, arg_buf
        mov     ecx, 127
.cp_arg:
        lodsb
        test    al, al
        jz      .cp_done
        stosb
        dec     ecx
        jnz     .cp_arg
.cp_done:
        mov     byte [edi], 0

        mov     esi, arg_buf
        xor     ecx, ecx                ; argc = 0
.tok_loop:
        cmp     ecx, 30
        jae     .tok_done
.skip_ws:
        mov     al, [esi]
        test    al, al
        jz      .tok_done
        cmp     al, ' '
        je      .ws_next
        cmp     al, 9
        je      .ws_next
        jmp     .got_tok
.ws_next:
        inc     esi
        jmp     .skip_ws
.got_tok:
        cmp     al, '"'
        je      .quoted
        mov     [argv + ecx*4], esi
        inc     ecx
.scan_tok:
        mov     al, [esi]
        test    al, al
        jz      .tok_done
        cmp     al, ' '
        je      .end_tok
        cmp     al, 9
        je      .end_tok
        inc     esi
        jmp     .scan_tok
.end_tok:
        mov     byte [esi], 0
        inc     esi
        jmp     .tok_loop

.quoted:
        inc     esi
        mov     [argv + ecx*4], esi
        inc     ecx
.scan_q:
        mov     al, [esi]
        test    al, al
        jz      .tok_done
        cmp     al, '"'
        je      .end_q
        inc     esi
        jmp     .scan_q
.end_q:
        mov     byte [esi], 0
        inc     esi
        jmp     .tok_loop

.tok_done:
        mov     [argc], ecx
        cmp     ecx, 2
        jb      .usage

        ; Check if argv[0] == "-l"
        mov     esi, [argv]
        cmp     byte [esi], '-'
        jne     .do_create
        mov     al, [esi + 1]
        or      al, 20h
        cmp     al, 'l'
        jne     .do_create
        cmp     byte [esi + 2], 0
        jne     .do_create
        call    list_zip
        jmp     .exit

.usage:
        mov     esi, str_usage
        call    print_str
        jmp     .exit

; =============================================================================
; Create ZIP archive: argv[0] = out.zip, argv[1..argc-1] = files
; =============================================================================
.do_create:
        call    get_dos_datetime
        mov     dword [zpos], 0
        mov     dword [n_ent], 0
        mov     dword [arg_idx], 1

.file_loop:
        mov     eax, [arg_idx]
        cmp     eax, [argc]
        jae     .files_done
        cmp     dword [n_ent], MAX_ENTRIES
        jae     .files_done

        mov     esi, [argv + eax*4]
        mov     [cur_fname], esi

        ; Read input file
        mov     eax, API_READFILE
        mov     ebx, esi
        mov     ecx, IN_BUF
        mov     edx, IN_MAX
        int     60h
        test    eax, eax
        jns     .read_ok

        mov     esi, str_skip
        call    print_str
        mov     esi, [cur_fname]
        call    print_str
        mov     esi, str_nl
        call    print_str
        jmp     .next_file

.read_ok:
        mov     [cur_fsz], eax

        ; CRC-32
        mov     esi, IN_BUF
        mov     ecx, eax
        call    crc32_calc
        mov     [cur_crc], eax

        ; Compress with Deflate (Fixed Huffman)
        mov     eax, [cur_fsz]
        test    eax, eax
        jz      .use_store

        call    deflate_fixed
        mov     [cur_csz], eax
        cmp     eax, [cur_fsz]
        jae     .use_store

        mov     word [cur_meth], 8
        mov     dword [cur_payload], DEF_BUF
        jmp     .emit_entry

.use_store:
        mov     word [cur_meth], 0
        mov     eax, [cur_fsz]
        mov     [cur_csz], eax
        mov     dword [cur_payload], IN_BUF

.emit_entry:
        ; Filename length (capped at 63)
        mov     esi, [cur_fname]
        call    str_len
        cmp     eax, 63
        jbe     .nlen_ok
        mov     eax, 63
.nlen_ok:
        mov     [cur_nlen], eax

        ; Check ZIP_BUF capacity
        mov     ebx, [zpos]
        add     ebx, 30
        add     ebx, eax
        add     ebx, [cur_csz]
        add     ebx, 65536
        cmp     ebx, ZIP_MAX
        jbe     .cap_ok
        mov     esi, str_full
        call    print_str
        jmp     .files_done

.cap_ok:
        ; Save entry metadata in entries[n_ent]
        mov     eax, [n_ent]
        imul    eax, ENT_SIZE
        lea     edi, [entries + eax]
        push    edi
        mov     esi, [cur_fname]
        mov     ecx, [cur_nlen]
        rep     movsb
        mov     byte [edi], 0
        pop     edi

        mov     eax, [cur_crc]
        mov     [edi + 64], eax
        mov     eax, [cur_csz]
        mov     [edi + 68], eax
        mov     eax, [cur_fsz]
        mov     [edi + 72], eax
        mov     eax, [zpos]
        mov     [edi + 76], eax
        movzx   eax, word [cur_meth]
        mov     [edi + 80], eax
        inc     dword [n_ent]

        ; Write Local File Header (30 bytes + filename)
        mov     edi, ZIP_BUF
        add     edi, [zpos]
        mov     dword [edi + 0], 04034B50h
        mov     word [edi + 4], 20
        mov     word [edi + 6], 0
        mov     ax, [cur_meth]
        mov     word [edi + 8], ax
        mov     ax, [dos_time]
        mov     word [edi + 10], ax
        mov     ax, [dos_date]
        mov     word [edi + 12], ax
        mov     eax, [cur_crc]
        mov     dword [edi + 14], eax
        mov     eax, [cur_csz]
        mov     dword [edi + 18], eax
        mov     eax, [cur_fsz]
        mov     dword [edi + 22], eax
        mov     eax, [cur_nlen]
        mov     word [edi + 26], ax
        mov     word [edi + 28], 0
        add     edi, 30

        mov     esi, [cur_fname]
        mov     ecx, [cur_nlen]
        rep     movsb

        ; Copy payload
        mov     esi, [cur_payload]
        mov     ecx, [cur_csz]
        rep     movsb

        sub     edi, ZIP_BUF
        mov     [zpos], edi

        ; Print status
        mov     esi, str_adding
        call    print_str
        mov     esi, [cur_fname]
        call    print_str
        cmp     word [cur_meth], 8
        je      .msg_def
        mov     esi, str_stored
        call    print_str
        jmp     .next_file
.msg_def:
        mov     esi, str_deflated
        call    print_str

.next_file:
        inc     dword [arg_idx]
        jmp     .file_loop

.files_done:
        cmp     dword [n_ent], 0
        jne     .write_cd
        mov     esi, str_nofiles
        call    print_str
        jmp     .exit

.write_cd:
        mov     eax, [zpos]
        mov     [cd_off], eax
        xor     ebx, ebx                ; entry index
.cd_loop:
        cmp     ebx, [n_ent]
        jae     .cd_done

        mov     eax, ebx
        imul    eax, ENT_SIZE
        lea     esi, [entries + eax]
        push    esi
        call    str_len
        mov     [cur_nlen], eax
        pop     esi

        mov     edi, ZIP_BUF
        add     edi, [zpos]
        mov     dword [edi + 0], 02014B50h
        mov     word [edi + 4], 20
        mov     word [edi + 6], 20
        mov     word [edi + 8], 0
        mov     eax, [esi + 80]
        mov     word [edi + 10], ax
        mov     ax, [dos_time]
        mov     word [edi + 12], ax
        mov     ax, [dos_date]
        mov     word [edi + 14], ax
        mov     eax, [esi + 64]
        mov     dword [edi + 16], eax
        mov     eax, [esi + 68]
        mov     dword [edi + 20], eax
        mov     eax, [esi + 72]
        mov     dword [edi + 24], eax
        mov     eax, [cur_nlen]
        mov     word [edi + 28], ax
        mov     word [edi + 30], 0
        mov     word [edi + 32], 0
        mov     word [edi + 34], 0
        mov     word [edi + 36], 0
        mov     dword [edi + 38], 0
        mov     eax, [esi + 76]
        mov     dword [edi + 42], eax
        add     edi, 46

        mov     ecx, [cur_nlen]
        rep     movsb

        sub     edi, ZIP_BUF
        mov     [zpos], edi
        inc     ebx
        jmp     .cd_loop

.cd_done:
        mov     eax, [zpos]
        sub     eax, [cd_off]
        mov     [cd_sz], eax

        ; End of Central Directory (22 bytes)
        mov     edi, ZIP_BUF
        add     edi, [zpos]
        mov     dword [edi + 0], 06054B50h
        mov     word [edi + 4], 0
        mov     word [edi + 6], 0
        mov     eax, [n_ent]
        mov     word [edi + 8], ax
        mov     word [edi + 10], ax
        mov     eax, [cd_sz]
        mov     dword [edi + 12], eax
        mov     eax, [cd_off]
        mov     dword [edi + 16], eax
        mov     word [edi + 20], 0
        add     dword [zpos], 22

        ; Write output ZIP file
        mov     eax, API_WRITEFILE
        mov     ebx, [argv]
        mov     ecx, ZIP_BUF
        mov     edx, [zpos]
        int     60h
        test    eax, eax
        jns     .wr_ok
        mov     esi, str_err_wr
        call    print_str
        jmp     .exit

.wr_ok:
        mov     esi, str_created
        call    print_str
        mov     esi, [argv]
        call    print_str
        mov     esi, str_lparen
        call    print_str
        mov     eax, [zpos]
        call    print_uint
        mov     esi, str_bytes
        call    print_str

.exit:
        popad
        ret

; =============================================================================
; List ZIP archive: argv[1] = archive.zip
; =============================================================================
list_zip:
        mov     eax, API_READFILE
        mov     ebx, [argv + 4]
        mov     ecx, ZIP_BUF
        mov     edx, ZIP_MAX
        int     60h
        cmp     eax, 22
        jge     .rd_ok
        mov     esi, str_err_rd
        call    print_str
        ret
.rd_ok:
        mov     [zpos], eax
        ; Scan backwards for EOCD (0x06054B50)
        mov     ecx, eax
        sub     ecx, 22
.eocd_scan:
        cmp     dword [ZIP_BUF + ecx], 06054B50h
        je      .found_eocd
        dec     ecx
        jns     .eocd_scan
        mov     esi, str_bad_zip
        call    print_str
        ret

.found_eocd:
        movzx   eax, word [ZIP_BUF + ecx + 10]
        mov     [n_ent], eax
        mov     eax, [ZIP_BUF + ecx + 16]
        mov     [cd_off], eax

        mov     esi, str_arch
        call    print_str
        mov     esi, [argv + 4]
        call    print_str
        mov     esi, str_nl
        call    print_str

        mov     esi, [cd_off]
        xor     ebx, ebx
.ls_loop:
        cmp     ebx, [n_ent]
        jae     .ls_done
        lea     eax, [esi + 46]
        cmp     eax, [zpos]
        ja      .ls_done
        cmp     dword [ZIP_BUF + esi], 02014B50h
        jne     .ls_done

        movzx   eax, word [ZIP_BUF + esi + 10]
        mov     [cur_meth], ax
        mov     eax, [ZIP_BUF + esi + 20]
        mov     [cur_csz], eax
        mov     eax, [ZIP_BUF + esi + 24]
        mov     [cur_fsz], eax
        movzx   ecx, word [ZIP_BUF + esi + 28]  ; nlen
        movzx   edx, word [ZIP_BUF + esi + 30]  ; elen
        movzx   eax, word [ZIP_BUF + esi + 32]  ; clen
        add     edx, eax                        ; extra + comment

        push    ecx
        push    edx
        push    esi

        mov     edi, tmp_name
        cmp     ecx, 63
        jbe     .cn_ok
        mov     ecx, 63
.cn_ok:
        lea     esi, [ZIP_BUF + esi + 46]
        rep     movsb
        mov     byte [edi], 0

        mov     esi, str_sp2
        call    print_str
        mov     esi, tmp_name
        call    print_str
        mov     esi, str_sp2
        call    print_str
        mov     eax, [cur_fsz]
        call    print_uint
        mov     esi, str_arrow
        call    print_str
        mov     eax, [cur_csz]
        call    print_uint
        cmp     word [cur_meth], 8
        je      .ls_def
        mov     esi, str_st_tag
        call    print_str
        jmp     .ls_next
.ls_def:
        mov     esi, str_df_tag
        call    print_str
.ls_next:
        pop     esi
        pop     edx
        pop     ecx
        add     esi, 46
        add     esi, ecx
        add     esi, edx
        inc     ebx
        jmp     .ls_loop
.ls_done:
        ret

; =============================================================================
; Deflate Compressor (RFC 1951 Fixed Huffman + LZ77)
; Input: IN_BUF, [cur_fsz] -> Output: DEF_BUF, returns EAX = compressed size
; =============================================================================
deflate_fixed:
        ; Init hash table to -1
        mov     edi, LZ_HEAD
        mov     ecx, HT_SIZE
        mov     eax, -1
        rep     stosd

        mov     dword [bs_acc], 0
        mov     dword [bs_bits], 0
        mov     dword [bs_len], 0

        ; BFINAL=1 (1 bit), BTYPE=01 (2 bits)
        mov     eax, 1
        mov     ecx, 1
        call    bs_put
        mov     eax, 1
        mov     ecx, 2
        call    bs_put

        xor     esi, esi                ; pos = 0
.lz_loop:
        cmp     esi, [cur_fsz]
        jae     .lz_end

        ; Check if at least 3 bytes remain
        lea     eax, [esi + 2]
        cmp     eax, [cur_fsz]
        jae     .emit_literal

        ; Hash 3 bytes at IN_BUF[esi..esi+2]
        movzx   eax, byte [IN_BUF + esi]
        shl     eax, 10
        movzx   ebx, byte [IN_BUF + esi + 1]
        shl     ebx, 5
        xor     eax, ebx
        movzx   ebx, byte [IN_BUF + esi + 2]
        xor     eax, ebx
        and     eax, HT_MASK

        mov     ebp, [LZ_HEAD + eax*4]  ; prev = lz_head[h]
        mov     [LZ_HEAD + eax*4], esi  ; lz_head[h] = pos

        test    ebp, ebp
        js      .emit_literal

        mov     edx, esi
        sub     edx, ebp                ; dist = pos - prev
        jle     .emit_literal
        cmp     edx, 32768
        ja      .emit_literal

        ; Measure match length up to min(258, cur_fsz - pos)
        mov     ecx, [cur_fsz]
        sub     ecx, esi
        cmp     ecx, 258
        jbe     .maxl_ok
        mov     ecx, 258
.maxl_ok:
        xor     edi, edi                ; ml = 0
.cmp_loop:
        cmp     edi, ecx
        jae     .cmp_done
        mov     al, [IN_BUF + ebp + edi]
        cmp     al, [IN_BUF + esi + edi]
        jne     .cmp_done
        inc     edi
        jmp     .cmp_loop
.cmp_done:
        cmp     edi, 3
        jb      .emit_literal

        ; Emit match (len = edi, dist = edx)
        push    esi
        push    edi
        mov     eax, edi
        mov     ebx, edx
        call    emit_match
        pop     edi
        pop     esi

        ; Update hash for skipped positions 1..ml-1
        mov     ecx, 1
.upd_hash:
        cmp     ecx, edi
        jae     .upd_done
        lea     eax, [esi + ecx + 2]
        cmp     eax, [cur_fsz]
        jae     .upd_done
        lea     edx, [esi + ecx]
        movzx   eax, byte [IN_BUF + edx]
        shl     eax, 10
        movzx   ebx, byte [IN_BUF + edx + 1]
        shl     ebx, 5
        xor     eax, ebx
        movzx   ebx, byte [IN_BUF + edx + 2]
        xor     eax, ebx
        and     eax, HT_MASK
        mov     [LZ_HEAD + eax*4], edx
        inc     ecx
        jmp     .upd_hash
.upd_done:
        add     esi, edi
        jmp     .lz_loop

.emit_literal:
        movzx   eax, byte [IN_BUF + esi]
        push    esi
        call    emit_lit
        pop     esi
        inc     esi
        jmp     .lz_loop

.lz_end:
        mov     eax, 256                ; End of block
        call    emit_lit
        call    bs_flush
        mov     eax, [bs_len]
        ret

; EAX = literal/length symbol (0..285)
emit_lit:
        cmp     eax, 143
        ja      .l144
        add     eax, 30h
        mov     ecx, 8
        jmp     .send
.l144:
        cmp     eax, 255
        ja      .l256
        sub     eax, 144
        add     eax, 190h
        mov     ecx, 9
        jmp     .send
.l256:
        cmp     eax, 256
        jne     .l257
        xor     eax, eax
        mov     ecx, 7
        jmp     bs_put
.l257:
        cmp     eax, 279
        ja      .l280
        sub     eax, 256
        mov     ecx, 7
        jmp     .send
.l280:
        sub     eax, 280
        add     eax, 0C0h
        mov     ecx, 8
.send:
        call    bitrev
        jmp     bs_put

; EAX = len (3..258), EBX = dist (1..32768)
emit_match:
        push    ebx
        ; Find length symbol 0..28
        xor     ecx, ecx
.fl_loop:
        cmp     ecx, 28
        jae     .fl_found
        movzx   edx, word [len_base + ecx*2 + 2]
        cmp     eax, edx
        jb      .fl_found
        inc     ecx
        jmp     .fl_loop
.fl_found:
        push    eax
        push    ecx
        lea     eax, [ecx + 257]
        call    emit_lit
        pop     ecx
        pop     eax

        movzx   edx, byte [len_eb + ecx]
        test    edx, edx
        jz      .do_dist
        movzx   ebp, word [len_base + ecx*2]
        sub     eax, ebp
        mov     ecx, edx
        call    bs_put

.do_dist:
        pop     eax                     ; dist
        xor     ecx, ecx
.fd_loop:
        cmp     ecx, 29
        jae     .fd_found
        movzx   edx, word [dst_base + ecx*2 + 2]
        cmp     eax, edx
        jb      .fd_found
        inc     ecx
        jmp     .fd_loop
.fd_found:
        push    eax
        push    ecx
        mov     eax, ecx
        mov     ecx, 5
        call    bitrev
        call    bs_put
        pop     ecx
        pop     eax

        movzx   edx, byte [dst_eb + ecx]
        test    edx, edx
        jz      .dm_done
        movzx   ebp, word [dst_base + ecx*2]
        sub     eax, ebp
        mov     ecx, edx
        call    bs_put
.dm_done:
        ret

; Reverse ECX bits of EAX -> EAX
bitrev:
        xor     edx, edx
        push    ecx
.br_loop:
        shr     eax, 1
        rcl     edx, 1
        dec     ecx
        jnz     .br_loop
        pop     ecx
        mov     eax, edx
        ret

; Append ECX bits from EAX (LSB-first) into DEF_BUF
bs_put:
        push    ecx
        mov     edx, ecx
        mov     cl, byte [bs_bits]
        shl     eax, cl
        or      [bs_acc], eax
        add     [bs_bits], edx
.bp_flush:
        cmp     dword [bs_bits], 8
        jb      .bp_done
        mov     eax, [bs_len]
        cmp     eax, DEF_MAX
        jae     .bp_skip
        mov     dl, byte [bs_acc]
        mov     [DEF_BUF + eax], dl
        inc     dword [bs_len]
.bp_skip:
        shr     dword [bs_acc], 8
        sub     dword [bs_bits], 8
        jmp     .bp_flush
.bp_done:
        pop     ecx
        ret

bs_flush:
        cmp     dword [bs_bits], 0
        je      .bf_done
        mov     eax, [bs_len]
        cmp     eax, DEF_MAX
        jae     .bf_zero
        mov     dl, byte [bs_acc]
        mov     [DEF_BUF + eax], dl
        inc     dword [bs_len]
.bf_zero:
        mov     dword [bs_acc], 0
        mov     dword [bs_bits], 0
.bf_done:
        ret

; =============================================================================
; CRC-32 (ESI = buf, ECX = len) -> EAX
; =============================================================================
crc32_calc:
        mov     eax, 0FFFFFFFFh
        test    ecx, ecx
        jz      .done
.byte_loop:
        movzx   edx, byte [esi]
        xor     eax, edx
        mov     edx, 8
.bit_loop:
        shr     eax, 1
        jnc     .no_xor
        xor     eax, 0EDB88320h
.no_xor:
        dec     edx
        jnz     .bit_loop
        inc     esi
        dec     ecx
        jnz     .byte_loop
.done:
        xor     eax, 0FFFFFFFFh
        ret

; =============================================================================
; Utilities (DOS datetime, print_str, print_uint, str_len)
; =============================================================================
get_dos_datetime:
        mov     eax, API_TIME
        int     60h
        mov     ebx, eax
        shr     eax, 16
        and     eax, 0FFh
        shl     eax, 11                 ; hh << 11
        mov     ecx, ebx
        shr     ecx, 8
        and     ecx, 0FFh
        shl     ecx, 5                  ; mm << 5
        or      eax, ecx
        and     ebx, 0FFh
        shr     ebx, 1                  ; ss >> 1
        or      eax, ebx
        mov     [dos_time], ax

        mov     eax, API_DATE
        int     60h
        mov     ebx, eax
        shr     eax, 16
        and     eax, 0FFFFh
        cmp     eax, 1980
        jae     .yr_ok
        mov     eax, 1980
.yr_ok:
        sub     eax, 1980
        shl     eax, 9
        mov     ecx, ebx
        shr     ecx, 8
        and     ecx, 0FFh
        shl     ecx, 5
        or      eax, ecx
        and     ebx, 0FFh
        or      eax, ebx
        mov     [dos_date], ax
        ret

print_str:
        pushad
        mov     eax, [spg_ctx]
        call    dword [eax + SPG_PUTS]
        popad
        ret

print_uint:
        pushad
        mov     edi, num_buf + 15
        mov     byte [edi], 0
        mov     ebx, 10
        test    eax, eax
        jnz     .pu_loop
        dec     edi
        mov     byte [edi], '0'
        jmp     .pu_out
.pu_loop:
        test    eax, eax
        jz      .pu_out
        xor     edx, edx
        div     ebx
        add     dl, '0'
        dec     edi
        mov     [edi], dl
        jmp     .pu_loop
.pu_out:
        mov     esi, edi
        call    print_str
        popad
        ret

str_len:
        xor     eax, eax
.sl_loop:
        cmp     byte [esi + eax], 0
        je      .sl_done
        inc     eax
        jmp     .sl_loop
.sl_done:
        ret

; =============================================================================
; Read-only Data & Tables
; =============================================================================
len_base        dw 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31
                dw 35,43,51,59,67,83,99,115,131,163,195,227,258
len_eb          db 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2
                db 3,3,3,3,4,4,4,4,5,5,5,5,0
dst_base        dw 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193
                dw 257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577
dst_eb          db 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6
                db 7,7,8,8,9,9,10,10,11,11,12,12,13,13

str_usage       db 'ZIP.SPG - Deflate Archiver (FASM)', 10
                db 'Usage:', 10
                db '  run zip.spg out.zip file1 [file2 ...]', 10
                db '  run zip.spg -l archive.zip', 10, 0
str_skip        db '  skip (not found): ', 0
str_adding      db '  adding: ', 0
str_deflated    db ' (deflated)', 10, 0
str_stored      db ' (stored)', 10, 0
str_full        db 'Error: archive buffer full', 10, 0
str_nofiles     db 'Error: no files added', 10, 0
str_err_wr      db 'Error: failed to write ZIP', 10, 0
str_err_rd      db 'Error: cannot read archive', 10, 0
str_bad_zip     db 'Error: not a valid ZIP archive', 10, 0
str_created     db 'Created ', 0
str_lparen      db ' (', 0
str_bytes       db ' bytes)', 10, 0
str_arch        db 'Archive: ', 0
str_sp2         db '  ', 0
str_arrow       db ' -> ', 0
str_df_tag      db ' (deflate)', 10, 0
str_st_tag      db ' (store)', 10, 0
str_nl          db 10, 0

; =============================================================================
; BSS (Zeroed at startup)
; =============================================================================
bss_start:
spg_ctx         rd 1
argc            rd 1
argv            rd 32
zpos            rd 1
n_ent           rd 1
arg_idx         rd 1
cd_off          rd 1
cd_sz           rd 1
cur_fname       rd 1
cur_fsz         rd 1
cur_csz         rd 1
cur_crc         rd 1
cur_nlen        rd 1
cur_payload     rd 1
cur_meth        rw 1
dos_time        rw 1
dos_date        rw 1
bs_acc          rd 1
bs_bits         rd 1
bs_len          rd 1
arg_buf         rb 128
tmp_name        rb 64
num_buf         rb 16
entries         rb (MAX_ENTRIES * ENT_SIZE)
bss_end:
