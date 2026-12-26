/* SPDX-License-Identifier: GPL-2.0-or-later */
/* See threads.h. Linux: all of it is in /proc/self/task. Only with the setting jitcounters, but for the names. */
#ifdef __linux__
#include "threads.h"
#include <dirent.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <time.h>
#include <unistd.h>

enum { MOST = 64, LATE = 150 /* ms */, REPORTS = 12 };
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
        if (since && part >= 0.5 && at < 900)
            at += snprintf(line + at, sizeof line - (size_t)at, " %s %.0f%% (%.0f/s),", ABOUT(id[i], "comm"), part, (double)(times - t) / s);
        before[i].id = id[i], before[i].run = run, before[i].times = times;
    }
    unsigned long long c = interrupts();
    if (since)
        fprintf(stderr, "%s the card's interrupts %.0f/s\n", line, (double)(c - card) / s);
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
