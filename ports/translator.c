/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: PsychoSync's translator from PowerPC to x86-64, epicycle/jit_x86_64.c, whole (what we corrected in it:
 * docs/manual.txt, section 2), with half the memory for its work, and with what Windows needs around it. The translated code
 * hands over arguments the way Linux and macOS do (rdi, rsi, rdx...), Windows' C functions expect them elsewhere (rcx, rdx,
 * r8...): both ways between the two pass through here. */
#include "x86_64_emit.h"
#include <time.h>
#include "fma.h"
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
    pp_call_c(b, X64_RAX);
}
#undef x64_call_r64
#define x64_call_r64 to_windows_call
/* From C to translated code: the compiler does it, once told. (A name before "(" only: the variable stays itself.) And
 * Windows starts a thread with a shorter old floating-point unit than fma.h counts on. */
static inline int x87_64_bits(void) {
    static const uint16_t cw = 0x37F;
    __asm__ volatile("fldcw %0" : : "m"(cw));
    return 0;
}
#define enter_fn(c, tlb, code, budget)                                                                                      \
    (x87_64_bits(), ((int (__attribute__((sysv_abi)) *)(CPU *, X64Tlb *, void *, int64_t))(void *)(enter_fn))(c, tlb, code, \
                                                                                                              budget))
#endif
/* Memory as the translator finds it, and the card's (nohv.c): it has asked for the page's rights before. */
#include "ppc.h"
uint8_t *pp_view(uint32_t ra, uint32_t n, int write);
static inline uint8_t *pp_pmem_at(CPU *c, uint32_t ra, uint32_t n, int write) {
    uint8_t *p = pmem_at(c, ra, n, write);
    return p ? p : pp_view(ra, n, write);
}
#define pmem_at pp_pmem_at
/* The processor's counter, read in place of the clock (nohv.c). Never further than a few hundredths of a second from its last
 * comparison with the clock: the counter runs on while the computer sleeps, the clock does not. */
static inline void pp_rdtsc(X64Buf *b, int32_t tsc_base) {
    enum { TSC_LIMIT = 1 << 26 }; /* the same in nohv.c */
    x64_rdtsc(b);
    x64_shl_ri64(b, X64_RDX, 32);
    x64_or_rr64(b, X64_RAX, X64_RDX);
    x64_mov_rm64(b, X64_RDX, X64_R12, tsc_base);
    x64_lea_rm64(b, X64_RDX, X64_RDX, TSC_LIMIT);
    x64_cmp_rr64(b, X64_RAX, X64_RDX);
    x64_cmovcc_rr64(b, X64_CC_A, X64_RAX, X64_RDX);
    x64_xor_rr32(b, X64_RDX, X64_RDX); /* the translator still adds edx on top of eax */
}
#define x64_rdtsc(b) pp_rdtsc(b, SHARED_OFF(tsc_base))
/* 256 MB of translated code are kept, not 512: Tiger starts as fast, and the rest stays with the computer. (128 MB: its
 * desktop takes half as long again.) Full, all of it is dropped and made again as needed. */
#define x64_buf_init(buf, mem, size) (x64_buf_init(buf, mem, (size) / 2), find_fma(buf))
/* What the translated code leaves to the interpreter: first our quicker way. */
#include "special.h"
#define ppc_altivec(c, in) (pp_vector(c, in) || ppc_altivec(c, in))
#define interp_step pp_step
#define PP_LEAVE pp_leave
#include "waits.h"
#include "../epicycle/jit_x86_64.c"
static void pp_emptied(uint32_t page) { /* special.h */
    uint32_t killed = 0;
    if (!codemap[page & 0xFFFFFu])
        return;
    pt_smp_stop_world();
    pthread_mutex_lock(&jit_compile_lock);
    kill_phys_locked(NULL, page & 0xFFFFFu, &killed);
    pthread_mutex_unlock(&jit_compile_lock);
    pt_smp_start_world();
}
/* For threads.c: the PowerPC block that a place of the translated code is from; bit 0: a program's, not the system's. */
int pp_guest_at(uint64_t place, uint32_t *pc) {
    const uint8_t *at = (const uint8_t *)(uintptr_t)place;
    if (!code_start || at < code_start || at >= code_buf.end)
        return 0;
    uint32_t lo = 0, hi = nblk; /* blocks lie in the order they were made */
    while (lo < hi) {
        uint32_t m = (lo + hi) / 2;
        if ((const uint8_t *)blk_meta[m].code <= at)
            lo = m + 1;
        else
            hi = m;
    }
    const CPU *c = cpu_states[pt_smp_self()].cpu;
    *pc = (lo ? blk_meta[lo - 1].pc : 0) | (c && c->msr & MSR_PR);
    return 1;
}
/* For threads.c: the name of the program that this G4 works for, as Mac OS X 10.4.11 has it: its kernel's current thread (SPRG1), the
 * thread's task, the task's process. NULL: not known, or another system. Its kernel's segment n is VSID n << 14. */
static const uint8_t *in_kernel(CPU *c, uint32_t ea) {
    const uint32_t sdr1 = c->spr[25], vsid = (ea >> 28) << 14, page = ea >> 12 & 0xffff;
    for (uint32_t second = 0; second < 2; second++)
        for (uint32_t i = 0; i < 8; i++) {
            const uint32_t h = second ? ~(vsid ^ page) : vsid ^ page;
            const uint8_t *p = pmem(c, (sdr1 & 0xffff0000) | (h & ((sdr1 & 0x1ff) << 10 | 0x3ff)) << 6 | i * 8, 8);
            if (p && be32(p) == (0x80000000u | vsid << 7 | second << 6 | page >> 10))
                return pmem(c, (be32(p + 4) & ~4095u) | (ea & 4095), 4);
        }
    return NULL;
}
const char *pp_guest_who(void) {
    CPU *c = cpu_states[pt_smp_self()].cpu;
    const uint8_t *p = c ? in_kernel(c, c->spr[273] + 604) : NULL;
    p = p ? in_kernel(c, be32(p) + 404) : NULL;
    p = p ? in_kernel(c, be32(p) + 195) : NULL;
    return p && *p > ' ' && *p < 127 ? (const char *)p : NULL;
}
/* The setting "jitcounters" (PT_PROFILE): what the translator did since the last time, a line in log.txt. It came back to C for
 * the reasons link to burst; miss: a page looked for; all to l1: what was forgotten (pp_forgot). The sums, and the instructions
 * left to the interpreter, come at the end: pt_x64_jit_stats(). Where the Mac was: threads.c. */
void pp_counters(uint64_t services, uint64_t naps, uint64_t asleep_ns, uint64_t gap_ns) {
    static const char *const name[] = {"blocks", "link", "ind", "interp", "fault", "budget", "so", "burst", "compiled", "killed", "kept", "flushes",
                                       "miss", "all", "wiped", "segments", "tlbie", "l1", "services", "naps", "asleep_ms", "code_ms", "compile_ms", "sync_ms", "interp_ms"};
    static uint64_t before[sizeof name / sizeof *name];
    const X64CpuState *st = &cpu_states[0];
#define EXITS(why) atomic_load(&st_exits[X64_EXIT_##why])
#define MS(ticks) (uint64_t)jit_ticks_to_ms(ticks)
    const uint64_t now[] = {st->blocks, EXITS(LINK_MISS), EXITS(IND), EXITS(INTERP), EXITS(FAULT), EXITS(BUDGET), EXITS(SO), EXITS(MMIO_BURST),
                            st_compiled, st_icbi_killed, st_icbi_kept, st_flushes, st->tlb_misses, pp_forgot[0], pp_forgot[1], pp_forgot[2],
                            pp_forgot[3], pp_forgot[4], services, naps, asleep_ns / 1000000, MS(st->vcpu_loop_ticks), MS(st->compile_ticks),
                            MS(st->sync_ticks), MS(st->interp_ticks)};
    char line[1024], clock[16];
    time_t t = time(NULL);
    strftime(clock, sizeof clock, "%H:%M:%S", localtime(&t));
    int n = snprintf(line, sizeof line, "counters %s:", clock);
    for (unsigned i = 0; i < sizeof now / sizeof *now; i++) {
        n += snprintf(line + n, sizeof line - (size_t)n, " %s=%llu", name[i], (unsigned long long)(now[i] - before[i]));
        before[i] = now[i];
    }
    fprintf(stderr, "%s gap_ms=%llu\n", line, (unsigned long long)(gap_ns / 1000000));
}
