/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the PowerPC's multiply-add on processors that have AVX but not FMA3: Intel's of 2011 to 2013, those of the
 * Mac Pro 2013 and of the Mac mini 2012. PsychoSync's translator hands each one to the interpreter there: 70 times slower.
 * Here they are computed as exactly, rounded once, by other means. Included by translator.c alone.
 *
 * Routines called from translated code: xmm0 * xmm2 + xmm1 in xmm0. They may change xmm1 to xmm5, rax and rdx; the exact ones
 * change nothing but their result and rdx. In translated code, rounding is to nearest unless it says otherwise (ldmxcsr). */

#include <cpuid.h>
#include <stdlib.h>

/* pp_fma_bits (fma-bits.c): double, any rounding mode, any number, and MXCSR's inexact flag. It keeps every register.
 * Called from translated code: */
#define ASM_FN(name) __attribute__((naked, used)) static void name(void)
#define MINUS_B "pcmpeqd %xmm3, %xmm3\n\tpsllq $63, %xmm3\n\tpxor %xmm3, %xmm1\n\t"
#define FMA_EXACT /* xmm0 * xmm2 + xmm1 */                                                                                  \
    "pushq %rax\n\tpushq %rcx\n\tpushq %rsi\n\tpushq %rdi\n\tsubq $8, %rsp\n\tstmxcsr (%rsp)\n\t"                             \
    "movq %xmm0, %rdi\n\tmovq %xmm2, %rsi\n\tmovq %xmm1, %rdx\n\tmovq %rsp, %rcx\n\tcall pp_fma_bits\n\t"                       \
    "movq %rax, %xmm0\n\tldmxcsr (%rsp)\n\taddq $8, %rsp\n\tpopq %rdi\n\tpopq %rsi\n\tpopq %rcx\n\tpopq %rax\n\tret"
ASM_FN(fmadd_exact) { __asm__(FMA_EXACT); }
ASM_FN(fmsub_exact) { __asm__(MINUS_B FMA_EXACT); }

/* Double, to nearest: the old floating-point unit has 11 more bits. Its sum, rounded a second time, is the right one unless
 * those bits are one half, 1024, give or take 1. Why: with no bit lost at the top, product and sum are each half a unit off
 * at most. With some lost, the sum is exact and only the product is off, by half of its own unit at most; the sum and the
 * halves are multiples of that unit as long as 10 bits at most are lost (b less than 2^9 times the result). Otherwise,
 * once in 700, the exact way. */
#define FMA_DOUBLE                                                                                                          \
    "subq $40, %rsp\n\tmovsd %xmm0, (%rsp)\n\tmovsd %xmm2, 8(%rsp)\n\tmovsd %xmm1, 16(%rsp)\n\t"                              \
    "fldl (%rsp)\n\tfmull 8(%rsp)\n\tfaddl 16(%rsp)\n\tfstl 24(%rsp)\n\tfstpt (%rsp)\n\t"                                     \
    "movl (%rsp), %edx\n\taddl $-1023, %edx\n\tandl $2047, %edx\n\tcmpl $2, %edx\n\tjbe 1f\n\t"                              \
    "movzwl 30(%rsp), %eax\n\tmovzwl 22(%rsp), %edx\n\tandl $0x7FF0, %eax\n\tandl $0x7FF0, %edx\n\taddl $0x80, %eax\n\t"        \
    "cmpl %edx, %eax\n\tjb 1f\n\tmovsd 24(%rsp), %xmm0\n\taddq $40, %rsp\n\tret\n\t"                                           \
    "1: addq $40, %rsp\n\t" FMA_EXACT
ASM_FN(fmadd_double) { __asm__(FMA_DOUBLE); }
ASM_FN(fmsub_double) { __asm__(MINUS_B FMA_DOUBLE); }

/* Single, any rounding mode: in double the product is exact, and a sum that is not in the middle of two singles rounds as
 * the exact one does. In the middle, what the sum has lost decides: it moves that much. */
#define FMA_SINGLE                                                                                                          \
    "cvtss2sd %xmm0, %xmm0\n\tcvtss2sd %xmm2, %xmm2\n\tcvtss2sd %xmm1, %xmm1\n\tmulsd %xmm2, %xmm0\n\t"                       \
    "movapd %xmm0, %xmm3\n\taddsd %xmm1, %xmm0\n\tmovd %xmm0, %edx\n\tandl $0x1FFFFFFF, %edx\n\t"                             \
    "cmpl $0x10000000, %edx\n\tje 1f\n\t2: cvtsd2ss %xmm0, %xmm0\n\tret\n\t"                                                 \
    "1: movapd %xmm0, %xmm4\n\tsubsd %xmm3, %xmm4\n\tmovapd %xmm0, %xmm5\n\tsubsd %xmm4, %xmm5\n\tsubsd %xmm5, %xmm3\n\t"       \
    "subsd %xmm4, %xmm1\n\taddsd %xmm1, %xmm3\n\txorpd %xmm5, %xmm5\n\tucomisd %xmm5, %xmm3\n\tje 2b\n\t"                     \
    "xorpd %xmm0, %xmm3\n\tmovmskpd %xmm3, %edx\n\tandl $1, %edx\n\tnegl %edx\n\tleal 1(%rdx,%rdx), %edx\n\t"                 \
    "movslq %edx, %rdx\n\tmovq %rdx, %xmm3\n\tpaddq %xmm3, %xmm0\n\tjmp 2b"
ASM_FN(fmadd_single) { __asm__(FMA_SINGLE); }
ASM_FN(fmsub_single) { __asm__("pcmpeqd %xmm3, %xmm3\n\tpslld $31, %xmm3\n\tpxor %xmm3, %xmm1\n\t" FMA_SINGLE); }

/* AltiVec's four singles, the same way, four doubles at a time. The exact one takes xmm3 * xmm2 + xmm1 to xmm3: every sum
 * that has lost something ends in a 1 (rounding "to odd"), and rounds then as the exact one, also below 2^-126. */
__attribute__((used, aligned(32))) static const uint64_t fma_low29[4] __asm__("pp_fma_low29") = {
        0x1FFFFFFF, 0x1FFFFFFF, 0x1FFFFFFF, 0x1FFFFFFF};
#define ONE64 UINT64_C(0x3FF0000000000000)
__attribute__((used, aligned(32))) static const uint64_t fma_one[4] __asm__("pp_fma_one") = {ONE64, ONE64, ONE64, ONE64};
__attribute__((used, aligned(32))) static const uint64_t fma_half[4] __asm__("pp_fma_half") = {
        ONE64 | 0x10000000, ONE64 | 0x10000000, ONE64 | 0x10000000, ONE64 | 0x10000000};
#define FMA_FOUR_EXACT                                                                                                      \
    "subq $56, %rsp\n\tmovups %xmm0, (%rsp)\n\tmovups %xmm1, 16(%rsp)\n\tmovups %xmm2, 32(%rsp)\n\t"                          \
    "vcvtps2pd %xmm3, %ymm0\n\tvcvtps2pd %xmm2, %ymm2\n\tvcvtps2pd %xmm1, %ymm1\n\tvmulpd %ymm2, %ymm0, %ymm0\n\t"            \
    "vaddpd %ymm1, %ymm0, %ymm3\n\tvsubpd %ymm0, %ymm3, %ymm4\n\tvsubpd %ymm4, %ymm3, %ymm5\n\t"                              \
    "vsubpd %ymm5, %ymm0, %ymm5\n\tvsubpd %ymm4, %ymm1, %ymm4\n\tvaddpd %ymm4, %ymm5, %ymm4\n\t" /* what is lost */          \
    "vxorpd %ymm0, %ymm0, %ymm0\n\tvcmppd $12, %ymm0, %ymm4, %ymm0\n\tvxorpd %ymm3, %ymm4, %ymm5\n\t"                         \
    "vpsrad $31, %xmm5, %xmm1\n\tvpshufd $0xF5, %xmm1, %xmm1\n\tvpand %xmm0, %xmm1, %xmm1\n\tvpaddq %xmm1, %xmm3, %xmm1\n\t"    \
    "vpsrlq $63, %xmm0, %xmm2\n\tvpor %xmm2, %xmm1, %xmm1\n\tvextractf128 $1, %ymm5, %xmm5\n\t"                               \
    "vextractf128 $1, %ymm0, %xmm0\n\tvextractf128 $1, %ymm3, %xmm3\n\tvpsrad $31, %xmm5, %xmm5\n\t"                          \
    "vpshufd $0xF5, %xmm5, %xmm5\n\tvpand %xmm0, %xmm5, %xmm5\n\tvpaddq %xmm5, %xmm3, %xmm3\n\tvpsrlq $63, %xmm0, %xmm0\n\t"    \
    "vpor %xmm0, %xmm3, %xmm3\n\tvcvtpd2psx %xmm1, %xmm1\n\tvcvtpd2psx %xmm3, %xmm3\n\tvmovlhps %xmm3, %xmm1, %xmm3\n\t"        \
    "vzeroupper\n\tmovups (%rsp), %xmm0\n\tmovups 16(%rsp), %xmm1\n\tmovups 32(%rsp), %xmm2\n\taddq $56, %rsp\n\tret"
ASM_FN(fmadd_four_exact) { __asm__(FMA_FOUR_EXACT); }
#define FMA_FOUR                                                                                                            \
    "vcvtps2pd %xmm0, %ymm3\n\tvcvtps2pd %xmm2, %ymm4\n\tvmulpd %ymm4, %ymm3, %ymm3\n\tvcvtps2pd %xmm1, %ymm4\n\t"            \
    "vaddpd %ymm4, %ymm3, %ymm3\n\tvandpd pp_fma_low29(%rip), %ymm3, %ymm4\n\tvorpd pp_fma_one(%rip), %ymm4, %ymm4\n\t"       \
    "vcmpeqpd pp_fma_half(%rip), %ymm4, %ymm4\n\tvtestpd %ymm4, %ymm4\n\tjnz 1f\n\t"                                         \
    "vcvtpd2psy %ymm3, %xmm0\n\tvzeroupper\n\tret\n\t"                                                                      \
    "1: movaps %xmm0, %xmm3\n\tcall 2f\n\tmovaps %xmm3, %xmm0\n\tret\n\t2: " FMA_FOUR_EXACT
ASM_FN(fmadd_four) { __asm__(FMA_FOUR); }
#define MINUS_B4 "pcmpeqd %xmm4, %xmm4\n\tpslld $31, %xmm4\n\tpxor %xmm4, %xmm1\n\t"
ASM_FN(fmsub_four) { __asm__(MINUS_B4 FMA_FOUR); }
ASM_FN(fmsub_four_exact) { /* b comes back as it was */
    __asm__(MINUS_B4 "call 3f\n\t" MINUS_B4 "ret\n\t3: " FMA_FOUR_EXACT);
}

/* The translator asks for an FMA3 instruction: it gets one, or a call. After x64_ldmxcsr_sib it wants the rounding mode and
 * the flags, elsewhere it wants the result. */
static int fma_soft, fma_flags;
static void emit_fma(X64Buf *b, void (*fn)(void), int a, int c, int add) {
    int first = a == X64_XMM3 ? X64_XMM3 : X64_XMM0;
    if (a != first || (c != X64_XMM2 && add == X64_XMM2))
        __builtin_trap(); /* seen when a new version is merged */
    if (c != X64_XMM2)
        x64_movdqa_xx(b, X64_XMM2, c);
    if (add != X64_XMM1)
        x64_movdqa_xx(b, X64_XMM1, add);
    x64_mov_ri64(b, X64_RDX, (uint64_t)(uintptr_t)fn);
    x64_emit8(b, 0xFF); /* call *%rdx */
    x64_emit8(b, 0xD2);
}
#define FMA_OP(name, soft)                                                                                                   \
    static inline void pp_##name(X64Buf *b, int a, int c, int add) {                                                        \
        if (fma_soft)                                                                                                       \
            emit_fma(b, soft, a, c, add);                                                                                   \
        else                                                                                                                \
            x64_##name(b, a, c, add);                                                                                       \
    }
FMA_OP(vfmadd213sd_xxx, fma_flags ? fmadd_exact : fmadd_double)
FMA_OP(vfmsub213sd_xxx, fma_flags ? fmsub_exact : fmsub_double)
FMA_OP(vfmadd213ss_xxx, fmadd_single)
FMA_OP(vfmsub213ss_xxx, fmsub_single)
FMA_OP(vfmadd213ps_xxx, a == X64_XMM3 ? fmadd_four_exact : fmadd_four)
FMA_OP(vfmsub213ps_xxx, a == X64_XMM3 ? fmsub_four_exact : fmsub_four)
#define x64_vfmadd213sd_xxx pp_vfmadd213sd_xxx
#define x64_vfmsub213sd_xxx pp_vfmsub213sd_xxx
#define x64_vfmadd213ss_xxx pp_vfmadd213ss_xxx
#define x64_vfmsub213ss_xxx pp_vfmsub213ss_xxx
#define x64_vfmadd213ps_xxx pp_vfmadd213ps_xxx
#define x64_vfmsub213ps_xxx pp_vfmsub213ps_xxx
#define x64_ldmxcsr_sib(b, base, idx, scale, disp) (fma_flags = 1, x64_ldmxcsr_sib(b, base, idx, scale, disp))
#define x64_stmxcsr_m(b, base, disp) (fma_flags = 0, x64_stmxcsr_m(b, base, disp))
#define x64_ldmxcsr_m(b, base, disp) (fma_flags = 0, x64_ldmxcsr_m(b, base, disp)) /* to nearest again */
/* Called when the translator prepares its memory. Its first routine (fp_eval_fn) wants the flags. PP_SOFT_FMA=1: on any
 * processor, for the tests. */
static void find_fma(X64Buf *b) {
    unsigned eax = 0, ebx = 0, ecx = 0, edx = 0;
    __get_cpuid(1, &eax, &ebx, &ecx, &edx);
    fma_soft = (ecx >> 27 & 3) == 3 && (!b->has_fma3 || getenv("PP_SOFT_FMA")); /* AVX, and the system saves it */
    b->has_fma3 |= fma_soft;
    fma_flags = 1;
}
