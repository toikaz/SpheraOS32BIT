; =============================================================================
;  SpheraOS/32 program SDK - sdk.inc
;
;  A .sph program is a 32-bit flat binary with a 32-byte header. The image is
;  loaded at 1 MiB and runs in ring 0 in the kernel address space. Programs
;  must not touch kernel memory below 0x100000; their own image, data and
;  stack live above that address.
;
;  Build:
;    nasm -f bin hello.asm -o hello.bin
;    python tools/mksph.py hello.bin HELLO.SPH
;
;  Source skeleton:
;
;    [BITS 32]
;    [ORG 0x100000]
;    %include "sdk.inc"
;
;    SPH_HEADER
;    sph_entry:
;        ...
;        SPH_EXIT
;    sph_end:                 ; end of the bytes stored in the file
;    sph_mem_end:             ; end of the image + BSS (may be > sph_end)
;
;  The header is part of the file and is also loaded at 0x100000:
;    +0   dd 'SPH1' magic
;    +4   dw format version (1)
;    +6   dw header size (32)
;    +8   dd entry offset from the load address
;    +12  dd load address (must be 0x00100000)
;    +16  dd image size in the file (including this header)
;    +20  dd memory size (image + zero-filled BSS)
;    +24  dd flags (bit 0 = 32-bit)
;    +28  dd checksum (patched by tools/mksph.py)
;
;  int 0x60 API
;    EAX = function, arguments in EBX / ECX / EDX.
;    All registers except EAX are preserved by the kernel.
;
;      0  exit
;      1  putchar   EBX = character
;      2  print     EBX = zero terminated string
;      3  getchar                    -> EAX = ASCII
;      4  getline   EBX = buffer, ECX = max bytes -> EAX = length
;      5  cls
;      6  getchar_nb                 -> EAX = ASCII or -1
;      7  sleep     EBX = milliseconds
;      8  video     EBX = 0 text 80x25, 1 graphics 320x200x256
;      9  mouse                     -> EAX = buttons | wheel<<8 |
;                                          present<<16 | type<<24
;     10  mouse_pos                 -> EAX = x | y<<16
;     11  key                       -> EAX = ASCII / 0x100|scan / -1
;     12  time                      -> EAX = hour<<16 | minute<<8 | second
;     13  date                      -> EAX = year<<16 | month<<8 | day
;     14  dir       EBX = 16-byte buffer, ECX = index -> EAX = 1 / 0
;                  buffer: 11-byte 8.3 name, attribute, dword size
;     15  readfile  EBX = name, ECX = buffer, EDX = max -> EAX = bytes / -1
;     16  writefile EBX = name, ECX = buffer, EDX = length -> EAX = 0 / -1
;     17  chdir     EBX = path/name -> EAX = 0 / -1
;     18  argc                     -> EAX = number of arguments
;     19  argv      EBX = index    -> EAX = zero terminated argument / 0
;     20  cmdline                  -> EAX = full command line string
;     21  shell     EBX = line, ECX = buffer, EDX = max
;                                  -> EAX = captured bytes / -1
;                  Runs a kernel shell command (without RUN/autolaunch) and
;                  captures its text output into the buffer.
;
;  argv[0] is the program name, followed by the shell arguments. Programs
;  started from the shell with RUN/EXEC receive the words typed after the
;  program name; programs autolaunched from /SPH receive the whole command
;  line. The command line is a single space separated string.
; =============================================================================

%define SPH_LOAD       0x00100000

%define API_EXIT       0
%define API_PUTC       1
%define API_PRINT      2
%define API_GETC       3
%define API_GETS       4
%define API_CLS        5
%define API_GETC_NB    6
%define API_SLEEP      7
%define API_VIDEO      8
%define API_MOUSE      9
%define API_MOUSEPOS   10
%define API_KEY        11
%define API_TIME       12
%define API_DATE       13
%define API_DIR        14
%define API_READFILE   15
%define API_WRITEFILE  16
%define API_CHDIR      17
%define API_ARGC       18
%define API_ARGV       19
%define API_CMDLINE    20
%define API_SHELL      21
%define API_LOGIN_USER 23

; Every program must define sph_entry, sph_end and sph_mem_end around its
; content. Put SPH_HEADER as the first thing in the file.
%macro SPH_HEADER 0
    dd 0x31504853                   ; 'SPH1'
    dw 1                            ; format version
    dw 32                           ; header size
    dd sph_entry - $$               ; entry offset
    dd SPH_LOAD                     ; load address
    dd sph_end - $$                 ; image size
    dd sph_mem_end - $$             ; memory size
    dd 1                            ; flags: 32-bit flat program
    dd 0                            ; checksum, filled by mksph.py
%endmacro

%macro SPH_CALL 1
    mov eax, %1
    int 0x60
%endmacro

%macro SPH_EXIT 0
    SPH_CALL API_EXIT
%endmacro
