/*
 * dd_tcc.c - Standalone, zero-header dd for SpheraOS/32 TCC.SPG
 *
 * Compile directly INSIDE SpheraOS:
 *   run tcc.spg dd_tcc.c -o dd.sph
 *
 * Run inside SpheraOS:
 *   run dd.sph
 *   dd> if=test.bmp of=out.bmp bs=512 count=4 conv=sync
 *
 * Supported options:
 *   if=FILE  of=FILE  bs=N  ibs=N  obs=N  count=N  skip=N  seek=N
 *   conv=notrunc,sync  status=none|noxfer  --help
 * Suffixes: c=1 w=2 b=512 k=1024 m=1048576
 */

typedef unsigned char  u8;
typedef unsigned int   u32;

/* --- SpheraOS kernel int 0x60 ABI --- */
static void s_putc(char c) {
    __asm__ __volatile__("int $0x60" : : "a"(1), "b"((u32)(u8)c) : "memory");
}

static void s_puts(const char *s) {
    while (s && *s) s_putc(*s++);
}

static int s_getc(void) {
    int c;
    __asm__ __volatile__("int $0x60" : "=a"(c) : "a"(2) : "memory");
    return c;
}

static int s_readfile(const char *name, void *buf, u32 max) {
    int r;
    __asm__ __volatile__("int $0x60" : "=a"(r) : "a"(15), "b"(name), "c"(buf), "d"(max) : "memory");
    return r;
}

static int s_writefile(const char *name, const void *buf, u32 len) {
    int r;
    __asm__ __volatile__("int $0x60" : "=a"(r) : "a"(16), "b"(name), "c"(buf), "d"(len) : "memory");
    return r;
}

static void s_getline(char *buf, int max) {
    int n = 0;
    for (;;) {
        int c = s_getc();
        if (c == '\r' || c == '\n') {
            s_putc('\n');
            break;
        }
        if ((c == 8 || c == 127) && n > 0) {
            n--;
            s_putc('\b');
            s_putc(' ');
            s_putc('\b');
            continue;
        }
        if (c >= 32 && c <= 126 && n + 1 < max) {
            buf[n++] = (char)c;
            s_putc((char)c);
        }
    }
    buf[n] = 0;
}

/* --- Minimal freestanding string/number helpers --- */
static int st_eq(const char *a, const char *b) {
    while (*a && *b && *a == *b) { a++; b++; }
    return (*a == 0 && *b == 0);
}

static int st_starts(const char *s, const char *p) {
    while (*p) {
        if (*s++ != *p++) return 0;
    }
    return 1;
}

static void st_zero(u8 *d, u32 n) {
    for (u32 i = 0; i < n; i++) d[i] = 0;
}

static void s_print_u32(u32 v) {
    char b[12];
    int i = 0;
    if (v == 0) { s_putc('0'); return; }
    while (v) { b[i++] = (char)('0' + (v % 10)); v /= 10; }
    while (i > 0) s_putc(b[--i]);
}

static u32 parse_size(const char *s, int *ok) {
    u32 val = 0;
    int any = 0;
    *ok = 0;
    while (*s >= '0' && *s <= '9') {
        val = val * 10u + (u32)(*s - '0');
        s++;
        any = 1;
    }
    if (!any) return 0;
    while (*s) {
        char c = *s++;
        if (c == 'c' || c == 'C') val *= 1u;
        else if (c == 'w' || c == 'W') val *= 2u;
        else if (c == 'b' || c == 'B') val *= 512u;
        else if (c == 'k' || c == 'K') val *= 1024u;
        else if (c == 'm' || c == 'M') val *= 1048576u;
        else return 0;
    }
    *ok = 1;
    return val;
}

#define MAX_IMG (1024u * 1024u)
static u8 in_buf[MAX_IMG];
static u8 out_buf[MAX_IMG];
static char line[256];
static char *argv_buf[24];

static void print_usage(void) {
    s_puts("Usage: if=FILE of=FILE [bs=N] [ibs=N] [obs=N]\n");
    s_puts("       [count=N] [skip=N] [seek=N] [conv=notrunc,sync]\n");
    s_puts("       [status=none|noxfer]\n");
    s_puts("Suffixes: c=1 w=2 b=512 k=1024 m=1048576\n");
}

int main(void) {
    s_puts("dd (SpheraOS TCC build, max 1 MiB per file)\n");
    s_puts("dd> ");
    s_getline(line, sizeof(line));

    int argc = 0;
    char *p = line;
    while (*p && argc < 24) {
        while (*p == ' ' || *p == '\t') p++;
        if (!*p) break;
        argv_buf[argc++] = p;
        while (*p && *p != ' ' && *p != '\t') p++;
        if (*p) *p++ = 0;
    }

    if (argc == 0) {
        print_usage();
        return 0;
    }

    const char *in_path = 0;
    const char *out_path = 0;
    u32 ibs = 512, obs = 512;
    u32 count = 0, skip = 0, seek = 0;
    int has_count = 0, conv_notrunc = 0, conv_sync = 0;
    int status_none = 0, status_noxfer = 0;

    for (int i = 0; i < argc; i++) {
        const char *a = argv_buf[i];
        int ok = 0;
        if (st_eq(a, "--help") || st_eq(a, "-h")) {
            print_usage();
            return 0;
        } else if (st_starts(a, "if=")) {
            in_path = a + 3;
        } else if (st_starts(a, "of=")) {
            out_path = a + 3;
        } else if (st_starts(a, "bs=")) {
            u32 v = parse_size(a + 3, &ok);
            if (!ok || v == 0) { s_puts("dd: invalid bs\n"); return 1; }
            ibs = v; obs = v;
        } else if (st_starts(a, "ibs=")) {
            u32 v = parse_size(a + 4, &ok);
            if (!ok || v == 0) { s_puts("dd: invalid ibs\n"); return 1; }
            ibs = v;
        } else if (st_starts(a, "obs=")) {
            u32 v = parse_size(a + 4, &ok);
            if (!ok || v == 0) { s_puts("dd: invalid obs\n"); return 1; }
            obs = v;
        } else if (st_starts(a, "count=")) {
            u32 v = parse_size(a + 6, &ok);
            if (!ok) { s_puts("dd: invalid count\n"); return 1; }
            has_count = 1; count = v;
        } else if (st_starts(a, "skip=")) {
            u32 v = parse_size(a + 5, &ok);
            if (!ok) { s_puts("dd: invalid skip\n"); return 1; }
            skip = v;
        } else if (st_starts(a, "seek=")) {
            u32 v = parse_size(a + 5, &ok);
            if (!ok) { s_puts("dd: invalid seek\n"); return 1; }
            seek = v;
        } else if (st_starts(a, "conv=")) {
            const char *c = a + 5;
            while (*c) {
                if (st_starts(c, "notrunc") && (c[7] == ',' || c[7] == 0)) {
                    conv_notrunc = 1; c += 7;
                } else if (st_starts(c, "sync") && (c[4] == ',' || c[4] == 0)) {
                    conv_sync = 1; c += 4;
                } else {
                    s_puts("dd: unsupported conv\n"); return 1;
                }
                if (*c == ',') c++;
            }
        } else if (st_starts(a, "status=")) {
            if (st_eq(a + 7, "none")) status_none = 1;
            else if (st_eq(a + 7, "noxfer")) status_noxfer = 1;
            else { s_puts("dd: unsupported status\n"); return 1; }
        } else {
            s_puts("dd: unknown operand: "); s_puts(a); s_putc('\n');
            return 1;
        }
    }

    if (!in_path || !out_path) {
        s_puts("dd: specify both if= and of=\n");
        return 1;
    }

    int in_sz = s_readfile(in_path, in_buf, MAX_IMG);
    if (in_sz < 0) {
        s_puts("dd: cannot read "); s_puts(in_path); s_putc('\n');
        return 1;
    }

    u32 out_sz = 0;
    if (conv_notrunc) {
        int cur = s_readfile(out_path, out_buf, MAX_IMG);
        if (cur > 0) out_sz = (u32)cur;
    } else {
        st_zero(out_buf, MAX_IMG);
    }

    u32 src_pos = skip * ibs;
    if (src_pos > (u32)in_sz) src_pos = (u32)in_sz;

    u32 dst_pos = seek * obs;
    if (dst_pos > MAX_IMG) { s_puts("dd: seek past 1 MiB\n"); return 1; }

    u32 in_full = 0, in_part = 0, copied = 0;
    for (u32 i = 0; !has_count || i < count; i++) {
        if (src_pos >= (u32)in_sz) break;
        u32 avail = (u32)in_sz - src_pos;
        u32 got = avail < ibs ? avail : ibs;
        if (got == ibs) in_full++; else in_part++;

        u32 put = conv_sync ? ibs : got;
        if (dst_pos + put > MAX_IMG) {
            put = MAX_IMG - dst_pos;
            if (put == 0) break;
        }
        for (u32 j = 0; j < put; j++) {
            out_buf[dst_pos + j] = (j < got) ? in_buf[src_pos + j] : 0;
        }
        src_pos += got;
        dst_pos += put;
        copied += put;
    }

    if (dst_pos > out_sz) out_sz = dst_pos;

    int wr = s_writefile(out_path, out_buf, out_sz);
    if (wr < 0) {
        s_puts("dd: write failed for "); s_puts(out_path); s_putc('\n');
        return 1;
    }

    if (!status_none) {
        s_print_u32(in_full); s_putc('+'); s_print_u32(in_part);
        s_puts(" records in\n");
        u32 out_full = copied / obs;
        u32 out_part = (copied % obs) ? 1u : 0u;
        s_print_u32(out_full); s_putc('+'); s_print_u32(out_part);
        s_puts(" records out\n");
        if (!status_noxfer) {
            s_print_u32(copied); s_puts(" bytes copied\n");
        }
    }
    return 0;
}