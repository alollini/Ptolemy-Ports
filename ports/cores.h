/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef PP_CORES_H
#define PP_CORES_H
#ifdef __linux__
void pp_cores(void);      /* the G4's thread, each time it looks at its devices: which processors the threads run on */
void pp_cores_free(void); /* before this program becomes another */
#else
static inline void pp_cores(void) {}
static inline void pp_cores_free(void) {}
#endif
#endif
