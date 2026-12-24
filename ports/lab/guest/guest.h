/* SPDX-License-Identifier: GPL-2.0-or-later */
/* guest.h - for the lab: a bare PowerPC program of ours in Tiger, without Apple's compiler. run.sh builds it with Linux' cross
 * compiler, for a fixed address, and starts it from Tiger's perl; SYM[0], SYM[1]... are the functions of Tiger named on its
 * command line. The program is run_all(). A register is handed over as on Linux: the same as on a Mac for whole numbers and
 * for doubles alone; never a mixture, never a function with "...". */
typedef unsigned int u32;
typedef unsigned long long u64;
typedef unsigned char u8;
typedef unsigned short u16;
#define SYM ((void **)0x60F00000)
#define F(k, ...) gcall(SYM[k] __VA_OPT__(, ) __VA_ARGS__)
/* Mac functions write at 4, 8 and 24 to 56 bytes above their caller's stack pointer: a frame with room for it. */
#define FRAME "mflr 0\n stwu 1,-160(1)\n stw 0,128(1)\n mr 12,3\n mtctr 3\n "
#define LEAVE "bctrl\n lwz 0,128(1)\n mtlr 0\n addi 1,1,160\n blr\n"
__asm__(".section .start,\"ax\"\n.globl _start\n_start: mflr 0\n stwu 1,-512(1)\n stw 0,300(1)\n stmw 13,200(1)\n bl run_all\n"
        " lmw 13,200(1)\n lwz 0,300(1)\n mtlr 0\n addi 1,1,512\n blr\n.text\n"
        ".globl gcall\ngcall: " FRAME "mr 3,4\n mr 4,5\n mr 5,6\n mr 6,7\n mr 7,8\n mr 8,9\n mr 9,10\n " LEAVE
        ".globl dcall\ndcall: " FRAME LEAVE
        ".globl gsys\ngsys: mr 0,3\n mr 3,4\n mr 4,5\n mr 5,6\n mr 6,7\n mr 7,8\n sc\n b 1f\n blr\n1: blr\n");
extern u32 gcall(void *fn, ...); /* whole numbers and addresses, seven at most */
extern double dcall(void *fn, double x, double y);
extern int gsys(int n, ...); /* a system call by its number */

/* Printing: text, whole numbers, hexadecimal, decimals; w: the width. */
static char out[8192];
static int out_n;
static void flush(void) { gsys(4, 1, out, out_n), out_n = 0; }
static void pc(char c) {
    out[out_n++] = c;
    if (out_n == sizeof out)
        flush();
}
static void ps(const char *s, int w) {
    while (*s)
        pc(*s++), w--;
    while (w-- > 0)
        pc(' ');
}
static void pu(u64 v, int w) {
    char b[24];
    int n = 0;
    do
        b[n++] = '0' + (int)(v % 10), v /= 10;
    while (v);
    while (w-- > n)
        pc(' ');
    while (n)
        pc(b[--n]);
}
static void px(u32 v) {
    for (int i = 28; i >= 0; i -= 4)
        pc("0123456789abcdef"[v >> i & 15]);
}
static void pf(double v, int w, int digits) {
    u64 q = 1;
    for (int i = 0; i < digits; i++)
        q *= 10;
    u64 x = (u64)(v * (double)q + .5), r = x % q;
    pu(x / q, w - digits - 1), pc('.');
    while (q > 1)
        q /= 10, pc('0' + (int)(r / q % 10));
}

/* Time: the time base, and what one of its ticks is, measured. */
static double tick = 40;
static u64 tb(void) {
    u32 a, b, c;
    do
        __asm__ volatile("mftbu %0\n mftb %1\n mftbu %2" : "=r"(a), "=r"(b), "=r"(c));
    while (a != c);
    return (u64)a << 32 | b;
}
static double ns(u64 since) { return (double)(tb() - since) * tick; }
static double wall(void) { /* gettimeofday */
    u32 t[2] __attribute__((aligned(8)));
    __asm__ volatile("mr 3,%0\n li 4,0\n li 0,116\n sc\n nop\n stw 3,0(%0)\n stw 4,4(%0)" : : "b"(t)
                     : "r0", "r3", "r4", "r5", "r6", "r7", "r8", "r9", "r10", "r11", "r12", "memory", "cc", "ctr", "lr");
    return t[0] % 100000 * 1e9 + t[1] * 1e3;
}
static void calibrate(void) {
    double a = wall(), b;
    u64 s = tb(), e;
    do
        b = wall(), e = tb();
    while (b - a < 2e8);
    tick = (b - a) / (double)(e - s);
}
/* The best of four rounds of N times BODY, in nanoseconds. */
#define TIME(name, N, BODY)                                                                                                  \
    do {                                                                                                                    \
        double best = 1e18;                                                                                                 \
        for (int r = 0; r < 4; r++) {                                                                                       \
            u64 t = tb();                                                                                                   \
            for (int i = 0; i < N; i++) {                                                                                   \
                BODY;                                                                                                       \
            }                                                                                                               \
            double d = ns(t) / N;                                                                                           \
            best = d < best ? d : best;                                                                                     \
        }                                                                                                                   \
        ps(name, 18), pf(best, 10, 1), ps(" ns\n", 0), flush();                                                             \
    } while (0)

/* What the compiler takes from its library. */
u64 __udivdi3(u64 a, u64 b) {
    u64 q = 0, r = 0;
    for (int i = 63; i >= 0; i--) {
        r = r << 1 | (a >> i & 1);
        if (r >= b)
            r -= b, q |= 1ull << i;
    }
    return q;
}
u64 __umoddi3(u64 a, u64 b) { return a - __udivdi3(a, b) * b; }
u64 __fixunsdfdi(double d) {
    u32 h = (u32)(d / 4294967296.0);
    return (u64)h << 32 | (u32)(d - (double)h * 4294967296.0);
}
double __floatundidf(u64 v) { return (double)(u32)(v >> 32) * 4294967296.0 + (double)(u32)v; }
void *memcpy(void *d, const void *s, unsigned long n) {
    for (u8 *a = d; n--;)
        *a++ = *(const u8 *)s, s = (const u8 *)s + 1;
    return d;
}
void *memset(void *d, int c, unsigned long n) {
    for (u8 *a = d; n--;)
        *a++ = (u8)c;
    return d;
}
