/* SPDX-License-Identifier: GPL-2.0-or-later */
/* fpu.c - decimals in Tiger: its mathematical functions, the Whetstone benchmark (double, its modules), FFT, matrices.
 * SYMBOLS: sin cos atan exp log sqrt pow floor */
#include "guest.h"
enum { SIN, COS, ATAN, EXP, LOG, SQRT, POW, FLOOR, ALL };
#define M(k, x) dcall(SYM[k], x, 0)
static volatile double sink;
static double E[4], T, T1, T2;
static int J, K, L;
__attribute__((noinline)) static void array(double *e) {
    for (J = 0; J < 6; J++) {
        e[0] = (e[0] + e[1] + e[2] - e[3]) * T, e[1] = (e[0] + e[1] - e[2] + e[3]) * T;
        e[2] = (e[0] - e[1] + e[2] + e[3]) * T, e[3] = (-e[0] + e[1] + e[2] + e[3]) / T2;
    }
}
__attribute__((noinline)) static void refs(void) { E[J] = E[K], E[K] = E[L], E[L] = E[J]; }
__attribute__((noinline)) static void calls(double x, double y, double *z) {
    x = T * (x + y), y = T * (x + y);
    *z = (x + y) / T2;
}
static double whetstone(int n) { /* millions of Whetstone instructions a second */
    double x, y, z = 1;
    u64 t = tb();
    T = .499975, T1 = .50025, T2 = 2;
    E[0] = 1, E[1] = E[2] = E[3] = -1;
    for (int i = 0; i < 12 * n; i++) {
        E[0] = (E[0] + E[1] + E[2] - E[3]) * T, E[1] = (E[0] + E[1] - E[2] + E[3]) * T;
        E[2] = (E[0] - E[1] + E[2] + E[3]) * T, E[3] = (-E[0] + E[1] + E[2] + E[3]) * T;
    }
    for (int i = 0; i < 14 * n; i++)
        array(E);
    J = 1;
    for (volatile int i = 0; i < 345 * n; i++)
        J = J == 1 ? 2 : 3, J = J > 2 ? 0 : 1, J = J < 1 ? 1 : 0;
    J = 1, K = 2, L = 3;
    for (volatile int i = 0; i < 210 * n; i++)
        J = J * (K - J) * (L - K), K = L * K - (L - J) * K, L = (L - K) * (K + J), E[L - 2] = J + K + L, E[K - 2] = J * K * L;
    x = y = .5;
    for (int i = 0; i < 32 * n; i++) {
        x = T * M(ATAN, T2 * M(SIN, x) * M(COS, x) / (M(COS, x + y) + M(COS, x - y) - 1));
        y = T * M(ATAN, T2 * M(SIN, y) * M(COS, y) / (M(COS, x + y) + M(COS, x - y) - 1));
    }
    for (int i = 0; i < 899 * n; i++)
        calls(1, 1, &z);
    J = 1, K = 2, L = 3, E[1] = 1, E[2] = 2, E[3] = 3;
    for (int i = 0; i < 616 * n; i++)
        refs();
    x = .75;
    for (int i = 0; i < 93 * n; i++)
        x = M(SQRT, M(EXP, M(LOG, x) / T1));
    sink = x + y + z;
    return n * 1e5 / ns(t) * 1e3;
}
enum { N = 1024, S = 60 };
static double re[N], im[N], wr[N / 2], wi[N / 2], a[S][S], b[S][S], c[S][S];
static float fa[S][S], fb[S][S], fc[S][S];
static void fft(void) {
    for (int len = 2; len <= N; len *= 2)
        for (int i = 0; i < N; i += len)
            for (int k = 0, h = len / 2; k < h; k++) {
                double cr = wr[k * (N / len)], ci = wi[k * (N / len)], xr = re[i + k + h], xi = im[i + k + h];
                double vr = xr * cr - xi * ci, vi = xr * ci + xi * cr, ur = re[i + k], ui = im[i + k];
                re[i + k] = ur + vr, im[i + k] = ui + vi, re[i + k + h] = ur - vr, im[i + k + h] = ui - vi;
            }
}
#define PRODUCT(type, name, x, y, z)                                                                                         \
    static void name(void) {                                                                                                \
        for (int i = 0; i < S; i++)                                                                                         \
            for (int j = 0; j < S; j++) {                                                                                   \
                type s = 0;                                                                                                 \
                for (int k = 0; k < S; k++)                                                                                 \
                    s += x[i][k] * y[k][j];                                                                                 \
                z[i][j] = s;                                                                                                \
            }                                                                                                               \
    }
PRODUCT(double, matrix, a, b, c)
PRODUCT(float, matrix_single, fa, fb, fc)
void run_all(void) {
    static const char *names[] = {"sin", "cos", "atan", "exp", "log", "sqrt", "pow", "floor"};
    calibrate();
    for (int k = 0; k < ALL; k++) {
        double s = 0, x = .37;
        TIME(names[k], 200000, s += dcall(SYM[k], x, 1.7); x += 1e-6);
        sink = s;
    }
    whetstone(2);
    ps("whetstone", 18), pf(whetstone(100), 10, 0), ps(" million/s\n", 0), flush();
    for (int i = 0; i < N / 2; i++)
        wr[i] = M(COS, 6.283185307179586 * i / N), wi[i] = -M(SIN, 6.283185307179586 * i / N);
    for (int i = 0; i < N; i++)
        re[i] = i % 17 * .37, im[i] = i % 5 * .11;
    for (int i = 0; i < S; i++)
        for (int j = 0; j < S; j++)
            a[i][j] = fa[i][j] = (i * 7 + j) % 13 * .31, b[i][j] = fb[i][j] = (i + 3 * j) % 11 * .17;
    TIME("fft, 1024", 20, fft());
    TIME("matrix, 60", 5, matrix());
    TIME("the same, single", 5, matrix_single());
    sink = re[3] + c[2][2] + fc[3][3];
}
