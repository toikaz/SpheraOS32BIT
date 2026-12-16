#!/bin/bash
# Run inside MSYS64 MINGW32 (32-bit!) from the adriancable/8086tiny directory
# (with dos_app.c and sphera_libc.c copied into the same folder).
# Builds DOS.APP (windowed .APP for GUI.SPH, linked at 0x18000000).
set -e

mkdir -p sphera_inc/sys sphera_inc/SDL

cat > sphera_inc/stddef.h << 'EOF'
#ifndef _SPHERA_STDDEF_H
#define _SPHERA_STDDEF_H
typedef unsigned int size_t;
typedef int ptrdiff_t;
#define NULL ((void *)0)
#define offsetof(t, m) __builtin_offsetof(t, m)
#endif
EOF

cat > sphera_inc/stdarg.h << 'EOF'
#ifndef _SPHERA_STDARG_H
#define _SPHERA_STDARG_H
typedef __builtin_va_list va_list;
#define va_start(v, l) __builtin_va_start(v, l)
#define va_end(v)      __builtin_va_end(v)
#define va_arg(v, t)   __builtin_va_arg(v, t)
#define va_copy(d, s)  __builtin_va_copy(d, s)
#endif
EOF

cat > sphera_inc/stdint.h << 'EOF'
#ifndef _SPHERA_STDINT_H
#define _SPHERA_STDINT_H
typedef signed char        int8_t;
typedef unsigned char      uint8_t;
typedef short              int16_t;
typedef unsigned short     uint16_t;
typedef int                int32_t;
typedef unsigned int       uint32_t;
typedef long long          int64_t;
typedef unsigned long long uint64_t;
typedef int                intptr_t;
typedef unsigned int       uintptr_t;
#define INT8_MIN   (-128)
#define INT8_MAX   127
#define UINT8_MAX  255
#define INT16_MIN  (-32768)
#define INT16_MAX  32767
#define UINT16_MAX 65535
#define INT32_MIN  (-2147483647 - 1)
#define INT32_MAX  2147483647
#define UINT32_MAX 4294967295U
#endif
EOF

cat > sphera_inc/limits.h << 'EOF'
#ifndef _SPHERA_LIMITS_H
#define _SPHERA_LIMITS_H
#define CHAR_BIT 8
#define SCHAR_MIN (-128)
#define SCHAR_MAX 127
#define UCHAR_MAX 255
#define SHRT_MIN (-32768)
#define SHRT_MAX 32767
#define USHRT_MAX 65535
#define INT_MIN (-2147483647 - 1)
#define INT_MAX 2147483647
#define UINT_MAX 4294967295U
#endif
EOF

cat > sphera_inc/errno.h << 'EOF'
#ifndef _SPHERA_ERRNO_H
#define _SPHERA_ERRNO_H
extern int errno;
#define ENOENT 2
#define ENOMEM 12
#define EACCES 13
#define EEXIST 17
#define EISDIR 21
#define EINVAL 22
#define ERANGE 34
#endif
EOF

cat > sphera_inc/ctype.h << 'EOF'
#ifndef _SPHERA_CTYPE_H
#define _SPHERA_CTYPE_H
int isspace(int c);
int isdigit(int c);
int isalpha(int c);
int isalnum(int c);
int isupper(int c);
int islower(int c);
int isprint(int c);
int ispunct(int c);
int tolower(int c);
int toupper(int c);
#endif
EOF

cat > sphera_inc/string.h << 'EOF'
#ifndef _SPHERA_STRING_H
#define _SPHERA_STRING_H
#include <stddef.h>
void *memcpy(void *d, const void *s, size_t n);
void *memmove(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
char *strcpy(char *d, const char *s);
char *strncpy(char *d, const char *s, size_t n);
char *strcat(char *d, const char *s);
char *strncat(char *d, const char *s, size_t n);
int strcmp(const char *a, const char *b);
int strncmp(const char *a, const char *b, size_t n);
int strcasecmp(const char *a, const char *b);
int strncasecmp(const char *a, const char *b, size_t n);
char *strchr(const char *s, int c);
char *strrchr(const char *s, int c);
char *strstr(const char *h, const char *n);
char *strdup(const char *s);
#endif
EOF

cp sphera_inc/string.h sphera_inc/memory.h

cat > sphera_inc/stdlib.h << 'EOF'
#ifndef _SPHERA_STDLIB_H
#define _SPHERA_STDLIB_H
#include <stddef.h>
void *malloc(size_t sz);
void free(void *p);
void *calloc(size_t n, size_t sz);
void *realloc(void *p, size_t sz);
int atoi(const char *s);
double atof(const char *s);
long atol(const char *s);
long strtol(const char *s, char **endp, int base);
unsigned long strtoul(const char *s, char **endp, int base);
int abs(int x);
void exit(int code);
int atexit(void (*fn)(void));
char *getenv(const char *name);
int system(const char *cmd);
void qsort(void *base, size_t nmemb, size_t size, int (*cmp)(const void *, const void *));
#endif
EOF

cat > sphera_inc/stdio.h << 'EOF'
#ifndef _SPHERA_STDIO_H
#define _SPHERA_STDIO_H
#include <stddef.h>
#include <stdarg.h>
typedef struct _SPHERA_FILE FILE;
extern FILE *stdin;
extern FILE *stdout;
extern FILE *stderr;
#define EOF (-1)
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
FILE *fopen(const char *path, const char *mode);
int fclose(FILE *f);
size_t fread(void *ptr, size_t size, size_t nmemb, FILE *f);
size_t fwrite(const void *ptr, size_t size, size_t nmemb, FILE *f);
int fseek(FILE *f, long offset, int whence);
long ftell(FILE *f);
int fflush(FILE *f);
int feof(FILE *f);
int ferror(FILE *f);
int fgetc(FILE *f);
char *fgets(char *s, int size, FILE *f);
int remove(const char *path);
int rename(const char *oldp, const char *newp);
int printf(const char *fmt, ...);
int fprintf(FILE *f, const char *fmt, ...);
int sprintf(char *buf, const char *fmt, ...);
int snprintf(char *buf, size_t sz, const char *fmt, ...);
int vsnprintf(char *buf, size_t sz, const char *fmt, va_list ap);
int vfprintf(FILE *f, const char *fmt, va_list ap);
int sscanf(const char *str, const char *fmt, ...);
int puts(const char *s);
int putchar(int c);
#endif
EOF

cat > sphera_inc/time.h << 'EOF'
#ifndef _SPHERA_TIME_H
#define _SPHERA_TIME_H
typedef long time_t;
struct tm {
    int tm_sec;
    int tm_min;
    int tm_hour;
    int tm_mday;
    int tm_mon;
    int tm_year;
    int tm_wday;
    int tm_yday;
    int tm_isdst;
};
time_t time(time_t *t);
struct tm *localtime(const time_t *t);
#endif
EOF

cat > sphera_inc/sys/timeb.h << 'EOF'
#ifndef _SPHERA_SYS_TIMEB_H
#define _SPHERA_SYS_TIMEB_H
#include <time.h>
struct timeb {
    time_t time;
    unsigned short millitm;
    short timezone;
    short dstflag;
};
int ftime(struct timeb *tp);
#endif
EOF

cat > sphera_inc/fcntl.h << 'EOF'
#ifndef _SPHERA_FCNTL_H
#define _SPHERA_FCNTL_H
#define O_RDONLY 0x0000
#define O_WRONLY 0x0001
#define O_RDWR   0x0002
#define O_CREAT  0x0100
#define O_TRUNC  0x0200
#define O_APPEND 0x0008
#define O_BINARY 0x8000
int open(const char *path, int flags, ...);
#endif
EOF

cat > sphera_inc/unistd.h << 'EOF'
#ifndef _SPHERA_UNISTD_H
#define _SPHERA_UNISTD_H
#define STDIN_FILENO  0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2
#ifndef SEEK_SET
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#endif
int read(int fd, void *buf, unsigned int count);
int write(int fd, const void *buf, unsigned int count);
long lseek(int fd, long offset, int whence);
int close(int fd);
#endif
EOF

cat > sphera_inc/sys/types.h << 'EOF'
#ifndef _SPHERA_SYS_TYPES_H
#define _SPHERA_SYS_TYPES_H
typedef long off_t;
#endif
EOF

cat > sphera_inc/sys/stat.h << 'EOF'
#ifndef _SPHERA_SYS_STAT_H
#define _SPHERA_SYS_STAT_H
#endif
EOF

cat > sphera_inc/SDL.h << 'EOF'
#ifndef _SPHERA_SDL_H
#define _SPHERA_SDL_H
#include <stdint.h>

typedef uint8_t  Uint8;
typedef int8_t   Sint8;
typedef uint16_t Uint16;
typedef int16_t  Sint16;
typedef uint32_t Uint32;
typedef int32_t  Sint32;

#define SDL_INIT_TIMER      0x00000001
#define SDL_INIT_AUDIO      0x00000010
#define SDL_INIT_VIDEO      0x00000020
#define SDL_INIT_EVERYTHING 0x0000FFFF

#define SDL_SWSURFACE 0x00000000
#define SDL_HWSURFACE 0x00000001
#define SDL_ASYNCBLIT 0x00000004
#define SDL_ANYFORMAT 0x10000000
#define SDL_DOUBLEBUF 0x40000000
#define SDL_RESIZABLE 0x00000010

#define SDL_NOEVENT  0
#define SDL_KEYDOWN  2
#define SDL_KEYUP    3
#define SDL_QUIT     12

#define SDL_RELEASED 0
#define SDL_PRESSED  1

#define AUDIO_U8     0x0008
#define AUDIO_S8     0x8008
#define AUDIO_U16LSB 0x0010
#define AUDIO_S16LSB 0x8010
#define AUDIO_U16SYS AUDIO_U16LSB
#define AUDIO_S16SYS AUDIO_S16LSB

enum {
    SDLK_UNKNOWN   = 0,
    SDLK_BACKSPACE = 8,
    SDLK_TAB       = 9,
    SDLK_RETURN    = 13,
    SDLK_ESCAPE    = 27,
    SDLK_SPACE     = 32,
    SDLK_DELETE    = 127,
    SDLK_UP        = 273,
    SDLK_DOWN      = 274,
    SDLK_RIGHT     = 275,
    SDLK_LEFT      = 276,
    SDLK_INSERT    = 277,
    SDLK_HOME      = 278,
    SDLK_END       = 279,
    SDLK_PAGEUP    = 280,
    SDLK_PAGEDOWN  = 281,
    SDLK_F1        = 282,
    SDLK_F2        = 283,
    SDLK_F3        = 284,
    SDLK_F4        = 285,
    SDLK_F5        = 286,
    SDLK_F6        = 287,
    SDLK_F7        = 288,
    SDLK_F8        = 289,
    SDLK_F9        = 290,
    SDLK_F10       = 291,
    SDLK_F11       = 292,
    SDLK_F12       = 293,
    SDLK_NUMLOCK   = 300,
    SDLK_CAPSLOCK  = 301,
    SDLK_SCROLLOCK = 302,
    SDLK_RSHIFT    = 303,
    SDLK_LSHIFT    = 304,
    SDLK_RCTRL     = 305,
    SDLK_LCTRL     = 306,
    SDLK_RALT      = 307,
    SDLK_LALT      = 308
};

#define KMOD_NONE   0x0000
#define KMOD_LSHIFT 0x0001
#define KMOD_RSHIFT 0x0002
#define KMOD_SHIFT  (KMOD_LSHIFT | KMOD_RSHIFT)
#define KMOD_LCTRL  0x0040
#define KMOD_RCTRL  0x0080
#define KMOD_CTRL   (KMOD_LCTRL | KMOD_RCTRL)
#define KMOD_LALT   0x0100
#define KMOD_RALT   0x0200
#define KMOD_ALT    (KMOD_LALT | KMOD_RALT)

typedef struct {
    Uint32 flags;
    Uint8  BitsPerPixel;
    Uint8  BytesPerPixel;
    Uint32 Rmask, Gmask, Bmask, Amask;
} SDL_PixelFormat;

typedef struct {
    Uint32 flags;
    SDL_PixelFormat *format;
    int w, h;
    Uint16 pitch;
    void *pixels;
} SDL_Surface;

typedef struct {
    Sint16 x, y;
    Uint16 w, h;
} SDL_Rect;

typedef struct {
    Uint8  scancode;
    int    sym;
    Uint16 mod;
    Uint16 unicode;
} SDL_keysym;

typedef struct {
    Uint8 type;
    Uint8 which;
    Uint8 state;
    SDL_keysym keysym;
} SDL_KeyboardEvent;

typedef struct {
    Uint8 type;
} SDL_QuitEvent;

typedef union {
    Uint8 type;
    SDL_KeyboardEvent key;
    SDL_QuitEvent quit;
    Uint8 padding[64];
} SDL_Event;

typedef struct {
    int    freq;
    Uint16 format;
    Uint8  channels;
    Uint8  silence;
    Uint16 samples;
    Uint16 padding;
    Uint32 size;
    void (*callback)(void *userdata, Uint8 *stream, int len);
    void *userdata;
} SDL_AudioSpec;

int SDL_Init(Uint32 flags);
int SDL_InitSubSystem(Uint32 flags);
void SDL_QuitSubSystem(Uint32 flags);
void SDL_Quit(void);
SDL_Surface *SDL_SetVideoMode(int width, int height, int bpp, Uint32 flags);
void SDL_WM_SetCaption(const char *title, const char *icon);
int SDL_EnableUNICODE(int enable);
int SDL_EnableKeyRepeat(int delay, int interval);
int SDL_LockSurface(SDL_Surface *surface);
void SDL_UnlockSurface(SDL_Surface *surface);
int SDL_Flip(SDL_Surface *surface);
void SDL_UpdateRect(SDL_Surface *surface, Sint32 x, Sint32 y, Uint32 w, Uint32 h);
void SDL_PumpEvents(void);
int SDL_PollEvent(SDL_Event *event);
Uint8 *SDL_GetKeyState(int *numkeys);
void SDL_Delay(Uint32 ms);
Uint32 SDL_GetTicks(void);
int SDL_OpenAudio(SDL_AudioSpec *desired, SDL_AudioSpec *obtained);
void SDL_PauseAudio(int pause_on);
void SDL_LockAudio(void);
void SDL_UnlockAudio(void);
void SDL_CloseAudio(void);
#endif
EOF

cp sphera_inc/SDL.h sphera_inc/SDL/SDL.h

rm -rf build_dos_obj && mkdir -p build_dos_obj

CFLAGS="-m32 -march=i686 -mno-mmx -mno-sse -mno-sse2 -mno-sse3 -mno-avx -mfpmath=387 -fsigned-char -std=gnu99 -U_WIN32 -UWIN32 -U__WIN32__ -O2 -ffreestanding -fno-pic -fno-stack-protector -nostdlib -fno-builtin -nostdinc -I sphera_inc"

echo "CC 8086tiny.c"
gcc $CFLAGS -Dmain=tiny86_main -DGRAPHICS_UPDATE_DELAY=40000 -c 8086tiny.c -o build_dos_obj/8086tiny.o

echo "CC dos_app.c"
gcc $CFLAGS -c dos_app.c -o build_dos_obj/dos_app.o

echo "CC sphera_libc.c"
gcc $CFLAGS -c sphera_libc.c -o build_dos_obj/sphera_libc.o

cat > build_dos_obj/dos_app.ld << 'LDEOF'
SECTIONS {
    .text 0x18000000 : {
        *(.entry)
        *(.text*)
        *(.rdata*)
        *(.rodata*)
    }
    .data ALIGN(16) : {
        *(.data*)
    }
    .bss ALIGN(16) : {
        ___bss_start = .;
        *(.bss*)
        *(COMMON)
        ___bss_end = .;
    }
    /DISCARD/ : { *(.reloc) *(.eh_frame) *(.comment) }
}
LDEOF

ld -m i386pe --image-base=0 -T build_dos_obj/dos_app.ld -e _dos_app_entry -o build_dos_obj/dos_app.exe build_dos_obj/*.o
objcopy -O binary -R .reloc -R .eh_frame -R .comment build_dos_obj/dos_app.exe DOS.APP

ls -lh DOS.APP