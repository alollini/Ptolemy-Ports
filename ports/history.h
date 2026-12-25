/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the history of the guest's disk (history.c): earlier states of it, beside it, that open as a second disk. */
#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* The disk at the start, before the machine has it: a first state. most: gigabytes the history may take; 0: none is kept. */
void pp_history_start(const char *disk, unsigned most);
int pp_history_due(void);  /* an hour has gone by since the last one */
void pp_history_now(void); /* a state of the running machine's disk */
/* The states of this disk, the newest first: name ("2026-12-25 15.04"), path, and the bytes that it alone holds, about. */
struct pp_state {
    char name[24], path[1100];
    uint64_t bytes;
};
int pp_history_list(const char *disk, struct pp_state *to, int most);
int pp_history_show(const char *path); /* as a second disk of the guest; NULL: it leaves. 0 or an errno */
void pp_disk_hold(int on); /* machine.c: nothing is written to the disk meanwhile; the same thread lets it go */
#ifdef __cplusplus
}
#endif
