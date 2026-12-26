/* SPDX-License-Identifier: GPL-2.0-or-later */
/* prof.h - where the time goes, for the lab (Linux): make -C ports B=/tmp/prof CFLAGS="-DPP_PROF -g", then PP_PROF=FILE as environment.
 * 1000 samples a second of processor time; from kill -s RTMIN+3 to the next one, or all. ports/lab/prof.py names the functions.
 * Included at the end of translator.c. A sample: the host's pc, the PowerPC block it was in (or 0), MSR, the thread. */
#include <signal.h>
#include <sys/syscall.h>
#include <time.h>
#include <ucontext.h>
typedef struct {
    uint64_t rip;
    uint32_t pc, msr, tid, off;
} Sample;
static Sample prof_all[1 << 20];
static _Atomic uint32_t prof_n;
static volatile int prof_on = 1;
extern char __executable_start;
static void prof_tick(int sig, siginfo_t *si, void *uc) {
    (void)sig, (void)si;
    uint64_t rip = (uint64_t)((ucontext_t *)uc)->uc_mcontext.gregs[REG_RIP];
    uint32_t n;
    if (!prof_on || (n = atomic_fetch_add(&prof_n, 1)) >= sizeof prof_all / sizeof *prof_all)
        return;
    Sample s = {.rip = rip, .tid = (uint32_t)syscall(SYS_gettid)};
    CPU *c = cpu_states[0].cpu;
    if (c)
        s.msr = c->msr, s.pc = c->pc;
    if (code_start && rip >= (uint64_t)(uintptr_t)code_start && rip < (uint64_t)(uintptr_t)code_buf.end) {
        uint32_t lo = 0, hi = nblk; /* blocks lie in the order they were made */
        while (lo < hi) {
            uint32_t m = (lo + hi) / 2;
            if ((uint64_t)(uintptr_t)blk_meta[m].code <= rip)
                lo = m + 1;
            else
                hi = m;
        }
        s.pc = lo ? blk_meta[lo - 1].pc : 0;
        s.off = lo ? (uint32_t)(rip - (uint64_t)(uintptr_t)blk_meta[lo - 1].code) : 0;
        s.rip = 0;
    }
    prof_all[n] = s;
}
static void prof_write(void) {
    FILE *f = fopen(getenv("PP_PROF"), "wb");
    uint32_t n = atomic_load(&prof_n);
    if (f)
        fwrite(prof_all, sizeof *prof_all, n < 1u << 20 ? n : 1u << 20, f), fclose(f);
    char cmd[600];
    snprintf(cmd, sizeof cmd, "cp /proc/%d/maps '%s.maps'", (int)getpid(), getenv("PP_PROF"));
    (void)!system(cmd);
}
static void prof_mark(int sig) { /* start, then stop and write */
    (void)sig;
    static int marks;
    if (marks++ % 2 == 0)
        atomic_store(&prof_n, 0), prof_on = 1;
    else
        prof_on = 0, prof_write();
}
__attribute__((constructor)) static void prof_start(void) {
    if (!getenv("PP_PROF"))
        return;
    struct sigaction a = {.sa_sigaction = prof_tick, .sa_flags = SA_SIGINFO | SA_RESTART | SA_ONSTACK};
    static char alt[65536];
    sigaltstack(&(stack_t){.ss_sp = alt, .ss_size = sizeof alt}, NULL);
    sigaction(SIGRTMIN + 6, &a, NULL); /* not SIGPROF: SDL's threads start with it blocked */
    signal(SIGRTMIN + 3, prof_mark);
    atexit(prof_write);
}
/* On the emulated processor's thread: its own processor time is counted; with PP_PROF_ALL=1, the whole program's (profthr.py). */
static void prof_thread(void) {
    static timer_t t;
    if (!getenv("PP_PROF"))
        return;
    int all = getenv("PP_PROF_ALL") != NULL;
    struct sigevent e = {.sigev_notify = all ? SIGEV_SIGNAL : SIGEV_THREAD_ID, .sigev_signo = SIGRTMIN + 6};
    e._sigev_un._tid = (pid_t)syscall(SYS_gettid);
    if (timer_create(all ? CLOCK_PROCESS_CPUTIME_ID : CLOCK_THREAD_CPUTIME_ID, &e, &t) ||
        timer_settime(t, 0, &(struct itimerspec){{0, 1000000}, {0, 1000000}}, NULL))
        perror("profile");
    fprintf(stderr, "profile: thread %d\n", (int)e._sigev_un._tid);
}
