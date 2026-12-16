/*
 * donut_spg.c - Spinning ASCII Donut for SpheraOS/32 GUI Terminal (.SPG)
 * Compile inside SpheraOS GUI Terminal with TCC.SPG:
 *   run tcc.spg donut_spg.c -o donut.spg
 *   run donut.spg
 */

static unsigned int *spg_ctx = 0;

static void spg_puts(const char *s) {
    if (!spg_ctx || !s) return;
    unsigned int fn = spg_ctx[0];
    __asm__ __volatile__(
        "pushl %%eax\n\t"
        "pushl %%ebx\n\t"
        "pushl %%ecx\n\t"
        "pushl %%edx\n\t"
        "pushl %%esi\n\t"
        "pushl %%edi\n\t"
        "call *%0\n\t"
        "popl %%edi\n\t"
        "popl %%esi\n\t"
        "popl %%edx\n\t"
        "popl %%ecx\n\t"
        "popl %%ebx\n\t"
        "popl %%eax"
        :
        : "r"(fn), "S"(s)
        : "memory", "cc"
    );
}

static void spg_cls(void) {
    if (!spg_ctx) return;
    unsigned int fn = spg_ctx[2];
    __asm__ __volatile__(
        "pushl %%eax\n\t"
        "pushl %%ebx\n\t"
        "pushl %%ecx\n\t"
        "pushl %%edx\n\t"
        "pushl %%esi\n\t"
        "pushl %%edi\n\t"
        "call *%0\n\t"
        "popl %%edi\n\t"
        "popl %%esi\n\t"
        "popl %%edx\n\t"
        "popl %%ecx\n\t"
        "popl %%ebx\n\t"
        "popl %%eax"
        :
        : "r"(fn)
        : "memory", "cc"
    );
}

static int spg_poll_key(void) {
    if (!spg_ctx) return 0;
    unsigned int fn = spg_ctx[4];
    int r;
    __asm__ __volatile__(
        "pushl %%ebx\n\t"
        "pushl %%ecx\n\t"
        "pushl %%edx\n\t"
        "pushl %%esi\n\t"
        "pushl %%edi\n\t"
        "call *%1\n\t"
        "popl %%edi\n\t"
        "popl %%esi\n\t"
        "popl %%edx\n\t"
        "popl %%ecx\n\t"
        "popl %%ebx"
        : "=a"(r)
        : "r"(fn)
        : "memory", "cc"
    );
    return r;
}

static inline void sys_sleep(int ms) {
    __asm__ __volatile__("int $0x60" : : "a"(7), "b"(ms) : "memory", "cc");
}

static inline int dtoi(double d) {
    int res;
    __asm__ __volatile__(
        "fldl %1\n\t"
        "fistpl %0"
        : "=m"(res)
        : "m"(d)
    );
    return res;
}

static double my_sin(double x) {
    const double PI = 3.14159265358979323846;
    const double TWO_PI = 6.28318530717958647692;
    while (x > PI)  x -= TWO_PI;
    while (x < -PI) x += TWO_PI;
    double x2 = x * x;
    return x * (1.0 - x2 / 6.0 * (1.0 - x2 / 20.0 * (1.0 - x2 / 42.0 * (1.0 - x2 / 72.0))));
}

static double my_cos(double x) {
    return my_sin(x + 1.57079632679489661923);
}

#define W 48
#define H 22

static char b[W * H];
static double z[W * H];
static char frame[(W + 1) * H + 1];

int main(void) {
    __asm__ __volatile__("movl %%esi, %0" : "=m"(spg_ctx));

    const char *lum = ".,-~:;=!*#$@";
    double A = 0.0, B = 0.0;
    const double TWO_PI = 6.28318530717958647692;

    spg_cls();

    for (;;) {
        int k = spg_poll_key();
        if (k == 27 || k == 'q' || k == 'Q') break;

        for (int i = 0; i < W * H; i++) {
            b[i] = ' ';
            z[i] = 0.0;
        }

        double cA = my_cos(A), sA = my_sin(A);
        double cB = my_cos(B), sB = my_sin(B);

        for (double j = 0.0; j < 6.28; j += 0.07) {
            double ct = my_cos(j), st = my_sin(j);
            for (double i = 0.0; i < 6.28; i += 0.02) {
                double sp = my_sin(i), cp = my_cos(i);
                double h = ct + 2.0;
                double D = 1.0 / (sp * h * sA + st * cA + 5.0);
                double t = sp * h * cA - st * sA;

                int x = dtoi(24.0 + 19.0 * D * (cp * h * cB - t * sB));
                int y = dtoi(11.0 + 10.5 * D * (cp * h * sB + t * cB));
                int o = x + W * y;
                int N = dtoi(8.0 * ((st * sA - sp * ct * cA) * cB - sp * ct * sA - st * cA - cp * ct * sB));

                if (y >= 0 && y < H && x >= 0 && x < W && D > z[o]) {
                    z[o] = D;
                    b[o] = lum[N > 0 ? (N < 11 ? N : 11) : 0];
                }
            }
        }

        int p = 0;
        for (int row = 0; row < H; row++) {
            for (int col = 0; col < W; col++) {
                frame[p++] = b[row * W + col];
            }
            if (row + 1 < H) frame[p++] = '\n';
        }
        frame[p] = '\0';

        spg_cls();
        spg_puts(frame);

        A += 0.07;
        B += 0.03;
        if (A >= TWO_PI) A -= TWO_PI;
        if (B >= TWO_PI) B -= TWO_PI;
        sys_sleep(25);
    }

    spg_cls();
    return 0;
}