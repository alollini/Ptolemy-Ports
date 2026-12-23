/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Finder information and resource forks of the files exchanged with the guest (include/pt_forks.h). Elsewhere than on
 * macOS a file has neither: nothing is read, and a fork that arrives is refused (its open fails) rather than lost
 * without a word. To do: AppleDouble companions, as ShapeShiftShaver's shared folder. */
#pragma once
#include <errno.h>
#include <stdint.h>
#include <sys/types.h>
struct attrlist {
    uint16_t bitmapcount, reserved;
    uint32_t commonattr, volattr, dirattr, fileattr, forkattr;
};
#define ATTR_BIT_MAP_COUNT 5
#define ATTR_CMN_FNDRINFO 0x4000
static inline int getattrlist(const char *path, void *list, void *out, size_t n, unsigned long options) {
    (void)path, (void)list, (void)out, (void)n, (void)options;
    errno = ENOTSUP;
    return -1;
}
static inline int setattrlist(const char *path, void *list, void *in, size_t n, unsigned long options) {
    (void)path, (void)list, (void)in, (void)n, (void)options;
    return 0;
}
