#include <stdio.h>

#define W 56
#define H 22
#define SCR_SZ 1232
#define OUT_SZ 1255

int isin(int a) {
    a = a & 255;
    if (a < 128) {
        return (4 * a * (128 - a)) / 64;
    }
    a = a - 128;
    return -((4 * a * (128 - a)) / 64);
}

int icos(int a) {
    return isin(a + 64);
}

int main(int argc, char **argv) {
    char *shades;
    char *scr;
    char *out;
    int *zbuf;
    int running;
    int A;
    int B;
    int cA;
    int sA;
    int cB;
    int sB;
    int i;
    int j;
    int ct;
    int st;
    int cp;
    int sp;
    int h;
    int x0;
    int y0;
    int z0;
    int y1;
    int z1;
    int x2;
    int y2;
    int z2;
    int xp;
    int yp;
    int ooz;
    int idx;
    int nx0;
    int ny0;
    int nz0;
    int ny1;
    int nz1;
    int nx2;
    int ny2;
    int L;
    int x;
    int y;
    int pos;

    shades = ".,-~:;=!*#$@";
    scr = (char *)malloc(SCR_SZ);
    out = (char *)malloc(OUT_SZ);
    zbuf = (int *)malloc(SCR_SZ * 4);
    if (!scr) { printf("Out of memory!\n"); return 1; }
    if (!out) { printf("Out of memory!\n"); return 1; }
    if (!zbuf) { printf("Out of memory!\n"); return 1; }

    A = 0;
    B = 0;
    running = 1;

    while (running) {
        if (pollkey() != -1) {
            running = 0;
        }
        if (running) {
            for (i = 0; i < SCR_SZ; i++) {
                scr[i] = ' ';
                zbuf[i] = -32768;
            }

            cA = icos(A);
            sA = isin(A);
            cB = icos(B);
            sB = isin(B);

            for (j = 0; j < 256; j += 6) {
                ct = icos(j);
                st = isin(j);
                for (i = 0; i < 256; i += 3) {
                    cp = icos(i);
                    sp = isin(i);

                    h = ct + 512;
                    x0 = (h * cp) >> 8;
                    y0 = (h * sp) >> 8;
                    z0 = st;

                    y1 = (y0 * cA - z0 * sA) >> 8;
                    z1 = (y0 * sA + z0 * cA) >> 8;

                    x2 = (x0 * cB - y1 * sB) >> 8;
                    y2 = (x0 * sB + y1 * cB) >> 8;
                    z2 = z1 + 1280;

                    if (z2 > 64) {
                        xp = (W / 2) + (38 * x2) / z2;
                        yp = (H / 2) + (19 * y2) / z2;
                        if (xp >= 0) {
                            if (xp < W) {
                                if (yp >= 0) {
                                    if (yp < H) {
                                        ooz = 65536 / z2;
                                        idx = yp * W + xp;
                                        if (ooz > zbuf[idx]) {
                                            zbuf[idx] = ooz;

                                            nx0 = (cp * ct) >> 8;
                                            ny0 = (sp * ct) >> 8;
                                            nz0 = st;

                                            ny1 = (ny0 * cA - nz0 * sA) >> 8;
                                            nz1 = (ny0 * sA + nz0 * cA) >> 8;

                                            nx2 = (nx0 * cB - ny1 * sB) >> 8;
                                            ny2 = (nx0 * sB + ny1 * cB) >> 8;

                                            L = (-ny2 - nz1) / 32;
                                            if (L < 0) L = 0;
                                            if (L > 11) L = 11;
                                            scr[idx] = shades[L];
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            pos = 0;
            for (y = 0; y < H; y++) {
                for (x = 0; x < W; x++) {
                    out[pos] = scr[y * W + x];
                    pos++;
                }
                out[pos] = '\n';
                pos++;
            }
            out[pos] = 0;

            cls();
            putstr(out);
            printf("SpheraOS 3D Donut | Press any key to exit");

            A = (A + 5) & 255;
            B = (B + 3) & 255;
            sleep(40);
        }
    }

    free(scr);
    free(out);
    free(zbuf);
    cls();
    return 0;
}