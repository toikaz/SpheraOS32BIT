/*
 * doom_app.c - Windowed DOOM.APP platform layer for SpheraOS/32 GUI
 * Loaded at 0x0A000000 by GUI.SPH (.APP slot), renders 320x200x8bpp into window backbuf.
 */

#include <stdint.h>
#include <stddef.h>
#include "doomgeneric.h"
#include "doomkeys.h"

extern char __bss_start[];
extern char __bss_end[];

#define APP_FN_INIT 0
#define APP_FN_KEY  1
#define APP_FN_DRAW 2

/* --- Forward declarations --- */
void doom_app_dispatch(int fn, int key, uint32_t *ctx);

/*
 * Must sit at exact offset 0 of DOOM.APP (0x0A000000).
 * GUI.SPH calls offset 0 with: EDI = fn, EBX = key, ESI = app_ctx.
 */
__attribute__((section(".entry"), naked))
void doom_app_entry(void) {
    __asm__ volatile(
        "pushl %%esi\n\t"
        "pushl %%ebx\n\t"
        "pushl %%edi\n\t"
        "call _doom_app_dispatch\n\t"
        "addl $12, %%esp\n\t"
        "ret\n\t"
        : : : "memory"
    );
}

/* --- Minimal setjmp/longjmp for safe doom_abort() --- */
typedef uint32_t jmp_buf_t[6]; /* ebx, esi, edi, ebp, esp, eip */
static jmp_buf_t abort_jmp;
static volatile int abort_jmp_armed = 0;

static __attribute__((noinline)) int my_setjmp(jmp_buf_t env) {
    int ret;
    __asm__ volatile(
        "movl %%ebx, 0(%1)\n\t"
        "movl %%esi, 4(%1)\n\t"
        "movl %%edi, 8(%1)\n\t"
        "movl %%ebp, 12(%1)\n\t"
        "leal 4(%%esp), %%eax\n\t"
        "movl %%eax, 16(%1)\n\t"
        "movl $1f, 20(%1)\n\t"
        "xorl %0, %0\n\t"
        "1:\n\t"
        : "=&a"(ret)
        : "d"(env)
        : "memory"
    );
    return ret;
}

static __attribute__((noreturn, noinline)) void my_longjmp(jmp_buf_t env) {
    __asm__ volatile(
        "movl 0(%0), %%ebx\n\t"
        "movl 4(%0), %%esi\n\t"
        "movl 8(%0), %%edi\n\t"
        "movl 12(%0), %%ebp\n\t"
        "movl 16(%0), %%esp\n\t"
        "movl $1, %%eax\n\t"
        "jmp *20(%0)\n\t"
        :
        : "d"(env)
        : "memory"
    );
    for (;;) {}
}

/* --- SpheraOS int 0x60 syscalls --- */
static inline void sys_print(const char *s) {
    __asm__ volatile("int $0x60" : : "a"(2), "b"(s) : "memory");
}

static inline void sys_sleep(int ms) {
    __asm__ volatile("int $0x60" : : "a"(7), "b"(ms) : "memory");
}

int sys_readfile_pub(const char *name, void *buf, int max) {
    int ret;
    __asm__ volatile("int $0x60" : "=a"(ret) : "a"(15), "b"(name), "c"(buf), "d"(max) : "memory");
    return ret;
}

void sys_print_pub(const char *s) {
    (void)s; /* Suppress console text output while running inside GUI window */
}

static inline void outb(uint16_t port, uint8_t val) {
    __asm__ volatile("outb %0, %1" : : "a"(val), "Nd"(port));
}

static inline uint64_t rdtsc(void) {
    uint32_t lo, hi;
    __asm__ volatile("rdtsc" : "=a"(lo), "=d"(hi));
    return ((uint64_t)hi << 32) | lo;
}

/* --- Timing (calibrated rdtsc) --- */
static uint64_t tsc_start = 0;
static uint32_t tsc_per_ms = 1000000;

static void calibrate_tsc(void) {
    uint64_t t0 = rdtsc();
    sys_sleep(50);
    uint64_t t1 = rdtsc();
    uint32_t diff = (uint32_t)((t1 - t0) / 50);
    if (diff > 1000) tsc_per_ms = diff;
    tsc_start = rdtsc();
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

/* --- Key queue fed by APP_FN_KEY --- */
#define KEY_Q_SIZE 32
static int key_q[KEY_Q_SIZE];
static int key_q_head = 0;
static int key_q_tail = 0;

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

extern int key_fire;
extern int key_use;

static int map_key(int k) {
    if (k == 0x148 || k == 'w' || k == 'W') return KEY_UPARROW;
    if (k == 0x150 || k == 's' || k == 'S') return KEY_DOWNARROW;
    if (k == 0x14B || k == 'a' || k == 'A') return KEY_LEFTARROW;
    if (k == 0x14D || k == 'd' || k == 'D') return KEY_RIGHTARROW;
    if (k == 'q' || k == 'Q') return KEY_STRAFE_L;
    if (k == 'e' || k == 'E') return KEY_STRAFE_R;
    if (k == 13 || k == 10) return KEY_ENTER;
    if (k == 27) return KEY_ESCAPE;
    if (k == 9) return KEY_TAB;
    if (k == ' ') return key_use;
    if (k == 'f' || k == 'F') return key_fire;
    if (k >= 'A' && k <= 'Z') return k + 32;
    return k;
}

/* --- 8bpp frame buffer & palette (DAC 16..231, preserving GUI 0..15 & 232..255) --- */
static uint8_t frame_buf[320 * 200];
static volatile int pal_loaded = 0;
static volatile int doom_ready = 0;
static volatile int doom_stopped = 0;
static int use_playpal = 0;
static uint8_t pal216[216][3];
static uint8_t rgb555_lut[32768];

static uint32_t rd_le32_app(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int load_playpal216_from_wad(void) {
    const uint8_t *wad = (const uint8_t *)0x2200000;
    if (!((wad[0] == 'I' || wad[0] == 'P') && wad[1] == 'W' && wad[2] == 'A' && wad[3] == 'D')) {
        return 0;
    }
    uint32_t numlumps = rd_le32_app(wad + 4);
    uint32_t dirofs = rd_le32_app(wad + 8);
    if (numlumps == 0 || numlumps > 16384 || dirofs >= 0x1800000) {
        return 0;
    }
    for (uint32_t i = 0; i < numlumps; i++) {
        const uint8_t *ent = wad + dirofs + i * 16;
        if (ent[8] == 'P' && ent[9] == 'L' && ent[10] == 'A' && ent[11] == 'Y' &&
            ent[12] == 'P' && ent[13] == 'A' && ent[14] == 'L' && ent[15] == 0) {
            uint32_t fpos = rd_le32_app(ent + 0);
            uint32_t fsz  = rd_le32_app(ent + 4);
            if (fsz < 768 || fpos + 768 > 0x1800000) return 0;
            const uint8_t *pal = wad + fpos;

            /* Pick best 216 distinct colors from 256-entry PLAYPAL via greedy farthest-point */
            uint8_t picked[256];
            for (int c = 0; c < 256; c++) picked[c] = 0;
            /* Always keep index 0 (black) */
            picked[0] = 1;
            pal216[0][0] = pal[0];
            pal216[0][1] = pal[1];
            pal216[0][2] = pal[2];
            for (int k = 1; k < 216; k++) {
                int best_c = -1;
                int best_min_d = -1;
                for (int c = 0; c < 256; c++) {
                    if (picked[c]) continue;
                    int r = (int)pal[c * 3 + 0];
                    int g = (int)pal[c * 3 + 1];
                    int b = (int)pal[c * 3 + 2];
                    int min_d = 0x7FFFFFFF;
                    for (int j = 0; j < k; j++) {
                        int dr = r - (int)pal216[j][0];
                        int dg = g - (int)pal216[j][1];
                        int db = b - (int)pal216[j][2];
                        int d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
                        if (d < min_d) min_d = d;
                    }
                    if (min_d > best_min_d) {
                        best_min_d = min_d;
                        best_c = c;
                    }
                }
                if (best_c < 0) best_c = k;
                picked[best_c] = 1;
                pal216[k][0] = pal[best_c * 3 + 0];
                pal216[k][1] = pal[best_c * 3 + 1];
                pal216[k][2] = pal[best_c * 3 + 2];
            }

            /* Program VGA DAC 16..231 (keeps 0..15 GUI + 232..255 macOS theme intact) */
            outb(0x3C8, 16);
            for (int k = 0; k < 216; k++) {
                outb(0x3C9, (uint8_t)(pal216[k][0] >> 2));
                outb(0x3C9, (uint8_t)(pal216[k][1] >> 2));
                outb(0x3C9, (uint8_t)(pal216[k][2] >> 2));
            }

            /* Build fast RGB555 -> DAC index (16..231) LUT */
            for (int ri = 0; ri < 32; ri++) {
                int r = (ri << 3) | (ri >> 2);
                for (int gi = 0; gi < 32; gi++) {
                    int g = (gi << 3) | (gi >> 2);
                    for (int bi = 0; bi < 32; bi++) {
                        int b = (bi << 3) | (bi >> 2);
                        int best_k = 0;
                        int best_d = 0x7FFFFFFF;
                        for (int k = 0; k < 216; k++) {
                            int dr = r - (int)pal216[k][0];
                            int dg = g - (int)pal216[k][1];
                            int db = b - (int)pal216[k][2];
                            int d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
                            if (d < best_d) {
                                best_d = d;
                                best_k = k;
                                if (d == 0) break;
                            }
                        }
                        rgb555_lut[(ri << 10) | (gi << 5) | bi] = (uint8_t)(16 + best_k);
                    }
                }
            }
            return 1;
        }
    }
    return 0;
}

static void load_pal_once(void) {
    if (pal_loaded) return;
    pal_loaded = 1;
    if (load_playpal216_from_wad()) {
        use_playpal = 1;
        return;
    }
    /* Fallback: 6x6x6 RGB cube into VGA DAC 16..231 */
    use_playpal = 0;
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

/* --- doomgeneric callbacks --- */
void DG_Init(void) {
    /* Nothing needed: GUI.SPH already manages 320x200x8bpp window buffer */
}

void DG_DrawFrame(void) {
    load_pal_once();
    if (!DG_ScreenBuffer) return;
    if (use_playpal) {
        for (int i = 0; i < 320 * 200; i++) {
            uint32_t px = DG_ScreenBuffer[i];
            uint32_t idx = ((px >> 9) & 0x7C00U) | ((px >> 6) & 0x03E0U) | ((px >> 3) & 0x001FU);
            frame_buf[i] = rgb555_lut[idx];
        }
    } else {
        for (int i = 0; i < 320 * 200; i++) {
            uint32_t px = DG_ScreenBuffer[i];
            uint8_t r = (px >> 16) & 0xFF;
            uint8_t g = (px >> 8) & 0xFF;
            uint8_t b = px & 0xFF;
            frame_buf[i] = (uint8_t)(16 + ((r * 5 + 127) / 255) * 36 + ((g * 5 + 127) / 255) * 6 + ((b * 5 + 127) / 255));
        }
    }
}

void DG_SleepMs(uint32_t ms) {
    /* Non-blocking inside GUI.SPH event loop */
    (void)ms;
}

uint32_t DG_GetTicksMs(void) {
    return (uint32_t)((rdtsc() - tsc_start) / tsc_per_ms);
}

int DG_GetKey(int *pressed, unsigned char *doomKey) {
    static uint32_t release_at[256];
    uint32_t now = DG_GetTicksMs();

    for (;;) {
        int k = pop_raw_key();
        if (k == -1 || k == 0) break;
        unsigned char dk = (unsigned char)map_key(k);
        int was_down = (release_at[dk] != 0);
        release_at[dk] = now + 180;
        if (release_at[dk] == 0) release_at[dk] = 1;
        if (!was_down) {
            *pressed = 1;
            *doomKey = dk;
            return 1;
        }
    }

    for (int i = 0; i < 256; i++) {
        if (release_at[i] != 0 && (int32_t)(now - release_at[i]) >= 0) {
            release_at[i] = 0;
            *pressed = 0;
            *doomKey = (unsigned char)i;
            return 1;
        }
    }

    return 0;
}

void DG_SetWindowTitle(const char *title) { (void)title; }

void doom_abort(void) {
    doom_stopped = 1;
    if (abort_jmp_armed) {
        abort_jmp_armed = 0;
        my_longjmp(abort_jmp);
    }
}

static void doom_app_init(void) {
    /* Zero .bss because GUI.SPH API_READFILE does not clear BSS for .APP */
    for (char *p = __bss_start; p < __bss_end; p++) {
        *p = 0;
    }
    heap_ptr = 0x03A00000;
    __asm__ volatile("clts\nfninit");
    calibrate_tsc();

    if (my_setjmp(abort_jmp) == 0) {
        abort_jmp_armed = 1;
        static char *argv[] = { "doom", "-iwad", "DOOM1.WAD", "-nosound", "-nomusic", NULL };
        doomgeneric_Create(5, argv);
        abort_jmp_armed = 0;
        doom_ready = 1;
    } else {
        abort_jmp_armed = 0;
        doom_ready = 0;
        doom_stopped = 1;
    }
}

static void doom_app_draw(uint32_t *ctx) {
    if (!ctx) return;
    uint32_t w = ctx[2];
    uint32_t h = ctx[3];
    uint8_t *backbuf = (uint8_t *)ctx[4];
    if (!backbuf) return;

    if (doom_ready && !doom_stopped) {
        if (my_setjmp(abort_jmp) == 0) {
            abort_jmp_armed = 1;
            doomgeneric_Tick();
            abort_jmp_armed = 0;
        } else {
            abort_jmp_armed = 0;
            doom_stopped = 1;
        }
    }

    if (w > 320) w = 320;
    if (h > 200) h = 200;

    if (doom_stopped) {
        /* Red screen indicator if DOOM1.WAD missing or Doom exited */
        for (uint32_t y = 0; y < h; y++) {
            uint8_t *dst = backbuf + y * 320;
            for (uint32_t x = 0; x < w; x++) dst[x] = 4;
        }
        return;
    }

    for (uint32_t y = 0; y < h; y++) {
        uint8_t *dst = backbuf + y * 320;
        uint8_t *src = frame_buf + y * 320;
        for (uint32_t x = 0; x < w; x++) {
            dst[x] = src[x];
        }
    }
}

void doom_app_dispatch(int fn, int key, uint32_t *ctx) {
    if (fn == APP_FN_INIT) {
        doom_app_init();
    } else if (fn == APP_FN_KEY) {
        push_raw_key(key);
    } else if (fn == APP_FN_DRAW) {
        doom_app_draw(ctx);
    }
}
