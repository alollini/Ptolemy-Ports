/* SPDX-License-Identifier: GPL-2.0-or-later */
/* depth.c - for the lab: Tiger's screen in DEPTH bits (8, 16, 32), as System Preferences would do it, until the session ends.
 * SYMBOLS: CGMainDisplayID CGDisplayPixelsWide CGDisplayPixelsHigh CGDisplayBestModeForParameters CGBeginDisplayConfiguration
 * CGConfigureDisplayMode CGCompleteDisplayConfiguration */
#include "guest.h"
#ifndef DEPTH
#define DEPTH 16
#endif
void run_all(void) {
    u32 screen = F(0), w = F(1, screen), h = F(2, screen), exact = 0, how = 0;
    u32 mode = F(3, screen, DEPTH, w, h, &exact), e = F(4, &how);
    e = e ? e : F(5, how, screen, mode);
    e = e ? e : F(6, how, 1);
    ps("depth ", 0), pu(DEPTH, 0), ps(exact ? ": there, " : ": not there, ", 0), pu(e, 0), ps("\n", 0), flush();
}
