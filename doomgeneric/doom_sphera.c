/*
 * doom_sphera.c - Standalone DOOM.SPH platform layer for SpheraOS/32
 * Loaded at 0x1000000 (SPH1), uses VGA 320x200x256 Mode 13h (0xA0000).
 */

#include <stdint.h>
#include <stddef.h>
#include "doomgeneric.h"
#include "doomkeys.h"

void doom_sph_main(void);

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint16_t hdr_size;
    uint32_t entry;
    uint32_t load_addr;
    uint32_t img_size;
    uint32_t mem_size;
    uint32_t flags;
    uint32_t chksum;
} __attribute__((packed)) sph_header_t;

__attribute__((section(".header")))
sph_header_t sph_header = {
    0x31504853,                         /* 'SPH1' */
    1,                                  /* version */
    32,                                 /* hdr_size */
    0,                                  /* entry (patched by build_doom.sh) */
    0x1000000,                          /* load_addr */
    0,                                  /* img_size (patched by build_doom.sh) */
    0,                                  /* mem_size (patched by build_doom.sh) */
    0,                                  /* flags */
    0                                   /* chksum */
};

/* --- SpheraOS int 0x60 syscalls --- */
static inline void sys_exit(void) {
    __asm__ volatile("int $0x60" : : "a"(0) : "memory");
    for (;;) {}
}

static inline void sys_print(const char *s) {
    __asm__ volatile("int $0x60" : : "a"(2), "b"(s) : "memory");
}

#define LOG_CAP 1536
static char log_buf[LOG_CAP + 1];
static int log_len = 0;

static void log_append(const char *s) {
    if (!s) return;
    while (*s) {
        if (log_len >= LOG_CAP) {
            for (int i = 0; i < LOG_CAP - 512; i++) {
                log_buf[i] = log_buf[i + 512];
            }
            log_len = LOG_CAP - 512;
        }
        log_buf[log_len++] = *s++;
    }
    log_buf[log_len] = 0;
}

void sys_print_pub(const char *s) {
    log_append(s);
    sys_print(s);
}

static inline void sys_sleep(int ms) {
    __asm__ volatile("int $0x60" : : "a"(7), "b"(ms) : "memory");
}

static inline void sys_video(int mode) {
    __asm__ volatile("int $0x60" : : "a"(8), "b"(mode) : "memory");
}

static inline int sys_key(void) {
    int ret;
    __asm__ volatile("int $0x60" : "=a"(ret) : "a"(11) : "memory");
    return ret;
}

int sys_readfile_pub(const char *name, void *buf, int max) {
    int ret;
    __asm__ volatile("int $0x60" : "=a"(ret) : "a"(15), "b"(name), "c"(buf), "d"(max) : "memory");
    return ret;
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

/* --- Heap (0x3A00000 .. 0x5A00000, 32 MiB) --- */
static uint32_t heap_ptr = 0x3A00000;

void *malloc(size_t sz) {
    sz = (sz + 15) & ~15U;
    if (heap_ptr + sz > 0x5A00000) return NULL;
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

/* --- Key mapping --- */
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
    if (k == ' ') return KEY_USE;
    if (k == 'f' || k == 'F') return KEY_FIRE;
    if (k >= 'A' && k <= 'Z') return k + 32;
    return k;
}

/* --- doomgeneric callbacks --- */
static volatile int in_gfx = 0;
static int use_playpal = 0;
static uint8_t pal_rgb[256][3];
static uint8_t rgb555_lut[32768]; /* 32x32x32 -> nearest PLAYPAL index */

static uint32_t rd_le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int load_playpal_from_wad(void) {
    const uint8_t *wad = (const uint8_t *)0x2200000;
    if (!((wad[0] == 'I' || wad[0] == 'P') && wad[1] == 'W' && wad[2] == 'A' && wad[3] == 'D')) {
        return 0;
    }
    uint32_t numlumps = rd_le32(wad + 4);
    uint32_t dirofs = rd_le32(wad + 8);
    if (numlumps == 0 || numlumps > 16384 || dirofs >= 0x1800000) {
        return 0;
    }
    for (uint32_t i = 0; i < numlumps; i++) {
        const uint8_t *ent = wad + dirofs + i * 16;
        if (ent[8] == 'P' && ent[9] == 'L' && ent[10] == 'A' && ent[11] == 'Y' &&
            ent[12] == 'P' && ent[13] == 'A' && ent[14] == 'L' && ent[15] == 0) {
            uint32_t fpos = rd_le32(ent + 0);
            uint32_t fsz  = rd_le32(ent + 4);
            if (fsz < 768 || fpos + 768 > 0x1800000) return 0;
            const uint8_t *pal = wad + fpos;
            outb(0x3C8, 0);
            for (int c = 0; c < 256; c++) {
                uint8_t r = pal[c * 3 + 0];
                uint8_t g = pal[c * 3 + 1];
                uint8_t b = pal[c * 3 + 2];
                pal_rgb[c][0] = r;
                pal_rgb[c][1] = g;
                pal_rgb[c][2] = b;
                outb(0x3C9, (uint8_t)(r >> 2));
                outb(0x3C9, (uint8_t)(g >> 2));
                outb(0x3C9, (uint8_t)(b >> 2));
            }
            /* Build fast RGB555 -> nearest PLAYPAL index lookup table */
            for (int ri = 0; ri < 32; ri++) {
                int r = (ri << 3) | (ri >> 2);
                for (int gi = 0; gi < 32; gi++) {
                    int g = (gi << 3) | (gi >> 2);
                    for (int bi = 0; bi < 32; bi++) {
                        int b = (bi << 3) | (bi >> 2);
                        int best_c = 0;
                        int best_d = 0x7FFFFFFF;
                        for (int c = 0; c < 256; c++) {
                            int dr = r - (int)pal_rgb[c][0];
                            int dg = g - (int)pal_rgb[c][1];
                            int db = b - (int)pal_rgb[c][2];
                            /* Weighted perceptual distance */
                            int d = dr * dr * 3 + dg * dg * 4 + db * db * 2;
                            if (d < best_d) {
                                best_d = d;
                                best_c = c;
                                if (d == 0) break;
                            }
                        }
                        rgb555_lut[(ri << 10) | (gi << 5) | bi] = (uint8_t)best_c;
                    }
                }
            }
            return 1;
        }
    }
    return 0;
}

static void enter_gfx_once(void) {
    if (in_gfx) return;
    sys_video(1); /* Enter 320x200x256 Mode 13h */
    in_gfx = 1;
    if (load_playpal_from_wad()) {
        use_playpal = 1;
        return;
    }
    /* Fallback: 6x6x6 RGB palette in VGA DAC 16..231 */
    use_playpal = 0;
    outb(0x3C8, 16);
    for (int r = 0; r < 6; r++) {
        for (int g = 0; g < 6; g++) {
            for (int b = 0; b < 6; b++) {
                outb(0x3C9, (uint8_t)(r * 12));
                outb(0x3C9, (uint8_t)(g * 12));
                outb(0x3C9, (uint8_t)(b * 12));
            }
        }
    }
}

void DG_Init(void) {
    /* Defer Mode 13h until first DG_DrawFrame() so startup logs stay visible */
}

void DG_DrawFrame(void) {
    enter_gfx_once();
    volatile uint8_t *vga = (volatile uint8_t *)0xA0000;
    if (!DG_ScreenBuffer) return;
    if (use_playpal) {
        for (int i = 0; i < 320 * 200; i++) {
            uint32_t px = DG_ScreenBuffer[i];
            uint32_t idx = ((px >> 9) & 0x7C00U) | ((px >> 6) & 0x03E0U) | ((px >> 3) & 0x001FU);
            vga[i] = rgb555_lut[idx];
        }
    } else {
        for (int i = 0; i < 320 * 200; i++) {
            uint32_t px = DG_ScreenBuffer[i];
            uint8_t r = (px >> 16) & 0xFF;
            uint8_t g = (px >> 8) & 0xFF;
            uint8_t b = px & 0xFF;
            vga[i] = (uint8_t)(16 + (r * 5 / 255) * 36 + (g * 5 / 255) * 6 + (b * 5 / 255));
        }
    }
}

void DG_SleepMs(uint32_t ms) {
    sys_sleep((int)ms);
}

uint32_t DG_GetTicksMs(void) {
    return (uint32_t)((rdtsc() - tsc_start) / tsc_per_ms);
}

int DG_GetKey(int *pressed, unsigned char *doomKey) {
    static uint32_t release_at[256];
    uint32_t now = DG_GetTicksMs();

    for (;;) {
        int k = sys_key();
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
    if (in_gfx) {
        sys_video(0);
        in_gfx = 0;
        if (log_len > 0) {
            sys_print(log_buf);
        }
    }
    sys_print("\nDOOM exited.\n");
    sys_exit();
}

__attribute__((section(".entry")))
void doom_sph_main(void) {
    __asm__ volatile("clts\nfninit");
    sys_print("DOOM: starting...\n");
    calibrate_tsc();
    static char *argv[] = { "doom", "-iwad", "DOOM1.WAD", "-nosound", "-nomusic", NULL };
    doomgeneric_Create(5, argv);
    for (;;) {
        doomgeneric_Tick();
    }
}