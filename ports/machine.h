/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PP_MACHINE_H
#define PP_MACHINE_H
#include "radeon.h"
/* pt_radeon_frame_acquire(), but the picture may be the guest's own memory: it can change while it is read. */
int pp_picture(PtRadeon *d, PtRadeonFrame *f);
#endif
