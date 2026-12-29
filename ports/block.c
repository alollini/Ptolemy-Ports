/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: upstream's disks (src/block.c), whole and untouched, with four things more.
 *
 * A real disk of this computer, that usbdisk.cpp has opened and hands over as "/dev/fd/N". It can be written, is as long as its
 * device says, and usbdisk.cpp hears of each write, to have it on the disk itself two seconds later at most.
 *
 * No room left on this computer's disk. An error here would be a broken disk for the guest, and files lost. So the write waits,
 * the machine too, and the user is told (main.c); it goes on when there is room.
 *
 * An image is in one emulator at a time.
 *
 * A moment without any work, for the history. */
#include "sss/disk_lock.h"
#include "usbdisk.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/fs.h>
#include <sys/ioctl.h>
#endif
#ifdef __APPLE__
#include <sys/disk.h>
#include <sys/ioctl.h>
#endif
void (*pp_on_write)(void);    /* a real disk was written */
int (*pp_on_full)(int tries); /* no room: waits a little; 0: the program ends. -1: there is room again */

static int waits_for_room(int e, int *tries) {
    return (e == ENOSPC
#ifdef EDQUOT
            || e == EDQUOT
#endif
            ) && pp_on_full && pp_on_full((*tries)++);
}
static _Atomic int in_use = -1; /* the real disk's number for the machine */
static ssize_t late_pwrite(int fd, const void *p, size_t n, off_t at) {
    int tries = 0;
    ssize_t done;
    while ((done = pwrite(fd, p, n, at)) < 0 && waits_for_room(errno, &tries))
        ;
    if (tries)
        pp_on_full(-1);
    if (fd == in_use && pp_on_write)
        pp_on_write();
    return done;
}
static int late_openat(int dir, const char *name, int how, int mode) {
    int tries = 0, f;
    while ((f = openat(dir, name, how, mode)) < 0 && waits_for_room(errno, &tries))
        ;
    if (tries)
        pp_on_full(-1);
    return f;
}
#define LATE_OPENAT(dir, name, how, mode, ...) late_openat(dir, name, how, mode)
#undef openat /* Windows: compat/win has its own */
#undef pwrite
#define openat(...) LATE_OPENAT(__VA_ARGS__, 0, 0)
#define pwrite late_pwrite
#ifndef _WIN32
static _Thread_local int real; /* the file being opened is one */
static int real_open(const char *path, int how, int mode) {
    real = !strncmp(path, "/dev/fd/", 8);
    if (!real)
        return open(path, how, mode);
    int f = -1;
#ifdef __linux__ /* only read: a descriptor of its own, that cannot write whatever comes (the one handed over can) */
    char own[40];
    snprintf(own, sizeof own, "/proc/self/fd/%d", atoi(path + 8));
    if ((how & O_ACCMODE) == O_RDONLY)
        f = open(own, O_RDONLY | O_CLOEXEC);
#endif
    if (f < 0)
        f = dup(atoi(path + 8));
    if (f >= 0)
        fcntl(f, F_SETFD, FD_CLOEXEC);
    if (f >= 0 && (how & O_ACCMODE) == O_RDWR)
        in_use = f;
    return f;
}
static int real_fstat(int fd, struct stat *s) {
    int e = fstat(fd, s);
#ifdef __linux__
    uint64_t n;
    if (!e && real && S_ISBLK(s->st_mode) && !ioctl(fd, BLKGETSIZE64, &n))
        s->st_mode = S_IFREG | 0600, s->st_size = (off_t)n;
#elif defined __APPLE__
    uint32_t size;
    uint64_t n;
    if (!e && real && S_ISCHR(s->st_mode) && !ioctl(fd, DKIOCGETBLOCKSIZE, &size) && size == 512 && !ioctl(fd, DKIOCGETBLOCKCOUNT, &n))
        s->st_mode = S_IFREG | 0600, s->st_size = (off_t)(n * 512);
#endif
    return e;
}
#define PP_OPEN(path, how, mode, ...) real_open(path, how, mode)
#define open(...) PP_OPEN(__VA_ARGS__, 0, 0)
#define fstat real_fstat
#endif
#ifdef _WIN32
static _Thread_local int taking; /* a disk is being opened: without sharing it */
#undef open
#define IMAGE_OPEN(path, how, ...) (taking && !((how) & O_DIRECTORY) ? pp_open_alone(path, how) : pp_open(path, how))
#define open(...) IMAGE_OPEN(__VA_ARGS__, 0)
#endif
#define pt_block_open upstreams_open
#define pt_block_close upstreams_close
#include "../src/block.c"
#undef pt_block_open
#undef pt_block_close
/* A disk image is in one emulator at a time: two would each keep their own idea of what is in it, and damage it. The lock is
 * ShapeShiftShaver's (sss/disk_lock.h: the same file, the same lock, so each sees the other), kept as long as the disk is open.
 * Windows has none: there the file is opened without sharing it, as ShapeShiftShaver does; a .sparsebundle by its "token". */
static struct {
    PtBlock *b;
    int fd;
} held[16];
static pthread_mutex_t held_lock = PTHREAD_MUTEX_INITIALIZER;
static int hold(const char *path, int only_read) { /* -1: nothing to keep; -2: another emulator has it */
#ifndef _WIN32
    return disk_lock_path(path, only_read);
#else
    char token[4 * PATH_MAX];
    struct stat st;
    if (stat(path, &st) || !S_ISDIR(st.st_mode))
        return -1;
    snprintf(token, sizeof token, "%s/token", path);
    const int fd = pp_open_alone(token, (only_read ? O_RDONLY : O_RDWR) | O_CLOEXEC);
    return fd < 0 && errno == EWOULDBLOCK ? -2 : fd;
#endif
}
int pt_block_close(PtBlock *b) {
    int e = upstreams_close(b);
    pthread_mutex_lock(&held_lock);
    for (unsigned i = 0; b && i < sizeof held / sizeof *held; i++)
        if (held[i].b == b)
            close(held[i].fd), held[i].b = NULL;
    pthread_mutex_unlock(&held_lock);
    return e;
}
PtBlock *pt_block_open(const char *path, int writable, PtEvent *completion) {
    if (!strncmp(path, "/dev/", 5))
        return upstreams_open(path, writable, completion);
    PtBlock *b = NULL;
    int fd = -1, e = EWOULDBLOCK;
    for (int tries = 0; tries < 30 && e == EWOULDBLOCK; tries++) { /* 3 s: the one that ends lets it go, us at a restart too */
        if (tries)
            usleep(100000);
        if ((fd = hold(path, writable != 1)) == -2)
            continue;
#ifdef _WIN32
        taking = 1;
#endif
        b = upstreams_open(path, writable, completion);
        e = b ? 0 : errno;
#ifdef _WIN32
        taking = 0;
#endif
        if (!b && fd >= 0)
            close(fd);
    }
    pthread_mutex_lock(&held_lock);
    for (unsigned i = 0; b && fd >= 0 && i < sizeof held / sizeof *held; i++)
        if (!held[i].b) {
            held[i].b = b, held[i].fd = fd;
            break;
        }
    pthread_mutex_unlock(&held_lock);
    errno = e;
    return b;
}
int pp_block_writable(const PtBlock *b) { return b->writable; }
int pp_block_busy(const char *path) { /* disks.h */
    PtEvent none = {0};
    PtBlock *b = pt_block_open(path, 1, &none);
    const int busy = !b && errno == EWOULDBLOCK;
    pt_block_close(b);
    return busy;
}
void pp_block_hold(PtBlock *b, int on) { /* history.c: the machine's requests wait, none is half done */
    if (!on) {
        pthread_mutex_unlock(&b->mutex);
        return;
    }
    pthread_mutex_lock(&b->mutex);
    while (b->started != b->completed) {
        pthread_mutex_unlock(&b->mutex);
        usleep(500);
        pthread_mutex_lock(&b->mutex);
    }
}
