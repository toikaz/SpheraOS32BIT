#!/bin/bash
# Run inside MSYS64 MINGW32 (32-bit!) from doomgeneric-master/doomgeneric/
# Builds DOOM.APP (windowed .APP for GUI.SPH, linked at 0x18000000).
set -e

mkdir -p sphera_inc sys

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

cat > sphera_inc/stdbool.h << 'EOF'
#ifndef _SPHERA_STDBOOL_H
#define _SPHERA_STDBOOL_H
#define bool _Bool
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

cat > sphera_inc/math.h << 'EOF'
#ifndef _SPHERA_MATH_H
#define _SPHERA_MATH_H
double fabs(double x);
double floor(double x);
double ceil(double x);
double sqrt(double x);
#endif
EOF

cat > sphera_inc/time.h << 'EOF'
#ifndef _SPHERA_TIME_H
#define _SPHERA_TIME_H
typedef long time_t;
static inline time_t time(time_t *t) { if (t) *t = 0; return 0; }
#endif
EOF

cat > sphera_inc/assert.h << 'EOF'
#ifndef _SPHERA_ASSERT_H
#define _SPHERA_ASSERT_H
#define assert(x) ((void)0)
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

cat > sphera_inc/inttypes.h << 'EOF'
#ifndef _SPHERA_INTTYPES_H
#define _SPHERA_INTTYPES_H
#include <stdint.h>
#define PRId64 "lld"
#define PRIu64 "llu"
#define PRIx64 "llx"
#define PRIX64 "llX"
#endif
EOF

cat > sphera_inc/strings.h << 'EOF'
#ifndef _SPHERA_STRINGS_H
#define _SPHERA_STRINGS_H
#include <string.h>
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
int mkdir(const char *p, int m);
#endif
EOF

cat > sphera_inc/unistd.h << 'EOF'
#ifndef _SPHERA_UNISTD_H
#define _SPHERA_UNISTD_H
#endif
EOF

cp sphera_inc/unistd.h sphera_inc/fcntl.h
mkdir -p sphera_inc/sys
cp sphera_inc/unistd.h sphera_inc/sys/stat.h
cp sphera_inc/unistd.h sphera_inc/sys/types.h
echo "int mkdir(const char *p, int m);" >> sphera_inc/sys/stat.h

rm -rf build_app_obj && mkdir -p build_app_obj

# Collect core doomgeneric C files (skip doom_sphera.c and other platform backends)
SRCS=""
for f in *.c; do
    case "$f" in
        doomgeneric_*.c|i_sdl*.c|i_allegro*.c|doom_sphera.c) continue ;;
        *) SRCS="$SRCS $f" ;;
    esac
done

CFLAGS="-m32 -march=i686 -mno-mmx -mno-sse -mno-sse2 -mno-sse3 -mno-avx -mfpmath=387 -std=gnu99 -U_WIN32 -UWIN32 -O2 -ffreestanding -fno-pic -fno-stack-protector -nostdlib -fno-builtin -DDOOMGENERIC_RESX=320 -DDOOMGENERIC_RESY=200 -nostdinc -I sphera_inc"

for f in $SRCS; do
    echo "CC $f"
    gcc $CFLAGS -c "$f" -o "build_app_obj/${f%.c}.o"
done

cat > build_app_obj/doom_app.ld << 'LDEOF'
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

ld -m i386pe --image-base=0 -T build_app_obj/doom_app.ld -e _doom_app_entry -o build_app_obj/doom_app.exe build_app_obj/*.o
objcopy -O binary -R .reloc -R .eh_frame -R .comment build_app_obj/doom_app.exe DOOM.APP

ls -lh DOOM.APP