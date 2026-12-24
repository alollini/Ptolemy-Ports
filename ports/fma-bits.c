/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the exact multiply-add in whole numbers, for fma.h. A file of its own: after a function that keeps every
 * register, GCC 14's Windows compiler stops with an internal error on others. */
#include <stdint.h>

/* Double, any rounding mode, any number, and MXCSR's inexact flag: whole numbers, 128 bits wide. It keeps every register. */
#define SIGN64 (UINT64_C(1) << 63)
#define INF64 (UINT64_C(0x7FF) << 52)
typedef unsigned __int128 u128;
#define FMA_BITS __attribute__((sysv_abi, no_caller_saved_registers, target("general-regs-only"))) uint64_t
FMA_BITS fma_bits(uint64_t a, uint64_t c, uint64_t b, uint32_t *mxcsr) __asm__("pp_fma_bits");
FMA_BITS fma_bits(uint64_t a, uint64_t c, uint64_t b, uint32_t *mxcsr) {
    uint64_t sign = (a ^ c) & SIGN64, sign_b = b & SIGN64, x[3] = {a & ~SIGN64, c & ~SIGN64, b & ~SIGN64};
    int mode = *mxcsr >> 13 & 3, e[3]; /* 0 nearest, 1 down, 2 up, 3 towards zero */
    if (x[0] >= INF64 || x[1] >= INF64 || x[2] >= INF64) {
        int inf = x[0] == INF64 || x[1] == INF64;
        if (x[0] > INF64 || x[1] > INF64 || x[2] > INF64 || (inf && (!x[0] || !x[1] || (x[2] == INF64 && sign != sign_b))))
            return INF64 | UINT64_C(1) << 51; /* not a number: the translator then asks the interpreter which one */
        return inf ? sign | INF64 : b;
    }
    if (!x[0] || !x[1])
        return x[2] || sign == sign_b ? b : mode == 1 ? SIGN64 : 0;
    for (int i = 0; i < 3; i++) { /* 53 bits, the first one set, and the exponent of the last one */
        e[i] = (int)(x[i] >> 52);
        x[i] &= (UINT64_C(1) << 52) - 1;
        if (e[i])
            x[i] |= UINT64_C(1) << 52;
        else if (x[i]) {
            int n = __builtin_clzll(x[i]) - 11;
            x[i] <<= n;
            e[i] = 1 - n;
        }
    }
    /* Both terms with their first bit at 124 or 125; the smaller one moves right, what falls off leaves a mark in bit 0. */
    u128 p = (u128)x[0] * x[1] << 20, q = (u128)x[2] << 73, r;
    int ep = e[0] + e[1] - 2 * 1075 - 20, eq = e[2] - 1075 - 73, d = ep - eq;
    if (!x[2])
        d = 0, eq = ep;
    u128 *low = d >= 0 ? &q : &p;
    int n = d >= 0 ? d : -d, ex = d >= 0 ? ep : eq;
    if (n)
        *low = n > 127 ? 1 : *low >> n | !!(*low << (128 - n));
    if (sign == sign_b)
        r = p + q;
    else if (p >= q)
        r = p - q;
    else
        r = q - p, sign = sign_b;
    if (!r)
        return mode == 1 ? SIGN64 : 0;
    n = (uint64_t)(r >> 64) ? __builtin_clzll((uint64_t)(r >> 64)) : 64 + __builtin_clzll((uint64_t)r);
    r <<= n;
    ex += 127 - n + 1023; /* the exponent as it is written */
    if (ex < -51) { /* below the smallest number */
        n = -51 - ex;
        r = n > 127 ? 1 : r >> n | !!(r << (128 - n));
        ex = -51;
    }
    int cut = ex >= 1 ? 75 : 76 - ex;
    u128 half = (u128)1 << (cut - 1), rest = r & (((u128)1 << cut) - 1);
    uint64_t m = (uint64_t)(r >> cut) + ((uint64_t)(ex >= 1 ? ex - 1 : 0) << 52);
    if (rest) {
        *mxcsr |= m < UINT64_C(1) << 52 ? 0x30 : 0x20;
        if (mode == 0 ? rest > half || (rest == half && (m & 1)) : mode == 1 ? sign != 0 : mode == 2 && !sign)
            m++;
    }
    if (m >= INF64) { /* too large: infinity, or the largest number when rounding goes the other way */
        *mxcsr |= 0x28;
        m = mode == 0 || (mode == 1 && sign) || (mode == 2 && !sign) ? INF64 : INF64 - 1;
    }
    return sign | m;
}
