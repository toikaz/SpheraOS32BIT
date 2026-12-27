# kernel/compat/win32 — Windows 7 (PE32 / NT 6.1) layer

Planned native kernel integration mirroring `WIN32.SPG` v1:
- PE32 loader (`MZ` -> `PE\0\0`, relocations, IAT)
- `kernel32.dll`, `user32.dll`, `gdi32.dll`, `msvcrt.dll`
