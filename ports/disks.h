/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the list of disks (disks.c): settings disk, disk2 to disk8. The Mac starts from the first; the others are on its
 * desktop. "*" before the path: only read. */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
enum { PP_DISKS = 8 };
const char *pp_disk_name(int i);           /* the setting's name: 0, disk; 1, disk2... */
int pp_disks_has(const char *path);        /* it is in the list */
int pp_disks_add(const char *path, int only_read); /* at the end of the list, once; 0: it is full */
void pp_disks_first(const char *path);     /* the Mac starts from this one; the others stay in the list, after it */
void pp_disks_start(void);                 /* before the machine: its room for them, then they come in */
void pp_disks_use(void);                   /* the list has changed: what is new comes in the running Mac */
int pp_block_busy(const char *path);       /* block.c: another emulator has this image open */
extern const char pp_busy[];               /* what is said then */
#ifdef __cplusplus
}
#endif
