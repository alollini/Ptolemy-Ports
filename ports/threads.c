/* SPDX-License-Identifier: GPL-2.0-or-later */
/* See threads.h. Linux: all of it is in /proc/self/task. Only with the setting jitcounters, but for the names. */
#ifdef __linux__
#include "threads.h"
#ifdef __x86_64__
#include <cpuid.h>
#endif
#include <dirent.h>
#include <errno.h>
#include <link.h>
#include <linux/perf_event.h>
#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

enum { MOST = 64, LATE = 150 /* ms */, REPORTS = 12, WATCHED = 16, SPOTS = 4096, PARTS = 160, PROGRAMS = 128, COUNTERS = 40 };
static _Atomic uint64_t seen;

static uint64_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000;
}
static char *about(char *to, size_t room, int thread, const char *what) { /* "" without it */
    char name[64];
    snprintf(name, sizeof name, "/proc/self/task/%d/%s", thread, what);
    FILE *f = fopen(name, "r");
    if (!f || !fgets(to, (int)room, f))
        *to = 0;
    if (f)
        fclose(f);
    to[strcspn(to, "\n")] = 0;
    return to;
}
#define ABOUT(thread, what) about((char[256]){0}, 256, thread, what)
static int all(int *id) {
    int n = 0;
    DIR *d = opendir("/proc/self/task");
    for (struct dirent *e; d && n < MOST && (e = readdir(d));)
        if (atoi(e->d_name) > 0)
            id[n++] = atoi(e->d_name);
    if (d)
        closedir(d);
    return n;
}
void pp_thread(const char *name) { prctl(PR_SET_NAME, name); }

/* Where the time goes. A thread that works is looked at every 4 ms of its own processor time (Linux looks no more often): in translated code,
 * which PowerPC block, u for a program's; elsewhere, the place in this program (+) or in a library. ports/lab/prof.py names them. And for
 * which of the Mac's programs a G4 works: a system call of it counts too. */
static struct watched {
    int id;
    char name[16];
    uint32_t looks;
    struct spot {
        uint64_t key; /* bits 40 up: 1 the Mac's, 2 this program, 3... a library */
        uint32_t n, before;
    } spot[SPOTS];
    struct program {
        char name[17];
        uint32_t n, before;
    } program[PROGRAMS];
    int open, fd[COUNTERS]; /* the processor's counters */
    uint64_t count[COUNTERS], asked[COUNTERS], ran[COUNTERS];
} *watched[WATCHED];
static struct {
    uint64_t from, to, base;
    char name[24];
} part[PARTS];
static int parts;
static int each_part(struct dl_phdr_info *o, size_t size, void *unused) {
    (void)size, (void)unused;
    for (int i = 0; i < o->dlpi_phnum && parts < PARTS; i++)
        if (o->dlpi_phdr[i].p_type == PT_LOAD && o->dlpi_phdr[i].p_flags & PF_X) {
            const char *last = strrchr(o->dlpi_name, '/');
            part[parts].base = o->dlpi_addr, part[parts].from = o->dlpi_addr + o->dlpi_phdr[i].p_vaddr;
            part[parts].to = part[parts].from + o->dlpi_phdr[i].p_memsz;
            snprintf(part[parts++].name, sizeof part->name, "%s", last ? last + 1 : o->dlpi_name);
        }
    return 0;
}
int pp_guest_at(uint64_t place, uint32_t *pc) __attribute__((weak)); /* translator.c: that block of translated code; bit 0: a program's */
const char *pp_guest_who(void) __attribute__((weak)); /* translator.c: the Mac's program, NULL when it is not known */
static void look(int sig, siginfo_t *si, void *context) {
    struct watched *w = si->si_value.sival_ptr;
#ifdef __x86_64__
    uint64_t key = 0, at = (uint64_t)((ucontext_t *)context)->uc_mcontext.gregs[REG_RIP];
#else
    uint64_t key = 0, at = ((ucontext_t *)context)->uc_mcontext.pc;
#endif
    uint32_t pc;
    if (pp_guest_at && pp_guest_at(at, &pc))
        key = 1ull << 40 | pc;
    for (int k = 0; !key && k < parts; k++)
        if (at >= part[k].from && at < part[k].to)
            key = (uint64_t)(k + 2) << 40 | ((at - part[k].base) & ~15ull);
    key += !key;
    for (uint32_t n = 0, i = (uint32_t)((key ^ key >> 17) * 0x9E3779B97F4A7C15u >> 52); n < 64; n++, i = (i + 1) % SPOTS)
        if (!w->spot[i].key || w->spot[i].key == key) {
            w->spot[i].key = key, w->spot[i].n++;
            break;
        }
    const char *who = pp_guest_who && *w->name == 'G' ? pp_guest_who() : NULL;
    for (int i = 0; who && i < PROGRAMS; i++)
        if (!*w->program[i].name || !strncmp(w->program[i].name, who, 16)) {
            strncpy(w->program[i].name, who, 16), w->program[i].n++;
            break;
        }
    w->looks++, (void)sig;
}
static void look_at(int id, const char *name) {
    static int n;
    struct sigaction a = {.sa_sigaction = look, .sa_flags = SA_SIGINFO | SA_RESTART};
    timer_t t;
    for (int i = 0; i < n; i++)
        if (watched[i]->id == id)
            return;
    if (n == WATCHED)
        return;
    if (!n)
        dl_iterate_phdr(each_part, NULL), sigaction(SIGRTMIN + 6, &a, NULL); /* not SIGPROF: SDL's threads start with it blocked */
    watched[n] = calloc(1, sizeof **watched), watched[n]->id = id, snprintf(watched[n]->name, sizeof watched[n]->name, "%s", name);
    struct sigevent e = {.sigev_notify = SIGEV_THREAD_ID, .sigev_signo = SIGRTMIN + 6, .sigev_value.sival_ptr = watched[n]};
    e._sigev_un._tid = id;
    if (!timer_create((clockid_t)(~(unsigned)id << 3 | 6), &e, &t)) /* that thread's own clock: <linux/posix-timers.h> */
        timer_settime(t, 0, &(struct itimerspec){{0, 4000000}, {0, 4000000}}, NULL);
    n++;
}
static void programs(struct watched *w, int all) {
    char line[600];
    int at = snprintf(line, sizeof line, "%s: %s works for", all ? "profile" : "places", w->name), none = at;
    uint32_t sum = 0;
    for (int i = 0; i < PROGRAMS; i++)
        sum += w->program[i].n - (all ? 0 : w->program[i].before);
    for (int i = 0; i < PROGRAMS && *w->program[i].name && at < 560; i++) {
        struct program *p = &w->program[i];
        const uint32_t n = p->n - (all ? 0 : p->before);
        p->before = p->n;
        if (n * 100 >= sum * 2)
            at += snprintf(line + at, sizeof line - (size_t)at, " %.16s %.0f %%,", p->name, 100.0 * n / sum);
    }
    if (at > none)
        fprintf(stderr, "%.*s\n", at - 1, line);
}
static int more(const void *a, const void *b) { return (((const struct spot *)a)->n < ((const struct spot *)b)->n) - (((const struct spot *)a)->n > ((const struct spot *)b)->n); }
static void spots(struct watched *w, int most, int all) {
    static struct spot s[SPOTS];
    uint32_t sum = 0, mac = 0;
    char line[4096];
    for (int i = 0; i < SPOTS; i++) {
        s[i] = w->spot[i], s[i].n -= all ? 0 : s[i].before, w->spot[i].before = w->spot[i].n;
        sum += s[i].n, mac += s[i].key >> 40 == 1 ? s[i].n : 0;
    }
    if (sum < 25)
        return;
    qsort(s, SPOTS, sizeof *s, more);
    int at = snprintf(line, sizeof line, "%s: %s looked at %u times, %.0f %% in translated code:", all ? "profile" : "places", w->name, sum, 100.0 * mac / sum);
    for (int i = 0; i < most && s[i].n && at < 4000; i++) {
        uint32_t k = (uint32_t)(s[i].key >> 40), x = (uint32_t)s[i].key;
        at += k == 1 ? snprintf(line + at, sizeof line - (size_t)at, " %08x%s", x & ~1u, x & 1 ? "u" : "")
                     : snprintf(line + at, sizeof line - (size_t)at, " %s+%x", k ? part[k - 2].name : "?", x);
        at += snprintf(line + at, sizeof line - (size_t)at, ":%.1f", 100.0 * s[i].n / sum);
    }
    fprintf(stderr, "%s\n", line);
    programs(w, all);
}
void pp_threads_end(void) {
    for (int i = 0; i < WATCHED && watched[i]; i++)
        spots(watched[i], 80, 1);
}
/* What a G4's thread costs the computer's processor, by its own counters. Linux gives them to an ordinary account when
 * kernel.perf_event_paranoid is 2 or less; Debian says 3. Is it the code that is not there in time (caches,
 * page tables), the jumps, the memory? The numbers of Ivy Bridge (Mac Pro 2013, minis of 2012) are Intel's; other processors: the few that
 * Linux has a name for. "of": 'c' a share of the time, 'i' for a thousand instructions. */
#define RAW(name, of, code) {name, of, PERF_TYPE_RAW, code}
#define KNOWN(name, of, code) {name, of, PERF_TYPE_HARDWARE, PERF_COUNT_HW_##code}
#define CACHE(name, cache) {name, 'i', PERF_TYPE_HW_CACHE, PERF_COUNT_HW_CACHE_##cache | PERF_COUNT_HW_CACHE_RESULT_MISS << 16}
static const struct counter {
    const char *name;
    char of;
    uint32_t type;
    uint64_t code;
} ivy_bridge[] = {KNOWN("", 0, CPU_CYCLES), KNOWN("", 0, INSTRUCTIONS), RAW("nothing done", 'c', 0x40004A3), RAW("waits for a load", 'c', 0x60006A3),
        RAW("for code", 'c', 0x480), RAW("wrong jumps' price", 'c', 0x100030D), RAW("page tables: code", 'c', 0x485), RAW("loads", 'c', 0x8408), RAW("stores", 'c', 0x449),
        RAW("divides", 'c', 0x114), RAW("long prefixes", 'c', 0x187), RAW("wrong jumps", 'i', 0xC5), RAW("late jumps", 'i', 0x1FE6), RAW("code pages: large walked", 'i', 0x8085),
        RAW("second table", 'i', 0x1085), RAW("data pages: walked", 'i', 0x8108), RAW("second table", 'i', 0x45F), RAW("code from L2", 'i', 0x1024), RAW("beyond", 'i', 0x2024),
        RAW("loads from L2", 'i', 0x2D1), RAW("L3", 'i', 0x4D1), RAW("memory", 'i', 0x20D1), RAW("stores not handed on", 'i', 0x203), RAW("4K alias", 'i', 0x107),
        RAW("locked", 'i', 0x21D0), RAW("cleared: all", 'i', 0x10401C3), RAW("for code", 'i', 0x4C3), RAW("for order", 'i', 0x2C3), RAW("AVX to SSE", 'i', 0x10C1),
        RAW("SSE to AVX", 'i', 0x20C1), RAW("odd decimals", 'i', 0x1001ECA), RAW("uops from their cache", 'i', 0x879), RAW("decoded", 'i', 0x479), RAW("microcode", 'i', 0x3079)},
  any_other[] = {KNOWN("", 0, CPU_CYCLES), KNOWN("", 0, INSTRUCTIONS), KNOWN("wrong jumps", 'i', BRANCH_MISSES), CACHE("code pages not in the table", ITLB),
        CACHE("data pages", DTLB), CACHE("code not in L1", L1I), CACHE("loads not in L1", L1D), CACHE("in L3", LL)};
_Static_assert(sizeof ivy_bridge / sizeof *ivy_bridge <= COUNTERS, "COUNTERS");
static void processor(struct watched *w, double seconds) {
    static int never;
    const struct counter *c = any_other;
    int n = sizeof any_other / sizeof *any_other;
    char line[1600];
    double was[COUNTERS];
#ifdef __x86_64__
    unsigned a = 0, b, d, e;
    if (__get_cpuid(0, &a, &b, &d, &e) && b == 0x756E6547 && __get_cpuid(1, &a, &b, &d, &e) && ((a & 0xF0FF0) == 0x306A0 || (a & 0xF0FF0) == 0x306E0)) /* GenuineIntel */
        c = ivy_bridge, n = sizeof ivy_bridge / sizeof *ivy_bridge;
#endif
    for (int i = 0; i < n && !never; i++) {
        struct {
            uint64_t n, asked, ran;
        } now = {0};
        if (!w->open) {
            struct perf_event_attr x = {.type = c[i].type, .size = sizeof x, .config = c[i].code, .exclude_kernel = 1, .exclude_hv = 1,
                    .read_format = PERF_FORMAT_TOTAL_TIME_ENABLED | PERF_FORMAT_TOTAL_TIME_RUNNING};
            w->fd[i] = (int)syscall(SYS_perf_event_open, &x, w->id, -1, -1, PERF_FLAG_FD_CLOEXEC);
            if (i || w->fd[i] >= 0)
                continue;
            never = 1;
            if (errno == EACCES || errno == EPERM)
                fputs("processor: its counters are not for this account (until Linux starts again: sudo sysctl kernel.perf_event_paranoid=2)\n", stderr);
        } else if (w->fd[i] >= 0 && read(w->fd[i], &now, sizeof now) == (ssize_t)sizeof now && now.ran > w->ran[i])
            was[i] = (double)(now.n - w->count[i]) * (double)(now.asked - w->asked[i]) / (double)(now.ran - w->ran[i]);
        else
            was[i] = -1;
        w->count[i] = now.n, w->asked[i] = now.asked, w->ran[i] = now.ran;
    }
    if (!never && w->open && was[0] > 1e8 && was[1] > 0) { /* it worked */
        int at = snprintf(line, sizeof line, "processor: %s %.2f thousand million cycles a second, %.2f instructions a cycle;", w->name, was[0] / seconds / 1e9, was[1] / was[0]);
        for (int i = 2; i < n && at < 1500; i++)
            if (was[i] >= 0)
                at += snprintf(line + at, sizeof line - (size_t)at, c[i].of == 'c' ? " %s %.1f %%," : " %s %.2f,", c[i].name, was[i] * (c[i].of == 'c' ? 100 / was[0] : 1000 / was[1]));
        fprintf(stderr, "%.*s\n", at - 1, line);
    }
    w->open = 1;
}
/* How often the graphics card has interrupted this computer: a driver that waits for it has nothing else to go by. */
static unsigned long long interrupts(void) {
    char line[4096];
    unsigned long long sum = 0;
    FILE *f = fopen("/proc/interrupts", "r");
    while (f && fgets(line, sizeof line, f))
        if (strstr(line, "radeon") || strstr(line, "amdgpu") || strstr(line, "i915") || strstr(line, "nouveau")) {
            char *p = strchr(line, ':'), *end;
            for (; p && *p; p = end) {
                unsigned long long n = strtoull(p + 1, &end, 10);
                if (end == p + 1)
                    break;
                sum += n;
            }
        }
    if (f)
        fclose(f);
    return sum;
}
void pp_threads(void) {
    static struct each {
        int id;
        unsigned long long run, times;
    } before[MOST], last[MOST];
    static uint64_t since;
    static unsigned long long card;
    int id[MOST], n = all(id);
    char line[1024];
    double s = (double)(now_ms() - since) / 1000;
    int at = snprintf(line, sizeof line, "threads:");
    memcpy(last, before, sizeof last);
    memset(before, 0, sizeof before);
    for (int i = 0; i < n; i++) {
        unsigned long long run = 0, times = 0, r = 0, t = 0;
        sscanf(ABOUT(id[i], "schedstat"), "%llu %*u %llu", &run, &times);
        for (int k = 0; k < MOST; k++)
            if (last[k].id == id[i])
                r = last[k].run, t = last[k].times;
        double part = (double)(run - r) / s / 1e7;
        char *name = ABOUT(id[i], "comm");
        if (since && part >= 2 && (!strncmp(name, "G4", 2) || !strcmp(name, "card") || !strcmp(name, "radeon-cp"))) /* they compute: a look interrupts no call */
            look_at(id[i], name);
        if (since && part >= 0.5 && at < 900)
            at += snprintf(line + at, sizeof line - (size_t)at, " %s %.0f%% (%.0f/s),", name, part, (double)(times - t) / s);
        before[i].id = id[i], before[i].run = run, before[i].times = times;
    }
    unsigned long long c = interrupts();
    if (since)
        fprintf(stderr, "%s the card's interrupts %.0f/s\n", line, (double)(c - card) / s);
    for (int i = 0; i < WATCHED && watched[i]; i++)
        if (!strncmp(watched[i]->name, "G4", 2))
            spots(watched[i], 6, 0), processor(watched[i], s);
    card = c, since = now_ms();
}
/* When the first G4 has not been seen for a while: what each thread is doing, as Linux knows it - running (R) or not, where in Linux
 * it waits, and for what call (the number of x86-64's, and its second argument: which ioctl); not those that wait for each other. */
static void *watch(void *p) {
    pp_thread("watch");
    uint64_t told = 0;
    for (int reports = 0; reports < REPORTS; usleep(50000)) {
        uint64_t last = atomic_load(&seen), late = now_ms() - last;
        if (late < LATE || last == told)
            continue;
        told = last, reports++;
        int id[MOST], n = all(id), me = (int)syscall(SYS_gettid);
        char line[2048];
        int at = snprintf(line, sizeof line, "stall: the first G4 has not come back for %llu ms:", (unsigned long long)late);
        for (int i = 0; i < n && at < 1900; i++) {
            char state = '?', *stat = ABOUT(id[i], "stat"), *end = strrchr(stat, ')');
            unsigned long long call = 0, first = 0, second = 0;
            if (id[i] == me)
                continue;
            if (end)
                state = end[2];
            sscanf(ABOUT(id[i], "syscall"), "%llu %llx %llx", &call, &first, &second);
            if (state == 'S' && call == SYS_futex) /* waits for another thread: that one is the news */
                continue;
            at += snprintf(line + at, sizeof line - (size_t)at, " %s %c %.40s %llu/%llx;", ABOUT(id[i], "comm"), state, ABOUT(id[i], "wchan"), call, second);
        }
        fprintf(stderr, "%s\n", line);
    }
    return p;
}
void pp_seen(void) {
    pthread_t t;
    if (!atomic_exchange(&seen, now_ms()) && !pthread_create(&t, NULL, watch, NULL))
        pthread_detach(t);
}
#endif
