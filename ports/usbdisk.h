/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: a real disk on USB for the guest (usbdisk.cpp). */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
/* The setting "usbdisk": a volume's name or UUID, or a device; "*" first: only read; "none"; empty: a Mac's disk that is plugged in
 * goes to the guest when this account may open it already, else the user is asked, once (Linux). */
void pp_usb_start(const char *which);
void pp_usb_use(const char *which);   /* the setting has changed */
void pp_usb_answer(int answer);       /* to the question: 0 not now, 1 yes, 2 never */
void pp_usb_end(void);                /* the program ends: what was written is on the disk */
/* block.c calls these, where they are set */
extern void (*pp_on_write)(void);     /* a real disk was written */
extern int (*pp_on_full)(int tries);  /* no room here for the guest's disk: waits a little; 0: the program ends. -1: there is room again */
void pp_pause(int on);                /* machine.c: the guest's time stands still */
int pp_stopping(void);
/* machine.c. A disk for the guest's USB, NULL: it leaves. Slot 1: a real one (usbdisk.cpp); 2: a state of the history, or the Tools'
 * disc; 3 to 9: the other disks of the list (disks.c). 0 or an errno, EINVAL: not a Mac OS disk. write: 1, or
 * 2: what is written stays in memory. */
enum { PP_MEDIA_SLOTS = 10 };
int pp_media(const char *path, int slot, int write);
void pp_media_room(int slots); /* before the machine starts: how many of these slots it has, 3 to 10 */
enum { PP_MEDIA_NONE, PP_MEDIA_THERE, PP_MEDIA_EJECTED }; /* ejected: by the guest, whose device still holds it */
int pp_media_state(int slot);
#ifdef __cplusplus
}
#endif
