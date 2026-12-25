/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the history of the guest's disk. A state is a clone of the disk's files, made by this computer's file system
 * (APFS, btrfs, XFS): the two share their blocks until one of them changes, so it takes a second and no room at first. One at each
 * start, if the disk has changed since the last, then one an hour; between two requests of the guest, so it is what a power cut
 * would leave, which a journaled disk is made for (tools.c has the guest write what it holds just before). They are in a folder
 * beside the disk, "NAME history", as disks of their own. When they take too much, or the computer's disk is nearly full, the
 * oldest goes. On another file system (ext4, NTFS): no history, and the log says so. */
#include "history.h"
#include "usbdisk.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#ifndef _WIN32
#include <sys/ioctl.h>
#include <sys/statvfs.h>
#ifdef __APPLE__
#include <sys/clonefile.h>
#define st_mtim st_mtimespec
#else
#include <linux/fs.h>
#endif
enum { LONG = 1100, MOST_STATES = 100 };
static char disk[LONG], where[LONG];
static char opened[LONG]; /* the state that the guest has as a second disk */
static uint64_t limit;
static time_t last;

/* One file, its date too. Never a copy: that would take minutes, and the room. */
static int clone_file(const char *from, const char *to, const struct stat *s) {
#ifdef __APPLE__
    (void)s;
    return clonefile(from, to, 0);
#else
    int in = open(from, O_RDONLY | O_CLOEXEC), out = in < 0 ? -1 : open(to, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    int bad = out < 0 || (s->st_size && ioctl(out, FICLONE, in)) || futimens(out, (struct timespec[2]){s->st_atim, s->st_mtim}), e = errno;
    if (in >= 0)
        close(in);
    if (out >= 0)
        close(out);
    errno = e;
    return bad ? -1 : 0;
#endif
}
/* What to do with each file of a disk (a folder, "bands" in it, or one file); 0 when all went well. */
static int each(const char *path, int depth, int (*work)(const char *file, const struct stat *, void *), void *opaque) {
    struct stat s;
    if (lstat(path, &s))
        return -1;
    if (S_ISDIR(s.st_mode) && depth < 3) {
        DIR *d = opendir(path);
        int bad = !d;
        for (struct dirent *e; !bad && (e = readdir(d));) {
            char next[LONG];
            if (strcmp(e->d_name, ".") && strcmp(e->d_name, ".."))
                bad = (size_t)snprintf(next, sizeof next, "%s/%s", path, e->d_name) >= sizeof next || each(next, depth + 1, work, opaque);
        }
        if (d)
            closedir(d);
        if (bad)
            return -1;
    }
    return work(path, &s, opaque);
}
static int remove_one(const char *file, const struct stat *s, void *none) {
    (void)none;
    return S_ISDIR(s->st_mode) ? rmdir(file) : unlink(file);
}
struct pair {
    size_t skip;    /* the beginning of the first disk's paths */
    const char *to; /* the other disk */
    uint64_t bytes;
};
static int clone_one(const char *file, const struct stat *s, void *opaque) {
    struct pair *p = opaque;
    char to[LONG];
    if (S_ISDIR(s->st_mode))
        return 0;
    if ((size_t)snprintf(to, sizeof to, "%s%s", p->to, file + p->skip) >= sizeof to)
        return -1;
    return clone_file(file, to, s);
}
static int differs(const char *file, const struct stat *s, void *opaque) { /* the bytes that are not in the other one */
    struct pair *p = opaque;
    char other[LONG];
    struct stat o;
    if (!S_ISDIR(s->st_mode) && ((size_t)snprintf(other, sizeof other, "%s%s", p->to, file + p->skip) >= sizeof other || stat(other, &o) ||
                                 o.st_size != s->st_size || o.st_mtim.tv_sec != s->st_mtim.tv_sec || o.st_mtim.tv_nsec != s->st_mtim.tv_nsec))
        p->bytes += (uint64_t)s->st_blocks * 512;
    return 0;
}
static uint64_t alone(const char *state, const char *next) {
    struct pair p = {strlen(state), next, 0};
    each(state, 0, differs, &p);
    return p.bytes;
}
static void place_of(const char *of, char to[LONG]) { /* "/x/Tiger.sparsebundle": "/x/Tiger history" */
    const char *name = strrchr(of, '/'), *dot = strrchr(of, '.');
    snprintf(to, LONG, "%.*s history", (int)(dot && dot > name ? dot - of : (long)strlen(of)), of);
}
static int newest_first(const void *a, const void *b) { return strcmp(((const struct pp_state *)b)->name, ((const struct pp_state *)a)->name); }
int pp_history_list(const char *of, struct pp_state *to, int most) {
    char place[LONG];
    int n = 0, y, m, d, h, mi;
    place_of(of, place);
    DIR *f = opendir(place);
    for (struct dirent *e; f && n < most && (e = readdir(f));) {
        if (sscanf(e->d_name, "%4d-%2d-%2d %2d.%2d", &y, &m, &d, &h, &mi) != 5)
            continue;
        snprintf(to[n].name, sizeof to[n].name, "%.16s", e->d_name);
        if ((size_t)snprintf(to[n].path, LONG, "%s/%s", place, e->d_name) < LONG)
            n++;
    }
    if (f)
        closedir(f);
    qsort(to, (size_t)n, sizeof *to, newest_first);
    for (int i = 0; i < n; i++)
        to[i].bytes = alone(to[i].path, i ? to[i - 1].path : of);
    return n;
}
static void make_room(void) { /* the newest one always stays */
    static struct pp_state s[MOST_STATES + 8];
    int n = pp_history_list(disk, s, MOST_STATES + 8), keep = 0;
    uint64_t sum = 0;
    while (keep < n && keep < MOST_STATES && (!keep || sum + s[keep].bytes <= limit))
        sum += s[keep++].bytes;
    for (struct statvfs v; n > 1 && !statvfs(where, &v);) {
        uint64_t free_bytes = (uint64_t)v.f_bavail * v.f_frsize, all = (uint64_t)v.f_blocks * v.f_frsize;
        if ((n <= keep && free_bytes > all / 20 && free_bytes > (4ull << 30)) || !strcmp(s[n - 1].path, opened))
            break;
        fprintf(stderr, "history: %s goes\n", s[--n].name);
        if (each(s[n].path, 0, remove_one, NULL))
            break;
    }
}
/* running: the machine has the disk. */
static void state(int running) {
    static struct pp_state s[1 + MOST_STATES + 8];
    char making[LONG], path[LONG], date[24];
    const char *end = strrchr(disk, '.');
    struct stat st;
    struct timespec t0, t1;
    time_t now = time(NULL);
    last = now;
    if (!running && pp_history_list(disk, s, MOST_STATES + 8) && !alone(disk, s[0].path)) {
        fprintf(stderr, "history: the disk is as it was on %s\n", s[0].name);
        return;
    }
    strftime(date, sizeof date, "%Y-%m-%d %H.%M", localtime(&now));
    if ((size_t)snprintf(path, sizeof path, "%s/%s%s", where, date, end && end > strrchr(disk, '/') ? end : "") >= sizeof path ||
        (size_t)snprintf(making, sizeof making, "%s/.making", where) >= sizeof making || !stat(path, &st))
        return;
    mkdir(where, 0700);
    each(making, 0, remove_one, NULL); /* one that was cut short */
    clock_gettime(CLOCK_MONOTONIC, &t0);
    int folder = !stat(disk, &st) && S_ISDIR(st.st_mode), bad = 0;
    if (running)
        pp_disk_hold(1);
#ifdef __APPLE__
    bad = clonefile(disk, making, 0);
#else
    if (folder) {
        char bands[LONG + 8];
        snprintf(bands, sizeof bands, "%s/bands", making);
        bad = mkdir(making, 0700) || mkdir(bands, 0700);
    }
    struct pair p = {strlen(disk), making, 0};
    bad = bad || each(disk, 0, clone_one, &p);
#endif
    int e = errno;
    if (running)
        pp_disk_hold(0);
    (void)folder;
    clock_gettime(CLOCK_MONOTONIC, &t1);
    if (!bad && !rename(making, path)) {
        fprintf(stderr, "history: %s kept, in %ld ms\n", date, (long)((t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000));
        make_room();
        return;
    }
    each(making, 0, remove_one, NULL);
    rmdir(where); /* if nothing is in it */
    if (e == EOPNOTSUPP || e == ENOTTY || e == EXDEV || e == EINVAL)
        limit = 0; /* not on this disk, ever */
    fprintf(stderr, "history: none: %s\n", limit ? strerror(e) : "the file system of the disk cannot clone (APFS, btrfs, XFS can)");
}
void pp_history_start(const char *of, unsigned most) {
    if (!most || !*of || strlen(of) > LONG - 200 || !strchr(of, '/'))
        return;
    strcpy(disk, of);
    for (size_t n = strlen(disk); n > 1 && disk[n - 1] == '/';)
        disk[--n] = 0;
    place_of(disk, where);
    limit = (uint64_t)most << 30;
    state(0);
}
int pp_history_due(void) {
    const char *lab = getenv("PP_HISTORY_EVERY"); /* seconds, for the lab */
    return limit && time(NULL) - last >= (lab ? atoi(lab) : 3600);
}
void pp_history_now(void) {
    if (limit)
        state(1);
}
int pp_history_show(const char *path) { /* its changes stay in memory: the state remains what it was */
    int e = pp_media(path, 2, 2);
    if (!e)
        snprintf(opened, sizeof opened, "%s", path ? path : "");
    return e;
}
#else /* NTFS does not clone */
void pp_history_start(const char *of, unsigned most) { (void)of, (void)most; }
int pp_history_due(void) { return 0; }
void pp_history_now(void) {}
int pp_history_list(const char *of, struct pp_state *to, int most) { return (void)of, (void)to, (void)most, 0; }
int pp_history_show(const char *path) { return (void)path, 1; }
#endif
