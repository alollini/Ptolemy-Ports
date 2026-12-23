/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: PsychoSync's translator from PowerPC to x86-64, epicycle/jit_x86_64.c, whole and untouched, with half
 * the memory for its work, and with what Windows needs around it. The translated code hands over arguments the way Linux
 * and macOS do (rdi, rsi, rdx...), Windows' C functions expect them elsewhere (rcx, rdx, r8...): both ways between the two
 * pass through here. */
#include "x86_64_emit.h"
#ifdef _WIN32
/* From translated code to C: r11 holds the C function. Five whole numbers at most, never a floating one. */
__attribute__((naked, used)) static void to_windows(void) {
    __asm__("subq $56, %rsp\n\t"
            "movq %r8, 32(%rsp)\n\t"
            "movq %r9, 40(%rsp)\n\t"
            "movq %rcx, %r9\n\t"
            "movq %rdx, %r8\n\t"
            "movq %rsi, %rdx\n\t"
            "movq %rdi, %rcx\n\t"
            "call *%r11\n\t"
            "addq $56, %rsp\n\t"
            "ret");
}
static inline void to_windows_call(X64Buf *b, int r) {
    if (r != X64_R11)
        __builtin_trap(); /* upstream always takes r11: seen when a new version is merged */
    x64_mov_ri64(b, X64_RAX, (uint64_t)(uintptr_t)to_windows);
    x64_call_r64(b, X64_RAX);
}
#define x64_call_r64 to_windows_call
/* From C to translated code: the compiler does it, once told. (A name before "(" only: the variable stays itself.) */
#define enter_fn(c, tlb, code, budget) \
    ((int (__attribute__((sysv_abi)) *)(CPU *, X64Tlb *, void *, int64_t))(void *)(enter_fn))(c, tlb, code, budget)
#endif
/* 256 MB of translated code are kept, not 512: Tiger starts as fast, and the rest stays with the computer. (128 MB: its
 * desktop takes half as long again.) Full, all of it is dropped and made again as needed. */
#define x64_buf_init(buf, mem, size) x64_buf_init(buf, mem, (size) / 2)
#include "../epicycle/jit_x86_64.c"
