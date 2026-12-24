/* SPDX-License-Identifier: GPL-2.0-or-later */
/* fma-test.c - the multiply-add of fma.h against the C library's fma(), on numbers chosen to be hard. ports/tests.sh runs it. */
#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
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
/* The first inexact result (emit_first_inexact): result and flag against the processor's own. */
typedef double (__attribute__((sysv_abi)) * First)(double a, double b, double c, uint64_t *place);
static long first(X64Buf *b, long n) {
    static const int ops[6] = {20, 21, 25, 18, 29, 28};
    static uint64_t place[4] __attribute__((aligned(16))) = {0, 0, UINT64_C(1) << 63};
    First fn[6];
    long bad = 0;
    for (int k = 0; k < 6; k++) {
        fn[k] = (First)(uintptr_t)b->p;
        x64_push_r64(b, X64_RBP), x64_push_r64(b, X64_R12);
        x64_mov_rr64(b, X64_RBP, X64_RDI), x64_mov_rr64(b, X64_R12, X64_RDI);
        x64_movdqa_xx(b, 6, 0), x64_movdqa_xx(b, 7, 1), x64_movdqa_xx(b, 8, 2);
        x64_xor_rr32(b, X64_RAX, X64_RAX);
        size_t done = emit_first_inexact(b, ops[k], 6, k == 2 ? -1 : 7, k == 2 || k > 3 ? 8 : -1, 16, 0);
        x64_emit8(b, 0xCC); /* RN is not 0: not here */
        x64_patch_rel32(b, done, b->p);
        x64_pop_r64(b, X64_R12), x64_pop_r64(b, X64_RBP), x64_emit8(b, 0xC3);
    }
    for (long i = 0; i < n && bad < 10; i++) {
        int k = (int)(i % 6), wide = !(rnd() % 7);
        volatile double x = pick(0, wide), y = pick(rnd() & 1 ? 0 : (int)(rnd() % 120) - 60, wide), z = pick(0, wide), w;
        if (k == 3 && rnd() & 1)
            x = y * z; /* often an exact quotient */
        if (k > 3 && rnd() & 1)
            y = k == 5 ? x * z : -(x * z); /* what is left is what x * z has lost */
        feclearexcept(FE_ALL_EXCEPT);
        w = k == 0 ? x - y : k == 1 ? x + y : k == 2 ? x * z : k == 3 ? x / y : fma(x, z, k == 5 ? -y : y);
        int wf = fetestexcept(FE_INEXACT) != 0;
        D want = {.d = w}, got = {.d = fn[k](x, y, z, place)};
        int gf = (place[0] & 0x20) != 0;
        if (fabs(w) >= 0x1p-1021 && !isinf(w) && (want.u != got.u || wf != gf)) /* the others go another way */
            bad++, printf("FAIL first, %d: %a, %a, %a: %a, not %a (inexact %d, not %d)\n", ops[k], x, y, z, w, got.d, wf, gf);
    }
    return bad;
}
/* What FPSCR says of a result (pp_settle), against the processor's flags and its rounding towards zero. */
uint64_t pp_settle_c(uint32_t *fpscr, uint16_t *kind, const uint64_t *x) __asm__("pp_settle") __attribute__((sysv_abi));
static double operate(int op, int single, volatile double a, volatile double b, volatile double c) {
    if (!single)
        return op == 20 ? a - b : op == 21 ? a + b : op == 25 ? a * c : op == 18 ? a / b : fma(a, c, op & 1 ? b : -b);
    volatile float fa = (float)a, fb = (float)b, fc = (float)c;
    return op == 20 ? fa - fb : op == 21 ? fa + fb : op == 25 ? fa * fc : op == 18 ? fa / fb : fmaf(fa, fc, op & 1 ? fb : -fb);
}
static long settled(long n) {
    static const int ops[8] = {18, 20, 21, 25, 28, 29, 30, 31};
    long bad = 0;
    for (long i = 0; i < n && bad < 10; i++) {
        int op = ops[i % 8], single = (int)(i >> 3 & 1), wide = !(rnd() % 7), since = !(rnd() % 5);
        D x[3];
        for (int k = 0; k < 3; k++)
            x[k].d = !(rnd() % 40) ? (rnd() & 1 ? 0. : -0.) : single ? picks(wide) : pick(k == 1 && rnd() & 1 ? (int)(rnd() % 120) - 60 : 0, wide);
        if (op > 27 && rnd() & 1)
            x[1].d = operate(25, single, x[0].d, 0, x[2].d) * (rnd() & 1 ? 1 : -1);
        if (op == 18 && rnd() & 1)
            x[0].d = operate(25, single, x[1].d, 0, x[2].d);
        feclearexcept(FE_ALL_EXCEPT);
        volatile double w = operate(op, single, x[0].d, x[1].d, x[2].d);
        int inexact = fetestexcept(FE_INEXACT) != 0;
        if (isnan(w) || isinf(x[0].d) || isinf(x[1].d) || isinf(x[2].d) || fabs(w) > (single ? 0x1.fffffep127 : 0x1.fffffffffffffp1023) || (w ? fabs(w) < (single ? 0x1p-125 : 0x1p-1021) : inexact))
            continue;
        fesetround(FE_TOWARDZERO);
        volatile double z = operate(op, single, x[0].d, x[1].d, x[2].d);
        fesetround(FE_TONEAREST);
        int minus = !signbit(w) != !(op >= 30);
        uint32_t want = (!w ? (minus ? 0x12000 : 0x02000) : minus ? 0x08000 : 0x04000) | (inexact ? 0x20000 : 0) | (fabs(w) > fabs(z) ? 0x40000 : 0);
        uint32_t before = (uint32_t)rnd(), keep = since ? 0x70000 : 0x7F000, got = before;
        uint16_t kind = (uint16_t)(op | single << 5 | since << 8);
        if (pp_settle_c(&got, &kind, &x[0].u) || kind || got != ((before & ~keep) | (want & keep)))
            bad++, printf("FAIL settled, %d%s: %a, %a, %a = %a: %05x, not %05x\n", op, single ? " single" : "", x[0].d, x[1].d, x[2].d, w, want, (got & keep));
    }
    return bad;
}
int main(void) {
    static const int modes[4] = {FE_TONEAREST, FE_DOWNWARD, FE_UPWARD, FE_TOWARDZERO};
    long n = getenv("N") ? atol(getenv("N")) : 3000000, bad = 0;
    X64Buf buf;
    void *page = mmap(NULL, 65536, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (page == MAP_FAILED)
        return perror("mmap"), 1;
    x64_buf_init(&buf, page, 65536);
    find_fma(&buf);
    bad = first(&buf, n) + settled(n);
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
        V r = {0}, q = i & 4 || !fma_avx ? run4(sub ? fmsub_lanes_exact : fmadd_lanes_exact, x, y, z, 1)
                                          : run4(sub ? fmsub_four_exact : fmadd_four_exact, x, y, z, 1);
        r = i & 2 || !fma_avx ? run4(sub ? fmsub_lanes : fmadd_lanes, x, y, z, 0) : run4(sub ? fmsub_four : fmadd_four, x, y, z, 0);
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
