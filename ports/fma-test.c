/* SPDX-License-Identifier: GPL-2.0-or-later */
/* fma-test.c - the multiply-add of fma.h against the C library's fma(), on numbers chosen to be hard. ports/tests.sh runs it. */
#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../epicycle/x86_64_emit.h"
#include "fma.h"
static uint64_t seed = 88172645463325252ULL;
static uint64_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 7; return seed ^= seed << 17; }
typedef union { double d; uint64_t u; } D;
typedef union { float f; uint32_t u; } F;
typedef float V __attribute__((vector_size(16)));
static double run(void (*fn)(void), double a, double c, double b) {
    register double x0 __asm__("xmm0") = a, x2 __asm__("xmm2") = c, x1 __asm__("xmm1") = b;
    __asm__ volatile("call *%3" : "+x"(x0), "+x"(x1), "+x"(x2) : "r"(fn) : "rax", "rdx", "xmm3", "xmm4", "xmm5", "memory", "cc");
    return x0;
}
static float runs(void (*fn)(void), float a, float c, float b) {
    register float x0 __asm__("xmm0") = a, x2 __asm__("xmm2") = c, x1 __asm__("xmm1") = b;
    __asm__ volatile("call *%3" : "+x"(x0), "+x"(x1), "+x"(x2) : "r"(fn) : "rax", "rdx", "xmm3", "xmm4", "xmm5", "memory", "cc");
    return x0;
}
static V run4(void (*fn)(void), V a, V c, V b, int exact) {
    register V x0 __asm__("xmm0") = a, x1 __asm__("xmm1") = b, x2 __asm__("xmm2") = c, x3 __asm__("xmm3") = a;
    __asm__ volatile("call *%4" : "+x"(x0), "+x"(x1), "+x"(x2), "+x"(x3) : "r"(fn) : "rax", "rdx", "xmm4", "xmm5", "memory", "cc");
    V r0 = x0, r1 = x1, r2 = x2, r3 = x3;
    if (exact && (memcmp(&r0, &a, 16) || memcmp(&r1, &b, 16) || memcmp(&r2, &c, 16)))
        printf("FAIL: the exact four changed a register\n"), exit(1);
    return exact ? r3 : r0;
}
/* Few bits, all bits, or a neighbour of a power of two; the exponent near `e` or anywhere. */
static double pick(int e, int wide) {
    uint64_t m = rnd() & ((UINT64_C(1) << 52) - 1), k = rnd();
    if (k & 1)
        m &= ~UINT64_C(0) << (k >> 8) % 53;
    else if (k & 2)
        m = (k & 4 ? (UINT64_C(1) << 52) - 1 : 0) ^ (k >> 8 & 7);
    int x = wide ? (int)(rnd() % 2047) : 1023 + e + (int)(rnd() % 9) - 4;
    D d = {.u = (rnd() & (UINT64_C(1) << 63)) | (uint64_t)x << 52 | m};
    return d.d;
}
static float picks(int wide) {
    F f = {.u = (uint32_t)rnd()};
    uint64_t k = rnd();
    if (k & 1)
        f.u &= ~0u << (k >> 8) % 24;
    if (!wide)
        f.u = (f.u & 0x807FFFFF) | (uint32_t)(127 + (int)(rnd() % 30) - 15) << 23;
    return f.f;
}
#define SAME(x, y) ((x).u == (y).u || (isnan((x).d) && isnan((y).d)))
#ifdef _WIN32 /* its C library gives a product too small for any number the sign of the zero that is added */
#define LIBRARY_ZERO(a, b) (!(a).d && !(b).d)
#else
#define LIBRARY_ZERO(a, b) 0
#endif
#define SAMEF(x, y) ((x).u == (y).u || (isnan((x).f) && isnan((y).f)))
int main(void) {
    static const int modes[4] = {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO};
    long n = getenv("N") ? atol(getenv("N")) : 3000000, bad = 0;
    X64Buf buf;
    x64_buf_init(&buf, &n, 0);
    find_fma(&buf);
    for (long i = 0; i < n && bad < 10; i++) {
        volatile double a = pick(0, !(i % 7)), c = pick(0, !(i % 7)), b = pick(0, !(i % 7));
        if (i % 5 == 1)
            b = -(a * c); /* what is left is what a*c has lost */
        if (i % 5 == 2)
            b = pick((int)(rnd() % 120) - 60, 0);
        if (i % 5 == 4) /* a few bits lost at the top */
            b = -(a * c) * (1 + ((double)(rnd() % 33) - 16) / (1 << rnd() % 14 << 5) + pick(-20, 0));
        if (i % 5 == 3) { /* near the middle of two doubles */
            D h = {.d = a * c};
            h.u = (h.u & ~((UINT64_C(1) << 52) - 1)) - (UINT64_C(53) << 52);
            b = h.d;
        }
        int m = (int)(i / 5 % 4), sub = (int)(i & 1);
        fesetround(modes[m]);
        feclearexcept(FE_ALL_EXCEPT);
        volatile double w = fma(a, c, sub ? -b : b);
        int wf = fetestexcept(FE_INEXACT) != 0;
        feclearexcept(FE_ALL_EXCEPT);
        D want = {.d = w}, got = {.d = run(sub ? fmsub_exact : fmadd_exact, a, c, b)};
        int gf = (__builtin_ia32_stmxcsr() & 0x20) != 0;
        if ((!SAME(want, got) && !LIBRARY_ZERO(want, got)) || (wf != gf && !isnan(w) && !isinf(w)))
            bad++, printf("FAIL exact mode %d: %a * %a %c %a = %a, not %a (inexact %d, not %d)\n", m, a, c, sub ? '-' : '+', b, w, got.d, wf, gf);
        fesetround(FE_TONEAREST);
        want.d = fma(a, c, sub ? -b : b);
        got.d = run(sub ? fmsub_double : fmadd_double, a, c, b);
        if (!SAME(want, got) && fabs(want.d) >= 0x1p-1022 && fabs(want.d) <= 0x1.fffffffffffffp1023)
            bad++, printf("FAIL double: %a * %a %c %a = %a, not %a\n", a, c, sub ? '-' : '+', b, want.d, got.d);
        V x = {picks(!(i % 9)), picks(0), picks(0), picks(!(i % 9))}, y = {picks(!(i % 9)), picks(0), picks(0), picks(0)},
          z = {picks(!(i % 9)), picks(0), picks(0), picks(0)};
        if (i % 3 == 1)
            for (int k = 0; k < 4; k++)
                z[k] = (float)((double)x[k] * y[k]) * (rnd() & 1 ? 0x1p-24f : 0x1p24f);
        V r = {0}, q = run4(sub ? fmsub_four_exact : fmadd_four_exact, x, y, z, 1);
        if (fma_soft || buf.has_fma3)
            r = run4(sub ? fmsub_four : fmadd_four, x, y, z, 0);
        for (int k = 0; k < 4; k++) {
            volatile float xk = x[k], yk = y[k], zk = z[k];
            F w4 = {.f = fmaf(xk, yk, sub ? -zk : zk)}, g4 = {.f = r[k]}, e4 = {.f = q[k]};
            if (!SAMEF(w4, e4) || (!SAMEF(w4, g4) && fabsf(w4.f) >= 0x1p-126f))
                bad++, printf("FAIL four: %a * %a %c %a = %a, not %a %a\n", xk, yk, sub ? '-' : '+', zk, w4.f, g4.f, e4.f);
            fesetround(modes[m]);
            w4.f = fmaf(xk, yk, sub ? -zk : zk);
            g4.f = runs(sub ? fmsub_single : fmadd_single, xk, yk, zk);
            fesetround(FE_TONEAREST);
            if (!SAMEF(w4, g4) && fabsf(w4.f) >= 0x1p-126f)
                bad++, printf("FAIL single mode %d: %a * %a %c %a = %a, not %a\n", m, xk, yk, sub ? '-' : '+', zk, w4.f, g4.f);
        }
    }
    printf("%s\n", bad ? "FAIL" : "PASS");
    return bad != 0;
}
