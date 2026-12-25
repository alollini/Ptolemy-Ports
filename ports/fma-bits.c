/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the PowerPC's arithmetic in whole numbers, for fma.h: the exact multiply-add, "is this product exact?", and
 * what FPSCR says of the last result. A file of its own: after a function that keeps every register, GCC 14's Windows compiler
 * stops with an internal error on others. */
#include <stdint.h>
#ifdef __clang__ /* it warns of functions called from such a one; here they are all written out in place */
#pragma clang diagnostic ignored "-Wexcessive-regsave"
#endif

#define SIGN64 (UINT64_C(1) << 63)
#define INF64 (UINT64_C(0x7FF) << 52)
#define DIGITS ((UINT64_C(1) << 52) - 1)
typedef unsigned __int128 u128;
#define INSIDE static inline __attribute__((always_inline, target("general-regs-only")))
#define FMA_BITS __attribute__((sysv_abi, no_caller_saved_registers, target("general-regs-only")))

/* A result before its rounding: its first digit in bit 127, a mark in bit 0 for what is lost, the exponent as a double
 * writes it. All digits 0: nothing is left. */
typedef struct {
    u128 r;
    int ex;
    uint64_t sign;
} Exact;
INSIDE Exact first_digit(u128 r, int ex, uint64_t sign) {
    int n = (uint64_t)(r >> 64) ? __builtin_clzll((uint64_t)(r >> 64)) : 64 + __builtin_clzll((uint64_t)r | 1);
    return (Exact){r << n, ex + 127 - n + 1023, sign};
}
/* 53 digits, the first one not 0, and the exponent of the last one. Not for 0. */
INSIDE uint64_t digits(uint64_t x, int *e) {
    uint64_t m = x & DIGITS;
    *e = (int)(x >> 52 & 0x7FF) - 1075;
    if (x & INF64)
        return m | UINT64_C(1) << 52;
    int n = __builtin_clzll(m) - 11;
    *e += 1 - n;
    return m << n;
}
/* a * c + b: finite numbers, a and c not 0. Both terms with their first digit at 124 or 125; the smaller one moves right. */
INSIDE Exact multiply_add(uint64_t a, uint64_t c, uint64_t b) {
    uint64_t sign = (a ^ c) & SIGN64, sign_b = b & SIGN64;
    int ea, ec, eb;
    u128 p = (u128)digits(a, &ea) * digits(c, &ec) << 20, q, *low = &q;
    int ep = ea + ec - 20;
    if (!(b & ~SIGN64))
        return first_digit(p, ep, sign);
    q = (u128)digits(b, &eb) << 73;
    int n = ep - (eb - 73), ex = ep;
    if (n < 0)
        low = &p, ex = eb - 73, n = -n;
    if (n)
        *low = n > 127 ? 1 : *low >> n | !!(*low << (128 - n));
    if (sign == sign_b)
        return first_digit(p + q, ex, sign);
    return p >= q ? first_digit(p - q, ex, sign) : first_digit(q - p, ex, sign_b);
}

/* Double, any rounding mode, any number, and MXCSR's inexact flag. */
FMA_BITS uint64_t fma_bits(uint64_t a, uint64_t c, uint64_t b, uint32_t *mxcsr) __asm__("pp_fma_bits");
FMA_BITS uint64_t fma_bits(uint64_t a, uint64_t c, uint64_t b, uint32_t *mxcsr) {
    uint64_t sign = (a ^ c) & SIGN64, x[3] = {a & ~SIGN64, c & ~SIGN64, b & ~SIGN64};
    int mode = *mxcsr >> 13 & 3; /* 0 nearest, 1 down, 2 up, 3 towards zero */
    if (x[0] >= INF64 || x[1] >= INF64 || x[2] >= INF64) {
        int inf = x[0] == INF64 || x[1] == INF64;
        if (x[0] > INF64 || x[1] > INF64 || x[2] > INF64 ||
            (inf && (!x[0] || !x[1] || (x[2] == INF64 && sign != (b & SIGN64)))))
            return INF64 | UINT64_C(1) << 51; /* not a number: the translator then asks the interpreter which one */
        return inf ? sign | INF64 : b;
    }
    if (!x[0] || !x[1])
        return x[2] || sign == (b & SIGN64) ? b : mode == 1 ? SIGN64 : 0;
    Exact e = multiply_add(a, c, b);
    if (!e.r)
        return mode == 1 ? SIGN64 : 0;
    u128 r = e.r;
    int ex = e.ex;
    if (ex < -51) { /* below the smallest number */
        int n = -51 - ex;
        r = n > 127 ? 1 : r >> n | !!(r << (128 - n));
        ex = -51;
    }
    int cut = ex >= 1 ? 75 : 76 - ex;
    u128 half = (u128)1 << (cut - 1), rest = r & (((u128)1 << cut) - 1);
    uint64_t m = (uint64_t)(r >> cut) + ((uint64_t)(ex >= 1 ? ex - 1 : 0) << 52);
    if (rest) {
        *mxcsr |= m < UINT64_C(1) << 52 ? 0x30 : 0x20;
        if (mode == 0 ? rest > half || (rest == half && (m & 1)) : mode == 1 ? e.sign != 0 : mode == 2 && !e.sign)
            m++;
    }
    if (m >= INF64) { /* too large: infinity, or the largest number when rounding goes the other way */
        *mxcsr |= 0x28;
        m = mode == 0 || (mode == 1 && e.sign) || (mode == 2 && !e.sign) ? INF64 : INF64 - 1;
    }
    return e.sign | m;
}

/* The inexact flag of a * c: 0x20 when the product has more than 53 digits. */
FMA_BITS uint64_t product_bits(uint64_t a, uint64_t c) __asm__("pp_product_bits");
FMA_BITS uint64_t product_bits(uint64_t a, uint64_t c) {
    int e;
    if (!(a << 1) || !(c << 1))
        return 0;
    u128 p = (u128)digits(a, &e) * digits(c, &e); /* 105 or 106 digits */
    return (uint64_t)p << ((uint64_t)(p >> 105) ? 11 : 12) ? 0x20 : 0;
}

/* FPSCR's FR, FI and FPRF for the translator's last operation (ppc.h: fs_kind and its numbers, fs_x). It has a normal
 * result or 0, rounded to nearest. 1: not here, an estimate. */
FMA_BITS uint64_t settle(uint32_t *fpscr, uint16_t *kind, const uint64_t *x) __asm__("pp_settle");
FMA_BITS uint64_t settle(uint32_t *fpscr, uint16_t *kind, const uint64_t *x) {
    unsigned k = *kind, op = k & 31, keep = k >> 8 ? 0x70000 : 0x7F000; /* a comparison has written the rest since */
    uint64_t a = x[0], c = op == 20 || op == 21 ? UINT64_C(0x3FF) << 52 : x[2], b = op == 25 ? (a ^ c) & SIGN64 : x[1];
    if (!k || op == 24 || op == 26)
        return 1;
    if (op == 20 || op == 28 || op == 30)
        b ^= SIGN64;
    Exact e = {0, 0, 0};
    if (op == 18) {
        if (a << 1) {
            int ea, eb;
            uint64_t n = digits(a, &ea), d = digits(b, &eb), q, rest;
            __asm__("divq %4" : "=a"(q), "=d"(rest) : "0"(n << 62), "1"(n >> 2), "r"(d) : "cc");
            e = first_digit((u128)q << 64 | !!rest, 0, (a ^ b) & SIGN64);
        } else
            e.sign = (a ^ b) & SIGN64;
    } else if (a << 1 && c << 1) {
        e = multiply_add(a, c, b);
        if (!e.r)
            e.sign = 0;
    } else if (b << 1)
        e = (Exact){(u128)1 << 127, 0, b & SIGN64};
    else
        e.sign = (a ^ c) & b & SIGN64; /* two unlike zeros make a positive one */
    uint32_t bits;
    if (op >= 30)
        e.sign ^= SIGN64;
    if (!e.r)
        bits = e.sign ? 0x12000 : 0x02000;
    else {
        int cut = k & 0x20 ? 104 : 75;
        u128 half = (u128)1 << (cut - 1), rest = e.r & (((u128)1 << cut) - 1);
        bits = (e.sign ? 0x08000 : 0x04000) | (rest ? 0x20000 : 0) |
               (rest > half || (rest == half && (uint64_t)(e.r >> cut) & 1) ? 0x40000 : 0);
    }
    *fpscr = (*fpscr & ~keep) | (bits & keep);
    *kind = 0;
    return 0;
}

/* One whole instruction (63 or 59: divide, add, subtract, multiply, the four multiply-adds; frsp) when its numbers are not
 * ordinary: infinite, too large, too small, or not a number. Result and FPSCR as the interpreter gives them (interp.c,
 * fp_exec, on a 7447A), which asks the processor three times and changes its rounding each time: ten times slower. Rounding to
 * nearest, no exception wanted. x: the registers A, B, C. 0: not here. */
enum { OX = 1 << 28, UX = 1 << 27, ZX = 1 << 26, XX = 1 << 25, SNAN = 1 << 24, ISI = 1 << 23, IDI = 1 << 22, ZDZ = 1 << 21, IMZ = 1 << 20,
       VXALL = 0x1F80700, FR = 1 << 18, FI = 1 << 17 };
#define QUIET (UINT64_C(1) << 51)
__attribute__((target("general-regs-only"))) int pp_special(uint32_t in, const uint64_t x[3], uint32_t *fpscr, uint64_t *result) {
    unsigned op = in >> 1 & 31, single = in >> 26 == 59, raised = 0, bits = 0;
    uint64_t a = x[0], b = x[1], c = x[2], r = 0;
    int frsp = !single && (in >> 1 & 0x3FF) == 12, uses_a = 1, uses_b = op != 25, uses_c = op == 25 || op >= 28;
    if (*fpscr & 0xFB || (in & 1) || !(frsp || op == 18 || op == 20 || op == 21 || op == 25 || op >= 28))
        return 0;
    if (frsp)
        a = 0, uses_a = 0, single = 1;
#define MAGNITUDE(v) ((v) & ~SIGN64)
#define IS_NAN(v) (MAGNITUDE(v) > INF64)
#define IS_INF(v) (MAGNITUDE(v) == INF64)
    int product = uses_c, minus = op == 20 || op == 28 || op == 30;
    uint64_t term = minus ? b ^ SIGN64 : b, sign = product ? (a ^ c) & SIGN64 : op == 18 ? (a ^ b) & SIGN64 : a & SIGN64;
    int inf_ac = IS_INF(a) || (product && IS_INF(c));
    if (product && inf_ac && (!MAGNITUDE(a) || !MAGNITUDE(c)))
        raised = IMZ;
    else if (uses_a && op != 18 && uses_b && inf_ac && IS_INF(b) && sign != (term & SIGN64))
        raised = ISI;
    else if (op == 18 && IS_INF(a) && IS_INF(b))
        raised = IDI;
    else if (op == 18 && !MAGNITUDE(a) && !MAGNITUDE(b))
        raised = ZDZ;
    uint64_t nan = uses_a && IS_NAN(a) ? a : uses_b && IS_NAN(b) ? b : uses_c && IS_NAN(c) ? c : 0;
    if (nan) {
#define IS_SNAN(v) (IS_NAN(v) && !((v) & QUIET))
        int signals = (uses_a && IS_SNAN(a)) || (uses_b && IS_SNAN(b)) || (uses_c && IS_SNAN(c));
        raised = signals ? SNAN | (raised & IMZ) : 0;
        r = (nan | QUIET) & (single ? ~UINT64_C(0x1FFFFFFF) : ~UINT64_C(0)), bits = 0x11000;
    } else if (raised) {
        r = INF64 | QUIET, bits = 0x11000;
    } else {
        Exact e = {0, 0, sign};
        if (op == 18 && !frsp) {
            if (IS_INF(a) || !MAGNITUDE(b))
                raised = IS_INF(a) ? 0 : ZX, r = sign | INF64;
            else if (IS_INF(b) || !MAGNITUDE(a))
                r = sign;
            else {
                int ea, eb;
                uint64_t n = digits(a, &ea), d = digits(b, &eb), q, rest;
                __asm__("divq %4" : "=a"(q), "=d"(rest) : "0"(n << 62), "1"(n >> 2), "r"(d) : "cc");
                e = first_digit((u128)q << 64 | !!rest, ea - eb - 126, sign);
            }
        } else if (inf_ac && uses_a)
            r = sign | INF64;
        else if (uses_b && IS_INF(b))
            r = term;
        else if (!product && !frsp && MAGNITUDE(a))
            e = multiply_add(a, UINT64_C(0x3FF) << 52, term);
        else if (product && MAGNITUDE(a) && MAGNITUDE(c))
            e = multiply_add(a, c, uses_b ? term : sign);
        else if (uses_b && MAGNITUDE(b)) {
            int eb;
            uint64_t m = digits(b, &eb);
            e = first_digit(m, eb, term & SIGN64);
        } else
            r = frsp ? b : uses_b ? sign & term : sign;
        if (e.r) {
            int digits_kept = single ? 24 : 53, least = single ? 1023 - 126 : 1, cut = 128 - digits_kept, ex = e.ex;
            if (ex > 2046 && single)
                return 0;
            if (ex < least)
                cut += least - ex;
            uint64_t m, up, lost;
            if (cut > 127)
                m = 0, lost = 1, up = cut == 128 && e.r > (u128)1 << 127;
            else {
                u128 half = (u128)1 << (cut - 1), rest = e.r & (((u128)1 << cut) - 1);
                m = (uint64_t)(e.r >> cut), lost = rest != 0, up = rest > half || (rest == half && (m & 1));
            }
            m += up;
            /* too small also if only fewer digits bring it up to the least ordinary number: Intel's rule */
            if (ex < least && lost && !(ex == least - 1 && (e.r >> (128 - digits_kept - 1)) == ((u128)1 << (digits_kept + 1)) - 1))
                raised |= UX;
            if (lost)
                raised |= XX, bits |= FI | (up ? FR : 0);
            if (!m)
                r = e.sign;
            else {
                int n = __builtin_clzll(m) - 11; /* a double's place for the digits */
                int top = (ex < least ? least : ex) + 53 - digits_kept - n;
                if (single) {
                    r = e.sign | ((m << n) + ((uint64_t)(top - 1) << 52));
                    if (top > 1023 + 127)
                        r = e.sign | INF64, raised |= OX | XX;
                } else {
                    r = e.sign | (m + ((uint64_t)((ex < least ? least : ex) - 1) << 52));
                    if (MAGNITUDE(r) >= INF64 || ex > 2046)
                        r = e.sign | INF64, raised |= OX | XX;
                }
                if (raised & OX)
                    bits |= FI;
            }
        } /* nothing left of a difference: +0 */
        if (op >= 30 && !frsp)
            r ^= SIGN64;
        uint64_t v = MAGNITUDE(r);
        bits |= v == INF64 ? (r >> 63 ? 0x09000 : 0x05000) : !v ? (r >> 63 ? 0x12000 : 0x02000)
              : v >> 52 < (single ? 1023 - 126 : 1) ? (r >> 63 ? 0x18000 : 0x14000) : (r >> 63 ? 0x08000 : 0x04000);
    }
    uint32_t f = *fpscr, fx = raised & ~f ? UINT32_C(1) << 31 : 0;
    f = ((f | fx | raised) & ~(UINT32_C(3) << 29 | 0x800 | 0x7F000)) | bits;
    *fpscr = f & VXALL ? f | UINT32_C(1) << 29 : f;
    *result = r;
    return 1;
}
