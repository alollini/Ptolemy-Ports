/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PP_MACHINE_H
#define PP_MACHINE_H
#include "radeon.h"
/* pt_radeon_frame_acquire(), but the picture may be the guest's own memory: it can change while it is read. */
int pp_picture(PtRadeon *d, PtRadeonFrame *f);
void pp_look(void); /* host_sdl.c: there may be a new picture; from the machine's thread */
int pp_battery_look(void); /* battery.c: 1: this computer has a battery; its state is read now */
void pp_battery_tell(void *pmu); /* to the machine's power manager, from its devices' thread */
#define PP_EXIT_STOPPED 97 /* the exit code of a session that the Mac did not end itself by its menu (that is 0) */
void pp_keep_size(void); /* host_sdl.c: what was chosen in Mac OS X, for our settings window */
/* host_sdl.c: the Mac plays something. The window's thread opens this computer's sound. */
void pp_sound_wanted(uint64_t gap); /* the longest time, ns, that its sound went without service */
#endif
