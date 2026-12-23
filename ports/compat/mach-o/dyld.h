/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The program's own path (a restart of the machine starts the program again). */
#pragma once
#include "../pp_compat.h"
static inline int _NSGetExecutablePath(char *path, uint32_t *size) {
#ifdef _WIN32
    ssize_t n = pp_program_path(path, *size);
#else
    ssize_t n = readlink("/proc/self/exe", path, *size - 1);
#endif
    if (n <= 0)
        return -1;
    path[n] = 0;
    return 0;
}
