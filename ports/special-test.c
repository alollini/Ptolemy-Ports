/* SPDX-License-Identifier: GPL-2.0-or-later */
/* special-test.c - special.h against the interpreter: results and FPSCR, on numbers of every kind. ports/tests.sh runs it. */
#include <fenv.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ppc.h"
int ppc_altivec(CPU *c, uint32_t in);
#include "special.h"
int sys_call(CPU *c) { return (void)c, 0; }
static uint64_t seed = 88172645463325252ULL;
static uint64_t rnd(void) { seed ^= seed << 13; seed ^= seed >> 7; return seed ^= seed << 17; }
static uint64_t pick(int e) {
    static const uint64_t odd[] = {0, 0x7FF0000000000000, 0x7FF8000000000000, 0x7FF0000000000001, 0x7FF4000020000000, 0x7FEFFFFFFFFFFFFF, 1,
                                   0x000FFFFFFFFFFFFF, 0x0010000000000000, 0x47EFFFFFE0000000, 0x47EFFFFFF0000000, 0x3810000000000000,
                                   0x380FFFFFE0000000, 0x380FFFFFF0000000, 0x36A0000000000000, 0x3690000000000000, 0x3FF0000000000000};
    uint64_t k = rnd(), sign = k << 63, m = rnd() >> 12;
    if (!(k >> 1 & 7))
        return sign | odd[(k >> 8) % (sizeof odd / 8)];
    if (k >> 4 & 1)
        m &= ~UINT64_C(0) << (k >> 8) % 53;
    else if (k >> 5 & 1)
        m = (k >> 6 & 1 ? ~UINT64_C(0) >> 12 : 0) ^ (k >> 8 & 7);
    if (k >> 7 & 1)
        m &= ~UINT64_C(0x1FFFFFFF); /* a single */
    int x = e + (int)(rnd() % 61) - 30;
    return sign | (uint64_t)(x < 0 ? 0 : x > 2046 ? 2046 : x) << 52 | m;
}
int main(void) {
    static CPU a, b;
    static const int ops[] = {18, 20, 21, 25, 28, 29, 30, 31, 12}, where[] = {1023, 897, 874, 1150, 1, 512, 2046, 1535};
    static const uint32_t odd[] = {0, 0x80000000, 0x7F800000, 0xFF800000, 0x7FC00000, 0x7F800001, 0x7FC04321, 0xFFC01234, 1, 0x007FFFFF, 0x00800000, 0x7F7FFFFF};
    long n = getenv("N") ? atol(getenv("N")) : 3000000, bad = 0, here = 0;
    a.spr[287] = 0x80030102;
    for (long i = 0; i < n && bad < 10; i++) {
        int op = ops[i % 9], single = op != 12 && rnd() & 1, e = where[rnd() % 8], f = where[rnd() % 8];
        uint64_t x[3] = {pick(e), pick(rnd() & 1 ? e : (op == 25 || op > 27) ? e + f - 1023 : f), pick(f)};
        if (op > 27 && !(rnd() % 3)) { /* next to nothing left */
            double p, q, r;
            memcpy(&p, x, 8), memcpy(&q, x + 2, 8), r = p * q, memcpy(x + 1, &r, 8);
        }
        uint32_t in = (uint32_t)(single ? 59 : 63) << 26 | 3 << 21 | 0 << 16 | 1 << 11 | 2 << 6 | (uint32_t)op << 1;
        memcpy(a.fpr, x, 24), memset(&a.fpr[3], 0, 8);
        a.fpscr = (uint32_t)rnd() & 0x9FFFF700 & (rnd() & 1 ? ~0u : 0x000FF000);
        if (a.fpscr & 0x1F80700)
            a.fpscr |= 0x20000000;
        b = a;
        ppc_fp_execute(&a, in);
        if (!pp_fp(&b, in))
            continue;
        here++;
        if (a.fpscr != b.fpscr || memcmp(a.fpr, b.fpr, 32))
            bad++, printf("FAIL %d%s: %016llx %016llx %016llx = %016llx %08x, not %016llx %08x\n", op, single ? " single" : "", (long long)x[0], (long long)x[1],
                          (long long)x[2], *(long long *)&a.fpr[3], a.fpscr, *(long long *)&b.fpr[3], b.fpscr);
        for (int k = 0; k < 8; k++) {
            uint32_t v = rnd() & 1 ? odd[rnd() % 12] : (uint32_t)rnd();
            v = __builtin_bswap32(v), memcpy(&a.vr[k / 4][k % 4 * 4], &v, 4);
        }
        a.vscr = (uint32_t)(rnd() & 1) << 16, b = a, in = 4u << 26 | 2 << 21 | 0 << 16 | 1 << 11 | (rnd() & 1 ? 0x00A : 0x04A);
        ppc_altivec(&a, in);
        if (!pp_vector(&b, in) || memcmp(a.vr[2], b.vr[2], 16)) {
            bad++, printf("FAIL vector %x:", in & 2047);
            for (int k = 0; k < 4; k++)
                printf(" %08x %08x = %08x, not %08x;", __builtin_bswap32(*(uint32_t *)&a.vr[0][4 * k]), __builtin_bswap32(*(uint32_t *)&a.vr[1][4 * k]), __builtin_bswap32(*(uint32_t *)&a.vr[2][4 * k]), __builtin_bswap32(*(uint32_t *)&b.vr[2][4 * k]));
            puts("");
        }
    }
    printf("%s, %ld of %ld here\n", bad || here < n / 2 ? "FAIL" : "PASS", here, n);
    return bad || here < n / 2;
}
