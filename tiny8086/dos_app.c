/*
 * dos_app.c - Windowed DOS.APP platform layer for 8086tiny on SpheraOS/32 GUI
 * Linked at 0x18000000 (GUI.SPH .APP slot), renders 80x25 text (4x8 font) and
 * SDL graphics modes into 320x200x8bpp backbuf.
 */

#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <time.h>
#include <sys/timeb.h>
#include <fcntl.h>
#include <unistd.h>
#include "SDL.h"

extern char __bss_start[];
extern char __bss_end[];

extern int tiny86_main(int argc, char **argv);

#define APP_FN_INIT 0
#define APP_FN_KEY  1
#define APP_FN_DRAW 2

void dos_app_dispatch(int fn, int key, uint32_t *ctx);
static void maybe_yield(void);

/*
 * Must sit at exact offset 0 of DOS.APP (0x18000000).
 * GUI.SPH calls offset 0 with: EDI = fn, EBX = key, ESI = app_ctx.
 */
__attribute__((section(".entry"), naked))
void dos_app_entry(void) {
    __asm__ volatile(
        "pushl %%esi\n\t"
        "pushl %%ebx\n\t"
        "pushl %%edi\n\t"
        "call _dos_app_dispatch\n\t"
        "addl $12, %%esp\n\t"
        "ret\n\t"
        : : : "memory"
    );
}

/* --- SpheraOS int 0x60 syscalls --- */
static inline void sys_sleep(int ms) {
    __asm__ volatile("int $0x60" : : "a"(7), "b"(ms) : "memory");
}

int sys_readfile_pub(const char *name, void *buf, int max) {
    int ret;
    __asm__ volatile("int $0x60" : "=a"(ret) : "a"(15), "b"(name), "c"(buf), "d"(max) : "memory");
    return ret;
}

void sys_print_pub(const char *s) {
    (void)s;
}

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint64_t rdtsc(void) {
    uint32_t lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

/* --- Timing --- */
static uint64_t tsc_start = 0;
static uint32_t tsc_per_ms = 1000000;
static uint32_t slice_start_ms = 0;

static void calibrate_tsc(void) {
    uint64_t t0 = rdtsc();
    sys_sleep(50);
    uint64_t t1 = rdtsc();
    uint32_t diff = (uint32_t)((t1 - t0) / 50);
    if (diff > 1000) tsc_per_ms = diff;
    tsc_start = rdtsc();
}

uint32_t SDL_GetTicks(void) {
    return (uint32_t)((rdtsc() - tsc_start) / tsc_per_ms);
}

int ftime(struct timeb *tp) {
    maybe_yield();
    if (!tp) return -1;
    uint32_t ms = SDL_GetTicks();
    tp->time = 1765800000L + (long)(ms / 1000U);
    tp->millitm = (unsigned short)(ms % 1000U);
    tp->timezone = 0;
    tp->dstflag = 0;
    return 0;
}

time_t time(time_t *t) {
    time_t now = 1765800000L + (long)(SDL_GetTicks() / 1000U);
    if (t) *t = now;
    return now;
}

struct tm *localtime(const time_t *t) {
    static struct tm tm_buf;
    uint32_t sec = t ? (uint32_t)(*t % 86400L) : 43200U;
    tm_buf.tm_sec = (int)(sec % 60U);
    tm_buf.tm_min = (int)((sec / 60U) % 60U);
    tm_buf.tm_hour = (int)((sec / 3600U) % 24U);
    tm_buf.tm_mday = 15;
    tm_buf.tm_mon = 11;
    tm_buf.tm_year = 126;
    tm_buf.tm_wday = 2;
    tm_buf.tm_yday = 348;
    tm_buf.tm_isdst = 0;
    return &tm_buf;
}

/* --- Heap (0x03A00000 .. 0x05A00000, 32 MiB) --- */
static uint32_t heap_ptr = 0x03A00000;

void *malloc(size_t sz) {
    sz = (sz + 15) & ~15U;
    if (heap_ptr + sz > 0x05A00000) return NULL;
    void *p = (void *)heap_ptr;
    heap_ptr += sz;
    return p;
}

void free(void *p) { (void)p; }

void *calloc(size_t n, size_t sz) {
    size_t tot = n * sz;
    uint8_t *p = (uint8_t *)malloc(tot);
    if (p) {
        for (size_t i = 0; i < tot; i++) p[i] = 0;
    }
    return p;
}

void *realloc(void *p, size_t sz) {
    void *np = malloc(sz);
    if (np && p) {
        uint8_t *d = (uint8_t *)np;
        uint8_t *s = (uint8_t *)p;
        for (size_t i = 0; i < sz; i++) d[i] = s[i];
    }
    return np;
}

/* --- Coroutine context switch between GUI.SPH and 8086tiny --- */
static uint8_t emu_stack[65536] __attribute__((aligned(16)));
static uint32_t *gui_sp = NULL;
static uint32_t *emu_sp = NULL;
static volatile int emu_started = 0;
static volatile int emu_stopped = 0;
static volatile int has_hd = 0;

__attribute__((naked, noinline))
static void coro_switch(uint32_t **from_sp, uint32_t *to_sp) {
    __asm__ volatile(
        "movl 4(%esp), %eax\n\t"
        "movl 8(%esp), %edx\n\t"
        "pushl %ebp\n\t"
        "pushl %ebx\n\t"
        "pushl %esi\n\t"
        "pushl %edi\n\t"
        "movl %esp, (%eax)\n\t"
        "movl %edx, %esp\n\t"
        "popl %edi\n\t"
        "popl %esi\n\t"
        "popl %ebx\n\t"
        "popl %ebp\n\t"
        "ret\n\t"
    );
}

static void yield_to_gui(void) {
    if (gui_sp) {
        coro_switch(&emu_sp, gui_sp);
    }
}

static void maybe_yield(void) {
    if (gui_sp && (uint32_t)(SDL_GetTicks() - slice_start_ms) >= 15U) {
        yield_to_gui();
    }
}

void doom_abort(void) {
    emu_stopped = 1;
    for (;;) {
        yield_to_gui();
    }
}

static void emu_trampoline(void) {
    static char *argv_fd[] = { "8086tiny", "bios", "fd.img", NULL };
    static char *argv_hd[] = { "8086tiny", "bios", "fd.img", "hd.img", NULL };
    if (has_hd) {
        tiny86_main(4, argv_hd);
    } else {
        tiny86_main(3, argv_fd);
    }
    emu_stopped = 1;
    for (;;) {
        yield_to_gui();
    }
}

static void coro_init(void (*entry)(void)) {
    uint32_t *sp = (uint32_t *)(emu_stack + sizeof(emu_stack));
    *--sp = (uint32_t)entry;
    *--sp = 0;
    *--sp = 0;
    *--sp = 0;
    *--sp = 0;
    emu_sp = sp;
}

/* --- Key queue fed by APP_FN_KEY --- */
#define KEY_Q_SIZE 64
static int key_q[KEY_Q_SIZE];
static int key_q_head = 0;
static int key_q_tail = 0;
static int pending_keyup_sym = 0;
static uint8_t sdl_keystate[512];

static void push_raw_key(int k) {
    int next = (key_q_head + 1) % KEY_Q_SIZE;
    if (next != key_q_tail) {
        key_q[key_q_head] = k;
        key_q_head = next;
    }
}

static int pop_raw_key(void) {
    if (key_q_head == key_q_tail) return -1;
    int k = key_q[key_q_tail];
    key_q_tail = (key_q_tail + 1) % KEY_Q_SIZE;
    return k;
}

/* --- 80x25 ANSI/VT100 text console (rendered with crisp 4x8 font to 320x200) --- */
#define TERM_COLS 80
#define TERM_ROWS 25

static uint8_t term_ch[TERM_ROWS][TERM_COLS];
static uint8_t term_fg[TERM_ROWS][TERM_COLS];
static uint8_t term_bg[TERM_ROWS][TERM_COLS];
static int term_cx = 0, term_cy = 0;
static uint8_t cur_fg = 7, cur_bg = 0;
static int ansi_state = 0; /* 0=normal, 1=ESC, 2=CSI */
static int ansi_params[8];
static int ansi_nparams = 0;
static int ansi_cur_param = 0;
static int ansi_has_digit = 0;

/* Compact 3x5 / 4x8 bitmap font (3 bits wide x 6 rows stored in uint32_t, drawn in 4x8 cell) */
static const uint8_t font4x7[96][7] = {
    {0x0,0x0,0x0,0x0,0x0,0x0,0x0}, /* 32 ' ' */
    {0x2,0x2,0x2,0x2,0x0,0x2,0x0}, /* 33 '!' */
    {0x5,0x5,0x0,0x0,0x0,0x0,0x0}, /* 34 '"' */
    {0x5,0x7,0x5,0x7,0x5,0x0,0x0}, /* 35 '#' */
    {0x2,0x7,0x6,0x3,0x7,0x2,0x0}, /* 36 '$' */
    {0x5,0x1,0x2,0x4,0x5,0x0,0x0}, /* 37 '%' */
    {0x2,0x5,0x2,0x5,0x3,0x0,0x0}, /* 38 '&' */
    {0x2,0x2,0x0,0x0,0x0,0x0,0x0}, /* 39 ''' */
    {0x1,0x2,0x2,0x2,0x1,0x0,0x0}, /* 40 '(' */
    {0x4,0x2,0x2,0x2,0x4,0x0,0x0}, /* 41 ')' */
    {0x0,0x5,0x2,0x5,0x0,0x0,0x0}, /* 42 '*' */
    {0x0,0x2,0x7,0x2,0x0,0x0,0x0}, /* 43 '+' */
    {0x0,0x0,0x0,0x0,0x2,0x4,0x0}, /* 44 ',' */
    {0x0,0x0,0x7,0x0,0x0,0x0,0x0}, /* 45 '-' */
    {0x0,0x0,0x0,0x0,0x2,0x0,0x0}, /* 46 '.' */
    {0x1,0x1,0x2,0x4,0x4,0x0,0x0}, /* 47 '/' */
    {0x7,0x5,0x5,0x5,0x7,0x0,0x0}, /* 48 '0' */
    {0x2,0x6,0x2,0x2,0x7,0x0,0x0}, /* 49 '1' */
    {0x7,0x1,0x7,0x4,0x7,0x0,0x0}, /* 50 '2' */
    {0x7,0x1,0x7,0x1,0x7,0x0,0x0}, /* 51 '3' */
    {0x5,0x5,0x7,0x1,0x1,0x0,0x0}, /* 52 '4' */
    {0x7,0x4,0x7,0x1,0x7,0x0,0x0}, /* 53 '5' */
    {0x7,0x4,0x7,0x5,0x7,0x0,0x0}, /* 54 '6' */
    {0x7,0x1,0x1,0x2,0x2,0x0,0x0}, /* 55 '7' */
    {0x7,0x5,0x7,0x5,0x7,0x0,0x0}, /* 56 '8' */
    {0x7,0x5,0x7,0x1,0x7,0x0,0x0}, /* 57 '9' */
    {0x0,0x2,0x0,0x2,0x0,0x0,0x0}, /* 58 ':' */
    {0x0,0x2,0x0,0x2,0x4,0x0,0x0}, /* 59 ';' */
    {0x1,0x2,0x4,0x2,0x1,0x0,0x0}, /* 60 '<' */
    {0x0,0x7,0x0,0x7,0x0,0x0,0x0}, /* 61 '=' */
    {0x4,0x2,0x1,0x2,0x4,0x0,0x0}, /* 62 '>' */
    {0x7,0x1,0x2,0x0,0x2,0x0,0x0}, /* 63 '?' */
    {0x7,0x5,0x7,0x4,0x7,0x0,0x0}, /* 64 '@' */
    {0x2,0x5,0x7,0x5,0x5,0x0,0x0}, /* 65 'A' */
    {0x6,0x5,0x6,0x5,0x6,0x0,0x0}, /* 66 'B' */
    {0x3,0x4,0x4,0x4,0x3,0x0,0x0}, /* 67 'C' */
    {0x6,0x5,0x5,0x5,0x6,0x0,0x0}, /* 68 'D' */
    {0x7,0x4,0x6,0x4,0x7,0x0,0x0}, /* 69 'E' */
    {0x7,0x4,0x6,0x4,0x4,0x0,0x0}, /* 70 'F' */
    {0x3,0x4,0x5,0x5,0x3,0x0,0x0}, /* 71 'G' */
    {0x5,0x5,0x7,0x5,0x5,0x0,0x0}, /* 72 'H' */
    {0x7,0x2,0x2,0x2,0x7,0x0,0x0}, /* 73 'I' */
    {0x1,0x1,0x1,0x5,0x2,0x0,0x0}, /* 74 'J' */
    {0x5,0x5,0x6,0x5,0x5,0x0,0x0}, /* 75 'K' */
    {0x4,0x4,0x4,0x4,0x7,0x0,0x0}, /* 76 'L' */
    {0x5,0x7,0x7,0x5,0x5,0x0,0x0}, /* 77 'M' */
    {0x5,0x7,0x7,0x7,0x5,0x0,0x0}, /* 78 'N' */
    {0x2,0x5,0x5,0x5,0x2,0x0,0x0}, /* 79 'O' */
    {0x6,0x5,0x6,0x4,0x4,0x0,0x0}, /* 80 'P' */
    {0x2,0x5,0x5,0x7,0x3,0x0,0x0}, /* 81 'Q' */
    {0x6,0x5,0x6,0x5,0x5,0x0,0x0}, /* 82 'R' */
    {0x3,0x4,0x2,0x1,0x6,0x0,0x0}, /* 83 'S' */
    {0x7,0x2,0x2,0x2,0x2,0x0,0x0}, /* 84 'T' */
    {0x5,0x5,0x5,0x5,0x7,0x0,0x0}, /* 85 'U' */
    {0x5,0x5,0x5,0x2,0x2,0x0,0x0}, /* 86 'V' */
    {0x5,0x5,0x7,0x7,0x5,0x0,0x0}, /* 87 'W' */
    {0x5,0x5,0x2,0x5,0x5,0x0,0x0}, /* 88 'X' */
    {0x5,0x5,0x2,0x2,0x2,0x0,0x0}, /* 89 'Y' */
    {0x7,0x1,0x2,0x4,0x7,0x0,0x0}, /* 90 'Z' */
    {0x3,0x2,0x2,0x2,0x3,0x0,0x0}, /* 91 '[' */
    {0x4,0x4,0x2,0x1,0x1,0x0,0x0}, /* 92 '\' */
    {0x6,0x2,0x2,0x2,0x6,0x0,0x0}, /* 93 ']' */
    {0x2,0x5,0x0,0x0,0x0,0x0,0x0}, /* 94 '^' */
    {0x0,0x0,0x0,0x0,0x7,0x0,0x0}, /* 95 '_' */
    {0x4,0x2,0x0,0x0,0x0,0x0,0x0}, /* 96 '`' */
    {0x0,0x3,0x5,0x5,0x3,0x0,0x0}, /* 97 'a' */
    {0x4,0x6,0x5,0x5,0x6,0x0,0x0}, /* 98 'b' */
    {0x0,0x3,0x4,0x4,0x3,0x0,0x0}, /* 99 'c' */
    {0x1,0x3,0x5,0x5,0x3,0x0,0x0}, /* 100 'd' */
    {0x0,0x2,0x7,0x4,0x3,0x0,0x0}, /* 101 'e' */
    {0x1,0x2,0x7,0x2,0x2,0x0,0x0}, /* 102 'f' */
    {0x0,0x3,0x5,0x3,0x1,0x6,0x0}, /* 103 'g' */
    {0x4,0x6,0x5,0x5,0x5,0x0,0x0}, /* 104 'h' */
    {0x2,0x0,0x2,0x2,0x2,0x0,0x0}, /* 105 'i' */
    {0x1,0x0,0x1,0x1,0x5,0x2,0x0}, /* 106 'j' */
    {0x4,0x5,0x6,0x5,0x5,0x0,0x0}, /* 107 'k' */
    {0x2,0x2,0x2,0x2,0x1,0x0,0x0}, /* 108 'l' */
    {0x0,0x7,0x7,0x5,0x5,0x0,0x0}, /* 109 'm' */
    {0x0,0x6,0x5,0x5,0x5,0x0,0x0}, /* 110 'n' */
    {0x0,0x2,0x5,0x5,0x2,0x0,0x0}, /* 111 'o' */
    {0x0,0x6,0x5,0x6,0x4,0x4,0x0}, /* 112 'p' */
    {0x0,0x3,0x5,0x3,0x1,0x1,0x0}, /* 113 'q' */
    {0x0,0x3,0x4,0x4,0x4,0x0,0x0}, /* 114 'r' */
    {0x0,0x3,0x6,0x3,0x6,0x0,0x0}, /* 115 's' */
    {0x2,0x7,0x2,0x2,0x1,0x0,0x0}, /* 116 't' */
    {0x0,0x5,0x5,0x5,0x3,0x0,0x0}, /* 117 'u' */
    {0x0,0x5,0x5,0x2,0x2,0x0,0x0}, /* 118 'v' */
    {0x0,0x5,0x7,0x7,0x5,0x0,0x0}, /* 119 'w' */
    {0x0,0x5,0x2,0x2,0x5,0x0,0x0}, /* 120 'x' */
    {0x0,0x5,0x5,0x3,0x1,0x6,0x0}, /* 121 'y' */
    {0x0,0x7,0x1,0x4,0x7,0x0,0x0}, /* 122 'z' */
    {0x1,0x2,0x4,0x2,0x1,0x0,0x0}, /* 123 '{' */
    {0x2,0x2,0x2,0x2,0x2,0x0,0x0}, /* 124 '|' */
    {0x4,0x2,0x1,0x2,0x4,0x0,0x0}, /* 125 '}' */
    {0x0,0x5,0x2,0x0,0x0,0x0,0x0}, /* 126 '~' */
    {0x7,0x7,0x7,0x7,0x7,0x0,0x0}  /* 127 block */
};

static void term_clear(void) {
    for (int r = 0; r < TERM_ROWS; r++) {
        for (int c = 0; c < TERM_COLS; c++) {
            term_ch[r][c] = ' ';
            term_fg[r][c] = cur_fg;
            term_bg[r][c] = cur_bg;
        }
    }
    term_cx = 0;
    term_cy = 0;
}

static void term_scroll(void) {
    for (int r = 0; r < TERM_ROWS - 1; r++) {
        for (int c = 0; c < TERM_COLS; c++) {
            term_ch[r][c] = term_ch[r + 1][c];
            term_fg[r][c] = term_fg[r + 1][c];
            term_bg[r][c] = term_bg[r + 1][c];
        }
    }
    for (int c = 0; c < TERM_COLS; c++) {
        term_ch[TERM_ROWS - 1][c] = ' ';
        term_fg[TERM_ROWS - 1][c] = cur_fg;
        term_bg[TERM_ROWS - 1][c] = cur_bg;
    }
}

static void term_putc(uint8_t ch) {
    if (ansi_state == 1) {
        if (ch == '[') {
            ansi_state = 2;
            ansi_nparams = 0;
            ansi_cur_param = 0;
            ansi_has_digit = 0;
        } else {
            ansi_state = 0;
        }
        return;
    }
    if (ansi_state == 2) {
        if (ch == '?' || ch == '>' || ch == '=') {
            return;
        }
        if (ch >= '0' && ch <= '9') {
            ansi_cur_param = ansi_cur_param * 10 + (ch - '0');
            ansi_has_digit = 1;
            return;
        }
        if (ch == ';') {
            if (ansi_nparams < 8) ansi_params[ansi_nparams++] = ansi_has_digit ? ansi_cur_param : 0;
            ansi_cur_param = 0;
            ansi_has_digit = 0;
            return;
        }
        if (ansi_has_digit && ansi_nparams < 8) {
            ansi_params[ansi_nparams++] = ansi_cur_param;
        }
        if (ch == 'H' || ch == 'f') {
            int row = (ansi_nparams >= 1 && ansi_params[0] > 0) ? ansi_params[0] - 1 : 0;
            int col = (ansi_nparams >= 2 && ansi_params[1] > 0) ? ansi_params[1] - 1 : 0;
            if (row >= TERM_ROWS) row = TERM_ROWS - 1;
            if (col >= TERM_COLS) col = TERM_COLS - 1;
            term_cy = row;
            term_cx = col;
        } else if (ch == 'J') {
            int mode = (ansi_nparams >= 1) ? ansi_params[0] : 0;
            if (mode == 2) {
                term_clear();
            } else {
                for (int r = term_cy; r < TERM_ROWS; r++) {
                    for (int c = (r == term_cy ? term_cx : 0); c < TERM_COLS; c++) {
                        term_ch[r][c] = ' ';
                        term_fg[r][c] = cur_fg;
                        term_bg[r][c] = cur_bg;
                    }
                }
            }
        } else if (ch == 'K') {
            for (int c = term_cx; c < TERM_COLS; c++) {
                term_ch[term_cy][c] = ' ';
                term_fg[term_cy][c] = cur_fg;
                term_bg[term_cy][c] = cur_bg;
            }
        } else if (ch == 'm') {
            if (ansi_nparams == 0) {
                cur_fg = 7;
                cur_bg = 0;
            }
            for (int i = 0; i < ansi_nparams; i++) {
                int p = ansi_params[i];
                if (p == 0) { cur_fg = 7; cur_bg = 0; }
                else if (p == 1) { cur_fg |= 8; }
                else if (p >= 30 && p <= 37) { cur_fg = (uint8_t)((cur_fg & 8) | (p - 30)); }
                else if (p >= 40 && p <= 47) { cur_bg = (uint8_t)(p - 40); }
                else if (p >= 90 && p <= 97) { cur_fg = (uint8_t)(8 + (p - 90)); }
            }
        }
        ansi_state = 0;
        return;
    }

    if (ch == 27) {
        ansi_state = 1;
        return;
    }
    if (ch == '\r') {
        term_cx = 0;
        return;
    }
    if (ch == '\n') {
        term_cy++;
        if (term_cy >= TERM_ROWS) {
            term_scroll();
            term_cy = TERM_ROWS - 1;
        }
        return;
    }
    if (ch == '\b') {
        if (term_cx > 0) term_cx--;
        return;
    }
    if (ch == '\t') {
        int next = (term_cx + 8) & ~7;
        while (term_cx < next && term_cx < TERM_COLS) term_cx++;
        return;
    }
    if (ch < 32) return;

    term_ch[term_cy][term_cx] = ch;
    term_fg[term_cy][term_cx] = cur_fg;
    term_bg[term_cy][term_cx] = cur_bg;
    term_cx++;
    if (term_cx >= TERM_COLS) {
        term_cx = 0;
        term_cy++;
        if (term_cy >= TERM_ROWS) {
            term_scroll();
            term_cy = TERM_ROWS - 1;
        }
    }
}

/* --- In-RAM POSIX file descriptors (bios, fd.img, hd.img) --- */
#define MAX_RAM_FDS 16

typedef struct {
    uint8_t *data;
    int size;
    int cap;
    int pos;
    int used;
} ram_fd_t;

static ram_fd_t ram_fds[MAX_RAM_FDS];

static int ends_with_ci(const char *s, const char *sfx) {
    int sl = 0, xl = 0;
    while (s[sl]) sl++;
    while (sfx[xl]) xl++;
    if (sl < xl) return 0;
    for (int i = 0; i < xl; i++) {
        char a = s[sl - xl + i];
        char b = sfx[i];
        if (a >= 'A' && a <= 'Z') a += 32;
        if (b >= 'A' && b <= 'Z') b += 32;
        if (a != b) return 0;
    }
    return 1;
}

int open(const char *path, int flags, ...) {
    (void)flags;
    if (!path) return -1;
    int slot = -1;
    for (int i = 3; i < MAX_RAM_FDS; i++) {
        if (!ram_fds[i].used) {
            slot = i;
            break;
        }
    }
    if (slot < 0) return -1;

    int max_cap = 2 * 1024 * 1024;
    if (ends_with_ci(path, "bios")) {
        max_cap = 128 * 1024;
    } else if (ends_with_ci(path, "hd.img") || ends_with_ci(path, ".hdd")) {
        max_cap = 16 * 1024 * 1024;
    }

    uint8_t *buf = (uint8_t *)malloc((size_t)max_cap);
    if (!buf) return -1;

    int n = sys_readfile_pub(path, buf, max_cap);
    if (n <= 0) {
        return -1;
    }

    ram_fds[slot].data = buf;
    ram_fds[slot].size = n;
    ram_fds[slot].cap = max_cap;
    ram_fds[slot].pos = 0;
    ram_fds[slot].used = 1;
    return slot;
}

int close(int fd) {
    if (fd >= 3 && fd < MAX_RAM_FDS && ram_fds[fd].used) {
        ram_fds[fd].used = 0;
    }
    return 0;
}

long lseek(int fd, long offset, int whence) {
    if (fd < 3 || fd >= MAX_RAM_FDS || !ram_fds[fd].used) return -1;
    ram_fd_t *f = &ram_fds[fd];
    long np = f->pos;
    if (whence == SEEK_SET) np = offset;
    else if (whence == SEEK_CUR) np = (long)f->pos + offset;
    else if (whence == SEEK_END) np = (long)f->size + offset;
    if (np < 0) return -1;
    if (np > f->cap) np = f->cap;
    f->pos = (int)np;
    return np;
}

int read(int fd, void *buf, unsigned int count) {
    if (!buf || count == 0) return 0;
    if (fd == 0) {
        maybe_yield();
        uint8_t *d = (uint8_t *)buf;
        unsigned int got = 0;
        while (got < count) {
            int k = pop_raw_key();
            if (k <= 0) break;
            if (k == 10) k = 13;
            if (k < 128) d[got++] = (uint8_t)k;
        }
        return (int)got;
    }
    if (fd < 3 || fd >= MAX_RAM_FDS || !ram_fds[fd].used) return -1;
    ram_fd_t *f = &ram_fds[fd];
    int avail = f->size - f->pos;
    if (avail <= 0) return 0;
    if ((int)count > avail) count = (unsigned int)avail;
    uint8_t *d = (uint8_t *)buf;
    uint8_t *s = f->data + f->pos;
    for (unsigned int i = 0; i < count; i++) d[i] = s[i];
    f->pos += (int)count;
    return (int)count;
}

int write(int fd, const void *buf, unsigned int count) {
    if (fd == 1 || fd == 2) {
        const uint8_t *s = (const uint8_t *)buf;
        for (unsigned int i = 0; i < count; i++) {
            term_putc(s[i]);
        }
        maybe_yield();
        return (int)count;
    }
    if (!buf || count == 0) return 0;
    if (fd < 3 || fd >= MAX_RAM_FDS || !ram_fds[fd].used) return -1;
    ram_fd_t *f = &ram_fds[fd];
    int avail = f->cap - f->pos;
    if (avail <= 0) return 0;
    if ((int)count > avail) count = (unsigned int)avail;
    uint8_t *d = f->data + f->pos;
    const uint8_t *s = (const uint8_t *)buf;
    for (unsigned int i = 0; i < count; i++) d[i] = s[i];
    f->pos += (int)count;
    if (f->pos > f->size) f->size = f->pos;
    return (int)count;
}

/* --- Key translation to SDL --- */
static void translate_key(int k, int *sym_out, uint16_t *mod_out, uint16_t *uni_out) {
    int sym = 0;
    uint16_t mod = KMOD_NONE;
    uint16_t uni = 0;

    if (k == 13 || k == 10) {
        sym = SDLK_RETURN;
        uni = 13;
    } else if (k == 8) {
        sym = SDLK_BACKSPACE;
        uni = 8;
    } else if (k == 9) {
        sym = SDLK_TAB;
        uni = 9;
    } else if (k == 27) {
        sym = SDLK_ESCAPE;
        uni = 27;
    } else if (k == 0x148) {
        sym = SDLK_UP;
    } else if (k == 0x150) {
        sym = SDLK_DOWN;
    } else if (k == 0x14B) {
        sym = SDLK_LEFT;
    } else if (k == 0x14D) {
        sym = SDLK_RIGHT;
    } else if (k == 0x149) {
        sym = SDLK_PAGEUP;
    } else if (k == 0x151) {
        sym = SDLK_PAGEDOWN;
    } else if (k == 0x147) {
        sym = SDLK_HOME;
    } else if (k == 0x14F) {
        sym = SDLK_END;
    } else if (k == 0x152) {
        sym = SDLK_INSERT;
    } else if (k == 0x153) {
        sym = SDLK_DELETE;
        uni = 127;
    } else if (k >= 0x13B && k <= 0x144) {
        sym = SDLK_F1 + (k - 0x13B);
    } else if (k >= 0x20 && k <= 0x7E) {
        uni = (uint16_t)k;
        if (k >= 'A' && k <= 'Z') {
            sym = k + 32;
            mod = KMOD_LSHIFT;
        } else {
            sym = k;
        }
    }

    *sym_out = sym;
    *mod_out = mod;
    *uni_out = uni;
}

/* --- SDL 1.2 minimal stub + 320x200x8bpp framebuffer --- */
static uint8_t frame_buf[320 * 200];
static volatile int pal_loaded = 0;
static volatile int sdl_video_active = 0;

static SDL_PixelFormat sdl_fmt;
static SDL_Surface sdl_surf;
static int sdl_surf_cap = 0;

static void load_pal_once(void) {
    if (pal_loaded) return;
    pal_loaded = 1;
    /* 6x6x6 RGB cube in DAC 16..231 (leaves 0..15 GUI and 232..255 macOS theme intact) */
    outb(0x3C8, 16);
    for (int r = 0; r < 6; r++) {
        for (int g = 0; g < 6; g++) {
            for (int b = 0; b < 6; b++) {
                outb(0x3C9, (uint8_t)((r * 63) / 5));
                outb(0x3C9, (uint8_t)((g * 63) / 5));
                outb(0x3C9, (uint8_t)((b * 63) / 5));
            }
        }
    }
}

static void render_term_to_framebuf(void) {
    load_pal_once();
    /* Map ANSI 0..15 to 5x6x5 cube indices at 96..245 */
    static const uint8_t ansi_pal[16] = {
        16,              /* 0 black (0,0,0) */
        16 + 3*36,       /* 1 red (3,0,0) */
        16 + 3*6,        /* 2 green (0,3,0) */
        16 + 3*36 + 2*6, /* 3 brown/yellow (3,2,0) */
        16 + 3,          /* 4 blue (0,0,3) */
        16 + 3*36 + 3,   /* 5 magenta (3,0,3) */
        16 + 3*6 + 3,    /* 6 cyan (0,3,3) */
        16 + 3*36 + 3*6 + 3, /* 7 light gray (3,3,3) */
        16 + 2*36 + 2*6 + 2, /* 8 dark gray (2,2,2) */
        16 + 5*36,       /* 9 bright red (5,0,0) */
        16 + 5*6,        /* 10 bright green (0,5,0) */
        16 + 5*36 + 5*6, /* 11 bright yellow (5,5,0) */
        16 + 5,          /* 12 bright blue (0,0,5) */
        16 + 5*36 + 5,   /* 13 bright magenta (5,0,5) */
        16 + 5*6 + 5,    /* 14 bright cyan (0,5,5) */
        16 + 215         /* 15 white (5,5,5) */
    };

    for (int r = 0; r < TERM_ROWS; r++) {
        for (int c = 0; c < TERM_COLS; c++) {
            uint8_t ch = term_ch[r][c];
            if (ch < 32 || ch > 127) ch = ' ';
            uint8_t fg = ansi_pal[term_fg[r][c] & 15];
            uint8_t bg = ansi_pal[term_bg[r][c] & 7];
            const uint8_t *glyph = font4x7[ch - 32];
            int bx = c * 4;
            int by = r * 8;

            for (int gy = 0; gy < 8; gy++) {
                uint8_t *dst = frame_buf + (by + gy) * 320 + bx;
                uint8_t bits = (gy < 7) ? glyph[gy] : 0;
                if (r == term_cy && c == term_cx && gy >= 6) {
                    dst[0] = dst[1] = dst[2] = dst[3] = fg;
                } else {
                    dst[0] = (bits & 4) ? fg : bg;
                    dst[1] = (bits & 2) ? fg : bg;
                    dst[2] = (bits & 1) ? fg : bg;
                    dst[3] = bg;
                }
            }
        }
    }
}

static void blit_sdl_to_framebuf(void) {
    if (!sdl_surf.pixels || sdl_surf.w <= 0 || sdl_surf.h <= 0) return;
    load_pal_once();

    int sw = sdl_surf.w;
    int sh = sdl_surf.h;
    int bpp = sdl_fmt.BytesPerPixel;
    uint8_t *base = (uint8_t *)sdl_surf.pixels;
    int pitch = sdl_surf.pitch;

    for (int y = 0; y < 200; y++) {
        int sy0 = (y * sh) / 200;
        int sy1 = ((y + 1) * sh) / 200;
        if (sy1 <= sy0) sy1 = sy0 + 1;
        if (sy1 > sh) sy1 = sh;

        uint8_t *dst = frame_buf + y * 320;
        for (int x = 0; x < 320; x++) {
            int sx0 = (x * sw) / 320;
            int sx1 = ((x + 1) * sw) / 320;
            if (sx1 <= sx0) sx1 = sx0 + 1;
            if (sx1 > sw) sx1 = sw;

            uint32_t r_sum = 0, g_sum = 0, b_sum = 0, cnt = 0;
            for (int sy = sy0; sy < sy1; sy++) {
                uint8_t *row = base + sy * pitch;
                for (int sx = sx0; sx < sx1; sx++) {
                    uint8_t r = 0, g = 0, b = 0;
                    if (bpp == 4) {
                        uint32_t px = ((uint32_t *)row)[sx];
                        r = (px >> 16) & 0xFF;
                        g = (px >> 8) & 0xFF;
                        b = px & 0xFF;
                    } else if (bpp == 2) {
                        uint16_t px = ((uint16_t *)row)[sx];
                        r = (uint8_t)(((px >> 11) & 0x1F) * 255 / 31);
                        g = (uint8_t)(((px >> 5) & 0x3F) * 255 / 63);
                        b = (uint8_t)((px & 0x1F) * 255 / 31);
                    } else if (bpp == 1) {
                        uint8_t px = row[sx];
                        r = g = b = px ? 255 : 0;
                    }
                    r_sum += r;
                    g_sum += g;
                    b_sum += b;
                    cnt++;
                }
            }
            if (cnt == 0) cnt = 1;
            uint32_t r = r_sum / cnt;
            uint32_t g = g_sum / cnt;
            uint32_t b = b_sum / cnt;
            dst[x] = (uint8_t)(16 + ((r * 5 + 127) / 255) * 36 + ((g * 5 + 127) / 255) * 6 + ((b * 5 + 127) / 255));
        }
    }
}

int SDL_Init(Uint32 flags) {
    (void)flags;
    return 0;
}

int SDL_InitSubSystem(Uint32 flags) {
    if (flags & SDL_INIT_VIDEO) sdl_video_active = 1;
    return 0;
}

void SDL_QuitSubSystem(Uint32 flags) {
    if (flags & SDL_INIT_VIDEO) sdl_video_active = 0;
}

void SDL_Quit(void) {
    sdl_video_active = 0;
}

SDL_Surface *SDL_SetVideoMode(int width, int height, int bpp, Uint32 flags) {
    (void)flags;
    if (width <= 0) width = 640;
    if (height <= 0) height = 400;
    if (bpp != 8 && bpp != 16 && bpp != 32) bpp = 32;

    int bytes_pp = bpp / 8;
    int need = width * height * bytes_pp;
    if (need > sdl_surf_cap) {
        sdl_surf.pixels = calloc(1, (size_t)need);
        sdl_surf_cap = need;
    }
    sdl_fmt.BitsPerPixel = (Uint8)bpp;
    sdl_fmt.BytesPerPixel = (Uint8)bytes_pp;
    if (bpp == 32) {
        sdl_fmt.Rmask = 0x00FF0000;
        sdl_fmt.Gmask = 0x0000FF00;
        sdl_fmt.Bmask = 0x000000FF;
    } else if (bpp == 16) {
        sdl_fmt.Rmask = 0xF800;
        sdl_fmt.Gmask = 0x07E0;
        sdl_fmt.Bmask = 0x001F;
    }
    sdl_surf.w = width;
    sdl_surf.h = height;
    sdl_surf.pitch = (Uint16)(width * bytes_pp);
    sdl_surf.format = &sdl_fmt;
    sdl_video_active = 1;
    return &sdl_surf;
}

void SDL_WM_SetCaption(const char *title, const char *icon) {
    (void)title; (void)icon;
}

int SDL_EnableUNICODE(int enable) {
    (void)enable;
    return 1;
}

int SDL_EnableKeyRepeat(int delay, int interval) {
    (void)delay; (void)interval;
    return 0;
}

int SDL_LockSurface(SDL_Surface *surface) {
    (void)surface;
    return 0;
}

void SDL_UnlockSurface(SDL_Surface *surface) {
    (void)surface;
}

int SDL_Flip(SDL_Surface *surface) {
    (void)surface;
    blit_sdl_to_framebuf();
    yield_to_gui();
    return 0;
}

void SDL_UpdateRect(SDL_Surface *surface, Sint32 x, Sint32 y, Uint32 w, Uint32 h) {
    (void)surface; (void)x; (void)y; (void)w; (void)h;
    blit_sdl_to_framebuf();
    yield_to_gui();
}

void SDL_PumpEvents(void) {
    maybe_yield();
}

int SDL_PollEvent(SDL_Event *event) {
    maybe_yield();
    if (!event) return 0;
    for (size_t i = 0; i < sizeof(*event); i++) ((uint8_t *)event)[i] = 0;

    if (pending_keyup_sym != 0) {
        event->type = SDL_KEYUP;
        event->key.state = SDL_RELEASED;
        event->key.keysym.sym = pending_keyup_sym;
        event->key.keysym.mod = KMOD_NONE;
        event->key.keysym.unicode = 0;
        if (pending_keyup_sym < 512) sdl_keystate[pending_keyup_sym] = 0;
        pending_keyup_sym = 0;
        return 1;
    }

    int k = pop_raw_key();
    if (k <= 0) return 0;

    int sym = 0;
    uint16_t mod = 0, uni = 0;
    translate_key(k, &sym, &mod, &uni);
    if (sym == 0 && uni == 0) return 0;

    event->type = SDL_KEYDOWN;
    event->key.state = SDL_PRESSED;
    event->key.keysym.sym = sym;
    event->key.keysym.mod = mod;
    event->key.keysym.unicode = uni;
    if (sym >= 0 && sym < 512) sdl_keystate[sym] = 1;
    pending_keyup_sym = sym;
    return 1;
}

Uint8 *SDL_GetKeyState(int *numkeys) {
    if (numkeys) *numkeys = 512;
    return sdl_keystate;
}

void SDL_Delay(Uint32 ms) {
    (void)ms;
    yield_to_gui();
}

int SDL_OpenAudio(SDL_AudioSpec *desired, SDL_AudioSpec *obtained) {
    (void)desired; (void)obtained;
    return -1;
}

void SDL_PauseAudio(int pause_on) { (void)pause_on; }
void SDL_LockAudio(void) {}
void SDL_UnlockAudio(void) {}
void SDL_CloseAudio(void) {}

/* --- .APP lifecycle --- */
static void dos_app_init(void) {
    for (char *p = __bss_start; p < __bss_end; p++) {
        *p = 0;
    }
    heap_ptr = 0x03A00000;
    __asm__ volatile("clts\nfninit");
    calibrate_tsc();
    term_clear();

    uint8_t probe[512];
    has_hd = (sys_readfile_pub("hd.img", probe, 512) > 0) ? 1 : 0;

    coro_init(emu_trampoline);
    emu_started = 1;
}

static void dos_app_draw(uint32_t *ctx) {
    if (!ctx) return;
    uint32_t w = ctx[2];
    uint32_t h = ctx[3];
    uint8_t *backbuf = (uint8_t *)ctx[4];
    if (!backbuf) return;

    if (emu_started && !emu_stopped) {
        slice_start_ms = SDL_GetTicks();
        coro_switch(&gui_sp, emu_sp);
    }

    if (w > 320) w = 320;
    if (h > 200) h = 200;

    if (emu_stopped) {
        for (uint32_t y = 0; y < h; y++) {
            uint8_t *dst = backbuf + y * 320;
            for (uint32_t x = 0; x < w; x++) dst[x] = 4;
        }
        return;
    }

    if (!sdl_video_active) {
        render_term_to_framebuf();
    }

    for (uint32_t y = 0; y < h; y++) {
        uint8_t *dst = backbuf + y * 320;
        uint8_t *src = frame_buf + y * 320;
        for (uint32_t x = 0; x < w; x++) {
            dst[x] = src[x];
        }
    }
}

void dos_app_dispatch(int fn, int key, uint32_t *ctx) {
    if (fn == APP_FN_INIT) {
        dos_app_init();
    } else if (fn == APP_FN_KEY) {
        push_raw_key(key);
    } else if (fn == APP_FN_DRAW) {
        dos_app_draw(ctx);
    }
}