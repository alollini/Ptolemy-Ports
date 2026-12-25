/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Linux: on which processors of this computer the threads run.
 *
 * A processor is the faster the fewer of its cores are awake: a Mac Pro of 2013 runs at 3.5 GHz with one, 3.4 with two, 3.0 with
 * six. Linux wakes each thread on whichever core is free, and so keeps several awake for little. The G4's thread can have a core
 * of its own instead, the others sharing a second one. Whether that is better depends on the processor, on Linux and on what else
 * runs: so both ways are tried by turns, while the Mac works, and the better one stays. Measured on the G4's thread: the clock of
 * its core (multiplications that wait for each other, three cycles each on Intel's and AMD's), less the time that it waited for a
 * place; and how long the others waited. One line in log.txt says it. Setting "cores": auto; free (Linux does it); own. */
#ifdef __linux__
#include "cores.h"
#include <dirent.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

enum { FREE, OWN, TURNS = 24, SAMPLES = 24, STEP = 25000000 }; /* 24 turns of 24 samples, one in 25 ms: 15 s of work */
static cpu_set_t all, his, theirs;
static int state = -1, g4, way, turn, samples, his_cpu, their_cpu; /* state: -1 not begun, 0 done, 1 trying */
static struct {
    double ghz, run, wait, others, wall;
    unsigned n;
} seen[2];

static uint64_t clock_ns(clockid_t c) {
    struct timespec t;
    clock_gettime(c, &t);
    return (uint64_t)t.tv_sec * 1000000000 + (uint64_t)t.tv_nsec;
}
/* A small file of /sys or /proc about a processor or a thread, "" without it. */
static const char *about(char *to, size_t room, const char *path, int n) {
    char name[128];
    snprintf(name, sizeof name, path, n);
    FILE *f = fopen(name, "r");
    if (!f || !fgets(to, (int)room, f))
        *to = 0;
    if (f)
        fclose(f);
    return to;
}
#define ABOUT(path, n) about((char[256]){0}, 256, path, n)
/* Two cores with the same last cache, the fastest there are, and not the first one if possible: devices interrupt that one. */
static int choose(void) {
    struct {
        int cpu;
        long speed;
        char cache[256];
    } core[CPU_SETSIZE], one;
    int n = 0;
    for (int cpu = 0; cpu < CPU_SETSIZE; cpu++) {
        if (!CPU_ISSET(cpu, &all) || atoi(ABOUT("/sys/devices/system/cpu/cpu%d/topology/thread_siblings_list", cpu)) != cpu)
            continue;
        one.cpu = cpu, one.speed = atol(ABOUT("/sys/devices/system/cpu/cpu%d/cpufreq/cpuinfo_max_freq", cpu));
        about(one.cache, sizeof one.cache, "/sys/devices/system/cpu/cpu%d/cache/index3/shared_cpu_list", cpu);
        int at = n++; /* the fastest first; among equals the first core last */
        for (; at && (one.speed > core[at - 1].speed || (one.speed == core[at - 1].speed && !core[at - 1].cpu)); at--)
            core[at] = core[at - 1];
        core[at] = one;
    }
    for (int i = 1; i < n; i++)
        if (!strcmp(core[0].cache, core[i].cache)) {
            CPU_ZERO(&his);
            CPU_ZERO(&theirs);
            CPU_SET(his_cpu = core[0].cpu, &his);
            their_cpu = core[i].cpu;
            for (int cpu = 0; cpu < CPU_SETSIZE; cpu++)
                if (CPU_ISSET(cpu, &all) && atoi(ABOUT("/sys/devices/system/cpu/cpu%d/topology/thread_siblings_list", cpu)) == their_cpu)
                    CPU_SET(cpu, &theirs);
            return 1;
        }
    return 0;
}
/* Each thread of the program at its place. A new thread begins where the one that made it was: done again now and then. */
static void place(int own) {
    DIR *d = opendir("/proc/self/task");
    for (struct dirent *e; d && (e = readdir(d));) {
        int t = atoi(e->d_name);
        if (t > 0)
            sched_setaffinity(t, sizeof all, !own ? &all : t == g4 ? &his : &theirs);
    }
    if (d)
        closedir(d);
}
/* How long the G4's thread, and all the others, have run and waited for a place, in seconds. */
static void waits(double *run, double *wait, double *others) {
    DIR *d = opendir("/proc/self/task");
    *others = 0;
    for (struct dirent *e; d && (e = readdir(d));) {
        int t = atoi(e->d_name);
        unsigned long long r = 0, w = 0;
        if (t < 1 || sscanf(ABOUT("/proc/self/task/%d/schedstat", t), "%llu %llu", &r, &w) != 2)
            continue;
        if (t == g4)
            *run = r / 1e9, *wait = w / 1e9;
        else
            *others += w / 1e9;
    }
    if (d)
        closedir(d);
}
static double ghz(void) { /* now, here; the best of three: an interrupt can fall into one */
#ifdef __x86_64__
    double best = 0;
    for (int i = 0; i < 3; i++) {
        uint64_t x = 3, n = 1000, from = clock_ns(CLOCK_MONOTONIC);
        __asm__ volatile("1: imul %0, %0\n\timul %0, %0\n\timul %0, %0\n\timul %0, %0\n\tdec %1\n\tjnz 1b" : "+r"(x), "+r"(n) : : "cc");
        double now = 12000.0 / (double)(clock_ns(CLOCK_MONOTONIC) - from);
        best = now > best ? now : best;
    }
    return best;
#else
    return 0;
#endif
}
static double speed(int w) { return seen[w].n ? seen[w].ghz / seen[w].n * seen[w].run / (seen[w].run + seen[w].wait) : 0; }
void pp_cores(void) {
    static uint64_t next, wall, cpu;
    static double run, wait, others, began;
    static int set; /* by the settings */
    uint64_t now = clock_ns(CLOCK_MONOTONIC), used;
    if (now < next)
        return;
    if (state < 0) {
        const char *want = getenv("PP_CORES");
        g4 = (int)syscall(SYS_gettid);
        state = (!want || strcmp(want, "free")) && !sched_getaffinity(0, sizeof all, &all) && choose() && ghz() > 0;
        way = set = state && want && !strcmp(want, "own");
        if (way)
            state = 0, place(OWN), fprintf(stderr, "cores: the G4's thread on processor %d, the others on core %d, as the settings say\n", his_cpu, their_cpu);
    }
    if (!state) { /* decided; and looked at again, now and then: a 3D card may give the others more to do than at the start */
        next = now + 10000000000;
        if (way == OWN) {
            double late = others, since = began;
            place(OWN), waits(&run, &wait, &others), began = now / 1e9;
            if (since && !set && others - late > (began - since) / 10)
                place(way = FREE), fprintf(stderr, "cores: the others wait %.0f %% of the time now: left to Linux\n", (others - late) / (began - since) * 100);
        }
        return;
    }
    used = clock_ns(CLOCK_THREAD_CPUTIME_ID); /* and what it waited: it would have run then */
    unsigned long long waited = 0;
    (void)!sscanf(ABOUT("/proc/self/task/%d/schedstat", g4), "%*u %llu", &waited);
    used += waited;
    int busy = wall && used - cpu > (now - wall) / 10 * 8;
    wall = now, cpu = used, next = now + STEP;
    if (!busy)
        return; /* a Mac at rest says nothing of speed */
    if (samples == 2) /* the first two: threads and clocks settle */
        waits(&run, &wait, &others), began = now / 1e9;
    else if (samples > 2)
        seen[way].ghz += ghz(), seen[way].n++;
    if (++samples < SAMPLES)
        return;
    double r, w, o;
    waits(&r, &w, &o);
    seen[way].run += r - run, seen[way].wait += w - wait, seen[way].others += o - others, seen[way].wall += now / 1e9 - began;
    samples = 0;
    if (++turn < TURNS) {
        place(way ^= 1);
        return;
    }
    state = 0, began = 0;
    double late[2] = {seen[FREE].others / seen[FREE].wall * 100, seen[OWN].others / seen[OWN].wall * 100};
    way = speed(OWN) > speed(FREE) * 1.005 && late[OWN] < late[FREE] + 3;
    place(way);
    fprintf(stderr, "cores: the G4's thread at %.2f GHz where Linux puts it, %.2f on a core of its own (processor %d, the others on core %d); "
            "the others waited %.1f and %.1f %% of the time: %s\n", speed(FREE), speed(OWN), his_cpu, their_cpu, late[FREE], late[OWN],
            way ? "kept on its own" : "left to Linux");
}
void pp_cores_free(void) { /* before this program becomes another: it would keep its thread's place */
    if (state >= 0)
        place(FREE);
}
#endif
