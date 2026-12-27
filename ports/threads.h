/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Who works and who waits in this program, for log.txt and for the computer's own list of threads (btop, htop). */
#ifndef PP_THREADS_H
#define PP_THREADS_H
#ifdef __cplusplus
extern "C" {
#endif
#ifdef __linux__
void pp_thread(const char *name); /* this thread's name, 15 letters at most */
void pp_threads(void);            /* lines in log.txt: each thread's share of a processor since the last time, and where the G4s were */
void pp_threads_end(void);        /* where each of them was, all the time */
void pp_seen(void);               /* the first G4 is alive. The first call starts the watch: who holds it up when it is not */
#else
static inline void pp_thread(const char *name) { (void)name; }
static inline void pp_threads(void) {}
static inline void pp_threads_end(void) {}
static inline void pp_seen(void) {}
#endif
#ifdef __cplusplus
}
#endif
#endif
