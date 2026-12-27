/* SPDX-License-Identifier: GPL-2.0-or-later */
/* See threads.h. Linux: all of it is in /proc/self/task. Only with the setting jitcounters, but for the names. */
#ifdef __linux__
#include "threads.h"
#include <dirent.h>
#include <link.h>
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

enum { MOST = 64, LATE = 150 /* ms */, REPORTS = 12, WATCHED = 16, SPOTS = 4096, PARTS = 160, PROGRAMS = 128 };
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
static void programs(struct watched *w, uint32_t sum, int all) {
    char line[600];
    int at = snprintf(line, sizeof line, "%s: %s works for", all ? "profile" : "places", w->name), none = at;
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
    programs(w, sum, all);
}
void pp_threads_end(void) {
    for (int i = 0; i < WATCHED && watched[i]; i++)
        spots(watched[i], 80, 1);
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
            spots(watched[i], 6, 0);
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
