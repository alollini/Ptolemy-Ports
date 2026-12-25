/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: upstream's disks (src/block.c), whole and untouched, with one kind more: a real disk of this computer, that
 * usbdisk.cpp has opened and hands over as "/dev/fd/N". It can be written, is as long as its device says, and usbdisk.cpp hears
 * of each write, to have it on the disk itself two seconds later at most. And a moment without any work, for the history. */
#include "usbdisk.h"
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __linux__
#include <linux/fs.h>
#endif
#ifdef __APPLE__
#include <sys/disk.h>
#endif
#ifndef _WIN32
static _Thread_local int real; /* the file being opened is one */
static _Atomic int in_use = -1; /* its number for the machine */
static int real_open(const char *path, int how, int mode) {
    real = !strncmp(path, "/dev/fd/", 8);
    if (!real)
        return open(path, how, mode);
    int f = dup(atoi(path + 8));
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
static ssize_t real_pwrite(int fd, const void *p, size_t n, off_t at) {
    ssize_t done = pwrite(fd, p, n, at);
    if (fd == in_use)
        pp_usb_wrote();
    return done;
}
#define PP_OPEN(path, how, mode, ...) real_open(path, how, mode)
#define open(...) PP_OPEN(__VA_ARGS__, 0, 0)
#define fstat real_fstat
#define pwrite real_pwrite
#endif
#include "../src/block.c"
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
