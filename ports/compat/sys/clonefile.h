/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A copy of a disk that shares its blocks until one of the two is written (macOS: APFS clones). Linux has the same on
 * btrfs and XFS; elsewhere, Windows included, the bytes are copied. Used to save an overlay. */
#pragma once
#include "../pp_compat.h"
#ifdef _WIN32
int pp_copy(const char *from, const char *to); /* refuses to replace a file */
#define clonefile(from, to, flags) pp_copy(from, to)
#else
#include <linux/fs.h>
#include <sys/ioctl.h>
static inline int clonefile(const char *from, const char *to, int flags) {
    (void)flags;
    char b[65536];
    ssize_t n = 0;
    int in = open(from, O_RDONLY | O_CLOEXEC);
    int out = in < 0 ? -1 : open(to, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0600);
    int bad = out < 0;
    if (!bad && (ioctl)(out, FICLONE, in)) {
        while (!bad && (n = read(in, b, sizeof b)) > 0)
            bad = write(out, b, (size_t)n) != n;
        bad |= n < 0;
    }
    int e = errno;
    if (in >= 0)
        close(in);
    if (out >= 0 && close(out) && !bad)
        bad = 1, e = errno;
    if (bad && out >= 0)
        unlink(to);
    errno = e;
    return bad ? -1 : 0;
}
#endif
