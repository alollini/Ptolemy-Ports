/* SPDX-License-Identifier: GPL-2.0-or-later */
/* depth.c - for the lab: Tiger's screen in DEPTH bits (8, 16, 32), and in WIDE by HIGH points if they are set, as System
 * Preferences would do it, until the session ends (KEEP 1), or as the user's choice for this monitor (KEEP 2).
 * SYMBOLS: CGMainDisplayID CGDisplayPixelsWide CGDisplayPixelsHigh CGDisplayBestModeForParameters CGBeginDisplayConfiguration
 * CGConfigureDisplayMode CGCompleteDisplayConfiguration */
#include "guest.h"
#ifndef DEPTH
#define DEPTH 16
#endif
#ifndef KEEP
#define KEEP 1
#endif
#ifndef WIDE
#define WIDE w
#define HIGH h
#endif
void run_all(void) {
    u32 screen = F(0), w = F(1, screen), h = F(2, screen), exact = 0, how = 0;
    u32 mode = F(3, screen, DEPTH, WIDE, HIGH, &exact), e = F(4, &how);
    e = e ? e : F(5, how, screen, mode);
    e = e ? e : F(6, how, KEEP);
    ps("depth ", 0), pu(DEPTH, 0), ps(exact ? ": there, " : ": not there, ", 0), pu(e, 0), ps("\n", 0), flush();
}
