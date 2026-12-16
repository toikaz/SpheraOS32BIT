/*
 * sphera_libc.c - Minimal freestanding libc for doomgeneric on SpheraOS/32
 * Put this in doomgeneric-master/doomgeneric/ alongside doom_sphera.c
 */
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>

extern int sys_readfile_pub(const char *name, void *buf, int max);
extern void sys_print_pub(const char *s);

/* --- Memory & String --- */
void *memcpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    while (n--) *d++ = *s++;
    return dst;
}

void *memmove(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    if (d < s) {
        while (n--) *d++ = *s++;
    } else if (d > s) {
        d += n;
        s += n;
        while (n--) *--d = *--s;
    }
    return dst;
}

void *memset(void *dst, int c, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    while (n--) *d++ = (uint8_t)c;
    return dst;
}

int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *pa = (const uint8_t *)a;
    const uint8_t *pb = (const uint8_t *)b;
    while (n--) {
        if (*pa != *pb) return *pa - *pb;
        pa++;
        pb++;
    }
    return 0;
}

size_t strlen(const char *s) {
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}

int strcmp(const char *a, const char *b) {
    while (*a && (*a == *b)) { a++; b++; }
    return (uint8_t)*a - (uint8_t)*b;
}

int strncmp(const char *a, const char *b, size_t n) {
    while (n && *a && (*a == *b)) { a++; b++; n--; }
    return n ? ((uint8_t)*a - (uint8_t)*b) : 0;
}

static int to_lo(int c) { return (c >= 'A' && c <= 'Z') ? (c + 32) : c; }

int strcasecmp(const char *a, const char *b) {
    while (*a && to_lo(*a) == to_lo(*b)) { a++; b++; }
    return to_lo((uint8_t)*a) - to_lo((uint8_t)*b);
}

int strncasecmp(const char *a, const char *b, size_t n) {
    while (n && *a && to_lo(*a) == to_lo(*b)) { a++; b++; n--; }
    return n ? (to_lo((uint8_t)*a) - to_lo((uint8_t)*b)) : 0;
}

char *strcpy(char *dst, const char *src) {
    char *r = dst;
    while ((*dst++ = *src++));
    return r;
}

char *strncpy(char *dst, const char *src, size_t n) {
    char *r = dst;
    while (n && *src) {
        *dst++ = *src++;
        n--;
    }
    while (n--) *dst++ = 0;
    return r;
}

char *strcat(char *dst, const char *src) {
    char *r = dst;
    while (*dst) dst++;
    while ((*dst++ = *src++));
    return r;
}

char *strchr(const char *s, int c) {
    while (*s) {
        if (*s == (char)c) return (char *)s;
        s++;
    }
    return (c == 0) ? (char *)s : NULL;
}

char *strrchr(const char *s, int c) {
    const char *last = NULL;
    while (*s) {
        if (*s == (char)c) last = s;
        s++;
    }
    return (c == 0) ? (char *)s : (char *)last;
}

char *strstr(const char *hay, const char *needle) {
    size_t nl = strlen(needle);
    if (!nl) return (char *)hay;
    while (*hay) {
        if (strncmp(hay, needle, nl) == 0) return (char *)hay;
        hay++;
    }
    return NULL;
}

extern void *malloc(size_t sz);
char *strdup(const char *s) {
    size_t n = strlen(s) + 1;
    char *p = (char *)malloc(n);
    if (p) memcpy(p, s, n);
    return p;
}

/* --- ctype & stdlib --- */
int isdigit(int c) { return c >= '0' && c <= '9'; }
int isspace(int c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
int isalpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
int isalnum(int c) { return isalpha(c) || isdigit(c); }
int toupper(int c) { return (c >= 'a' && c <= 'z') ? (c - 32) : c; }
int tolower(int c) { return (c >= 'A' && c <= 'Z') ? (c + 32) : c; }
int abs(int x) { return x < 0 ? -x : x; }

int atoi(const char *s) {
    int v = 0, sign = 1;
    while (isspace(*s)) s++;
    if (*s == '-') { sign = -1; s++; }
    else if (*s == '+') s++;
    while (isdigit(*s)) { v = v * 10 + (*s - '0'); s++; }
    return v * sign;
}

long strtol(const char *s, char **endp, int base) {
    long v = 0, sign = 1;
    while (isspace(*s)) s++;
    if (*s == '-') { sign = -1; s++; }
    else if (*s == '+') s++;
    if (base == 0) {
        if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) { base = 16; s += 2; }
        else base = 10;
    } else if (base == 16 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        s += 2;
    }
    while (*s) {
        int d = -1;
        if (*s >= '0' && *s <= '9') d = *s - '0';
        else if (*s >= 'a' && *s <= 'f') d = *s - 'a' + 10;
        else if (*s >= 'A' && *s <= 'F') d = *s - 'A' + 10;
        if (d < 0 || d >= base) break;
        v = v * base + d;
        s++;
    }
    if (endp) *endp = (char *)s;
    return v * sign;
}

extern void doom_abort(void);
int printf(const char *fmt, ...);
void exit(int code) { printf("DOOM exit(%d)\n", code); doom_abort(); }
int errno = 0;

/* --- Minimal vsnprintf / snprintf / printf --- */
static int fmt_u(char *out, size_t max, size_t pos, uint32_t v, int base, int up, int min_digits, char pad) {
    char tmp[16];
    int i = 0;
    const char *dig = up ? "0123456789ABCDEF" : "0123456789abcdef";
    if (v == 0) tmp[i++] = '0';
    while (v) { tmp[i++] = dig[v % base]; v /= base; }
    while (i < min_digits) tmp[i++] = pad;
    while (i--) {
        if (pos + 1 < max) out[pos] = tmp[i];
        pos++;
    }
    return (int)pos;
}

int vsnprintf(char *buf, size_t max, const char *fmt, va_list ap) {
    size_t pos = 0;
    while (*fmt) {
        if (*fmt != '%') {
            if (pos + 1 < max) buf[pos] = *fmt;
            pos++;
            fmt++;
            continue;
        }
        fmt++;
        char pad = ' ';
        int width = 0, prec = -1;
        while (*fmt == '-' || *fmt == '+' || *fmt == ' ' || *fmt == '#' || *fmt == '0') {
            if (*fmt == '0') pad = '0';
            fmt++;
        }
        if (*fmt == '*') { width = va_arg(ap, int); fmt++; }
        else { while (*fmt >= '0' && *fmt <= '9') { width = width * 10 + (*fmt - '0'); fmt++; } }
        if (*fmt == '.') {
            fmt++;
            prec = 0;
            if (*fmt == '*') { prec = va_arg(ap, int); fmt++; }
            else { while (*fmt >= '0' && *fmt <= '9') { prec = prec * 10 + (*fmt - '0'); fmt++; } }
        }
        while (*fmt == 'l' || *fmt == 'h' || *fmt == 'z') fmt++;
        char sp = *fmt++;
        if (!sp) break;
        int min_d = (prec >= 0) ? prec : ((pad == '0') ? width : 0);
        char dpad = (prec >= 0) ? '0' : pad;
        if (sp == '%') {
            if (pos + 1 < max) buf[pos] = '%';
            pos++;
        } else if (sp == 'c') {
            char c = (char)va_arg(ap, int);
            if (pos + 1 < max) buf[pos] = c;
            pos++;
        } else if (sp == 's') {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            int n = 0;
            while (*s && (prec < 0 || n < prec)) {
                if (pos + 1 < max) buf[pos] = *s;
                pos++;
                s++;
                n++;
            }
        } else if (sp == 'd' || sp == 'i') {
            int v = va_arg(ap, int);
            if (v < 0) {
                if (pos + 1 < max) buf[pos] = '-';
                pos++;
                v = -v;
            }
            pos = (size_t)fmt_u(buf, max, pos, (uint32_t)v, 10, 0, min_d, dpad);
        } else if (sp == 'u') {
            pos = (size_t)fmt_u(buf, max, pos, va_arg(ap, uint32_t), 10, 0, min_d, dpad);
        } else if (sp == 'x' || sp == 'p') {
            pos = (size_t)fmt_u(buf, max, pos, va_arg(ap, uint32_t), 16, 0, min_d, dpad);
        } else if (sp == 'X') {
            pos = (size_t)fmt_u(buf, max, pos, va_arg(ap, uint32_t), 16, 1, min_d, dpad);
        }
    }
    if (max > 0) buf[pos < max ? pos : max - 1] = 0;
    return (int)pos;
}

int snprintf(char *buf, size_t max, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = vsnprintf(buf, max, fmt, ap);
    va_end(ap);
    return r;
}

int sprintf(char *buf, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = vsnprintf(buf, 4096, fmt, ap);
    va_end(ap);
    return r;
}

int vfprintf(void *f, const char *fmt, va_list ap) {
    (void)f;
    char buf[512];
    int r = vsnprintf(buf, sizeof(buf), fmt, ap);
    sys_print_pub(buf);
    return r;
}
int printf(const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = vfprintf(NULL, fmt, ap);
    va_end(ap);
    return r;
}
int fprintf(void *f, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int r = vfprintf(f, fmt, ap);
    va_end(ap);
    return r;
}
int putchar(int c) {
    char b[2] = { (char)c, 0 };
    sys_print_pub(b);
    return c;
}
int puts(const char *s) {
    sys_print_pub(s);
    sys_print_pub("\n");
    return 0;
}
int sscanf(const char *s, const char *fmt, ...) { (void)s; (void)fmt; return 0; }

/* --- In-RAM File I/O for DOOM1.WAD (0x2200000 .. 0x3A00000) --- */
typedef struct {
    uint8_t *data;
    int size;
    int pos;
    int used;
} SPHERA_FILE;

static SPHERA_FILE ftab[4];
static uint8_t *wad_ram = (uint8_t *)0x2200000;
static int wad_cached_size = 0;

void *fopen(const char *path, const char *mode) {
    (void)mode;
    if (!path) return NULL;
    for (int i = 0; i < 4; i++) {
        if (!ftab[i].used) {
            int n = wad_cached_size;
            if (strcasecmp(path, "DOOM1.WAD") == 0 && wad_cached_size > 0) {
                n = wad_cached_size;
            } else {
                if (wad_cached_size > 0) return NULL;
                n = sys_readfile_pub(path, wad_ram, 0x1800000);
                printf("fopen(%s) -> %d\n", path, n);
                if (n <= 0) return NULL;
                if (strcasecmp(path, "DOOM1.WAD") == 0) wad_cached_size = n;
            }
            ftab[i].data = wad_ram;
            ftab[i].size = n;
            ftab[i].pos = 0;
            ftab[i].used = 1;
            return &ftab[i];
        }
    }
    return NULL;
}

int fclose(void *fp) {
    if (fp) ((SPHERA_FILE *)fp)->used = 0;
    return 0;
}

size_t fread(void *ptr, size_t sz, size_t cnt, void *fp) {
    SPHERA_FILE *f = (SPHERA_FILE *)fp;
    if (!f || !sz || !cnt) return 0;
    size_t want = sz * cnt;
    int avail = f->size - f->pos;
    if (avail <= 0) return 0;
    if ((int)want > avail) want = (size_t)avail;
    memcpy(ptr, f->data + f->pos, want);
    f->pos += (int)want;
    return want / sz;
}

size_t fwrite(const void *ptr, size_t sz, size_t cnt, void *fp) {
    (void)ptr; (void)sz; (void)cnt; (void)fp;
    return 0;
}

int fseek(void *fp, long off, int whence) {
    SPHERA_FILE *f = (SPHERA_FILE *)fp;
    if (!f) return -1;
    int np = f->pos;
    if (whence == 0) np = (int)off;
    else if (whence == 1) np = f->pos + (int)off;
    else if (whence == 2) np = f->size + (int)off;
    if (np < 0) np = 0;
    if (np > f->size) np = f->size;
    f->pos = np;
    return 0;
}

long ftell(void *fp) {
    return fp ? ((SPHERA_FILE *)fp)->pos : -1;
}

int fflush(void *fp) { (void)fp; return 0; }
int mkdir(const char *p, int m) { (void)p; (void)m; return -1; }
int remove(const char *p) { (void)p; return -1; }
int rename(const char *a, const char *b) { (void)a; (void)b; return -1; }

/* --- Minimal math --- */
double fabs(double x) { return x < 0.0 ? -x : x; }
double floor(double x) { long i = (long)x; return (x < 0.0 && x != i) ? (double)(i - 1) : (double)i; }
double ceil(double x) { long i = (long)x; return (x > 0.0 && x != i) ? (double)(i + 1) : (double)i; }
double sqrt(double x) {
    if (x <= 0.0) return 0.0;
    double r = x;
    for (int i = 0; i < 16; i++) r = 0.5 * (r + x / r);
    return r;
}

int system(const char *cmd) { (void)cmd; return -1; }
char *getenv(const char *name) { (void)name; return NULL; }
int atexit(void (*fn)(void)) { (void)fn; return 0; }

double atof(const char *s) {
    double v = 0.0, frac = 0.0, div = 1.0, sign = 1.0;
    while (isspace(*s)) s++;
    if (*s == '-') { sign = -1.0; s++; }
    else if (*s == '+') s++;
    while (isdigit(*s)) { v = v * 10.0 + (*s - '0'); s++; }
    if (*s == '.') {
        s++;
        while (isdigit(*s)) {
            frac = frac * 10.0 + (*s - '0');
            div *= 10.0;
            s++;
        }
    }
    return sign * (v + frac / div);
}

void qsort(void *base, size_t n, size_t sz, int (*cmp)(const void *, const void *)) {
    uint8_t *b = (uint8_t *)base;
    for (size_t i = 1; i < n; i++) {
        for (size_t j = i; j > 0; j--) {
            uint8_t *p1 = b + (j - 1) * sz;
            uint8_t *p2 = b + j * sz;
            if (cmp(p1, p2) <= 0) break;
            for (size_t k = 0; k < sz; k++) {
                uint8_t t = p1[k]; p1[k] = p2[k]; p2[k] = t;
            }
        }
    }
}

/* --- 64-bit division helpers for 32-bit x86 (-nostdlib) --- */
uint64_t __udivdi3(uint64_t n, uint64_t d) {
    uint64_t q = 0, r = 0;
    if (d == 0) return 0;
    for (int i = 63; i >= 0; i--) {
        r = (r << 1) | ((n >> i) & 1ULL);
        if (r >= d) {
            r -= d;
            q |= (1ULL << i);
        }
    }
    return q;
}

uint64_t __umoddi3(uint64_t n, uint64_t d) {
    uint64_t r = 0;
    if (d == 0) return 0;
    for (int i = 63; i >= 0; i--) {
        r = (r << 1) | ((n >> i) & 1ULL);
        if (r >= d) r -= d;
    }
    return r;
}

int64_t __divdi3(int64_t a, int64_t b) {
    int neg = 0;
    uint64_t ua = (uint64_t)a, ub = (uint64_t)b;
    if (a < 0) { ua = -ua; neg ^= 1; }
    if (b < 0) { ub = -ub; neg ^= 1; }
    uint64_t q = __udivdi3(ua, ub);
    return neg ? -(int64_t)q : (int64_t)q;
}

int64_t __moddi3(int64_t a, int64_t b) {
    int neg = (a < 0);
    uint64_t ua = a < 0 ? -(uint64_t)a : (uint64_t)a;
    uint64_t ub = b < 0 ? -(uint64_t)b : (uint64_t)b;
    uint64_t r = __umoddi3(ua, ub);
    return neg ? -(int64_t)r : (int64_t)r;
}
/* --- Additional C99 / stdio / ctype helpers --- */
void *stdin = NULL;
void *stdout = NULL;
void *stderr = NULL;

int isprint(int c) { return c >= 32 && c <= 126; }
int ispunct(int c) { return isprint(c) && !((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == ' '); }

char *strncat(char *dst, const char *src, size_t n) {
    char *r = dst;
    while (*dst) dst++;
    while (n-- && *src) *dst++ = *src++;
    *dst = 0;
    return r;
}

unsigned long strtoul(const char *s, char **endp, int base) {
    return (unsigned long)strtol(s, endp, base);
}

int feof(void *fp) {
    SPHERA_FILE *f = (SPHERA_FILE *)fp;
    if (!f) return 1;
    return f->pos >= f->size;
}

int ferror(void *fp) {
    (void)fp;
    return 0;
}

int fgetc(void *fp) {
    SPHERA_FILE *f = (SPHERA_FILE *)fp;
    if (!f || f->pos >= f->size) return -1;
    return (unsigned char)f->data[f->pos++];
}

char *fgets(char *s, int size, void *fp) {
    SPHERA_FILE *f = (SPHERA_FILE *)fp;
    if (!f || !s || size <= 0 || f->pos >= f->size) return NULL;
    int i = 0;
    while (i < size - 1 && f->pos < f->size) {
        char c = (char)f->data[f->pos++];
        s[i++] = c;
        if (c == '\n') break;
    }
    s[i] = 0;
    return i > 0 ? s : NULL;
}