/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Size of a real drive (a CD in its drive): macOS's two questions, in Linux's words. Windows: images only for now. */
#pragma once
#include <stdint.h>
#include <sys/ioctl.h>
#define DKIOCGETBLOCKSIZE 0x50500001
#define DKIOCGETBLOCKCOUNT 0x50500002
#ifdef _WIN32
#define ioctl(fd, what, out) ((void)(out), errno = ENOTSUP, -1)
#else
#include <linux/fs.h>
static inline int pp_disk_ioctl(int fd, unsigned long what, void *out) {
    int size = 0;
    uint64_t bytes = 0;
    if (ioctl(fd, BLKSSZGET, &size) || size <= 0)
        return -1;
    if (what == DKIOCGETBLOCKSIZE) {
        *(uint32_t *)out = (uint32_t)size;
        return 0;
    }
    if (ioctl(fd, BLKGETSIZE64, &bytes))
        return -1;
    *(uint64_t *)out = bytes / (unsigned)size;
    return 0;
}
#define ioctl(fd, what, out) pp_disk_ioctl(fd, what, out)
#endif
