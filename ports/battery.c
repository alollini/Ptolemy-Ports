/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: this computer's battery is the Mac's own (Alex, 30 Dec): Mac OS X shows its level, the mains and the time left in its menu bar
 * and in Energy Saver, as on a PowerBook. The machine has upstream's power manager (src/pmu.c), which can answer for a battery; here is what it
 * says. SDL knows the battery of each system. A computer without one: a Mac without one, as before. PP_BATTERY, for the lab: a file that says
 * 63,0,90: 63 %, not on the mains, 90 minutes. */
#include "machine.h"
#include "pmu.h"
#include <SDL.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
enum { FULL = 5000 }; /* mAh, as a PowerBook's */
static _Atomic uint32_t state; /* 0: none; else 1 << 31, mains 1 << 30, charging 1 << 29, percent << 16, another 1 << 15 each time, minutes left (0: not known) */

/* Now, and every few seconds after it (tools.c). The time is this computer's own; where it says none (while charging, as a rule), what the last
 * percent took. 0: there is no battery. */
int pp_battery_look(void) {
    static int none, was = -1, was_mains, minutes;
    static Uint32 since;
    int seconds = -1, percent = -1, mains = 1, charging = 0;
    const char *lab = getenv("PP_BATTERY");
    FILE *f = lab ? fopen(lab, "r") : NULL;
    if (none)
        return 0;
    if (f) {
        charging = fscanf(f, "%d,%d,%d", &percent, &mains, &seconds) > 1 && mains && percent < 100, seconds = seconds > 0 ? seconds * 60 : -1;
        fclose(f);
    } else {
        SDL_PowerState s = SDL_GetPowerInfo(&seconds, &percent);
        if (s == SDL_POWERSTATE_NO_BATTERY || (s == SDL_POWERSTATE_UNKNOWN && !atomic_load(&state)))
            return none = 1, 0;
        if (s == SDL_POWERSTATE_UNKNOWN || percent < 0)
            return 1;
        mains = s != SDL_POWERSTATE_ON_BATTERY, charging = s == SDL_POWERSTATE_CHARGING;
    }
    percent = SDL_clamp(percent, 0, 100);
    if (mains != was_mains || was < 0 || abs(percent - was) > 1)
        was = percent, was_mains = mains, since = 0, minutes = 0;
    else if (percent != was) { /* the first percent was not whole */
        if (since)
            minutes = (int)((SDL_GetTicks() - since) / 1000 * (Uint32)(mains ? 100 - percent : percent) / 60);
        was = percent, since = SDL_GetTicks() | 1;
    }
    int left = seconds > 0 ? seconds / 60 : minutes;
    const uint32_t again = mains && !charging ? 0 : ~atomic_load(&state) & 1 << 15;
    atomic_store(&state, 1u << 31 | (uint32_t)mains << 30 | (uint32_t)charging << 29 | (uint32_t)percent << 16 | again | (uint32_t)SDL_clamp(left, 0, 5999));
    return 1;
}
/* To the power manager, from the thread of its devices. Apple's driver takes the time from the current, in mA: the mean of the readings, and only
 * those that differ from the last one, as a real battery's do. */
void pp_battery_tell(void *pmu) {
    static uint32_t told;
    PtPmu *p = pmu;
    const uint32_t s = atomic_load_explicit(&state, memory_order_relaxed);
    if (s == told)
        return;
    told = s;
    /* Tiger says "running on reserve power" at ten minutes left, whatever the level: a computer that works hard for a moment, or a first percent
     * that went fast, said so at 63 % (Alex, 2 Jan). So the time is never less than the level allows, until the last 6 %. */
    const int percent = (int)(s >> 16 & 127), least = s >> 30 & 1 || percent <= 6 ? 10 : 15 + percent;
    const int left = s & 0x7fff, minutes = SDL_max(left, least), odd = s >> 15 & 1, charge = (int)(s >> 16 & 127) * (FULL / 100);
    p->battery = 1, p->ac = s >> 30 & 1, p->charge = (uint16_t)charge, p->capacity = FULL, p->voltage = 16000;
    p->current = (int16_t)(!p->ac ? (left ? -charge * 60 / minutes - odd : 0) : !(s >> 29 & 1) ? 0 : left ? (FULL - charge) * 60 / minutes + 1 + odd : 1 + odd);
    p->intbits |= 0x40; /* "the environment has changed" */
}
