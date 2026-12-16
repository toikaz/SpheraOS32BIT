/*
 * donut_console.c - Spinning ASCII Donut for SpheraOS/32 text console (80x25)
 * Compile inside SpheraOS with TCC:
 *   run tcc.sph donut.c -o donut.sph
 *   run donut.sph
 */

static inline void sys_cls(void) {
    __asm__ __volatile__("int $0x60" : : "a"(5) : "memory", "cc");
}

static inline void sys_sleep(int ms) {
    __asm__ __volatile__("int $0x60" : : "a"(7), "b"(ms) : "memory", "cc");
}

static inline int sys_key(void) {
    int r;
    __asm__ __volatile__("int $0x60" : "=a"(r) : "a"(11) : "memory", "cc");
    return r;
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

static char b[80 * 25];
static double z[80 * 25];

int main(void) {
    volatile unsigned short *vga = (volatile unsigned short *)0xB8000;
    const char *lum = ".,-~:;=!*#$@";
    double A = 0.0, B = 0.0;
    const double TWO_PI = 6.28318530717958647692;

    sys_cls();

    for (;;) {
        int k = sys_key();
        if (k == 27 || k == 'q' || k == 'Q') break;

        for (int i = 0; i < 80 * 25; i++) {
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

                int x = dtoi(40.0 + 30.0 * D * (cp * h * cB - t * sB));
                int y = dtoi(12.0 + 15.0 * D * (cp * h * sB + t * cB));
                int o = x + 80 * y;
                int N = dtoi(8.0 * ((st * sA - sp * ct * cA) * cB - sp * ct * sA - st * cA - cp * ct * sB));

                if (y >= 0 && y < 25 && x >= 0 && x < 80 && D > z[o]) {
                    z[o] = D;
                    b[o] = lum[N > 0 ? (N < 11 ? N : 11) : 0];
                }
            }
        }

        for (int i = 0; i < 80 * 25; i++) {
            unsigned char ch = (unsigned char)b[i];
            unsigned char attr = (ch == ' ') ? 0x07 : 0x0E;
            vga[i] = (unsigned short)ch | ((unsigned short)attr << 8);
        }

        A += 0.07;
        B += 0.03;
        if (A >= TWO_PI) A -= TWO_PI;
        if (B >= TWO_PI) B -= TWO_PI;
        sys_sleep(20);
    }

    sys_cls();
    return 0;
}