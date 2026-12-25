/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: a real disk on USB for the guest (usbdisk.cpp). */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
void pp_usb_start(const char *which); /* the setting "usbdisk": a volume's name or UUID, or a device; "*" first: only read */
void pp_usb_end(void);                /* the program ends: what was written is on the disk */
void pp_usb_wrote(void);              /* block.c */
/* machine.c. A disk for the guest's USB (slots 1 and 2), NULL: it leaves; 0 or an errno, EINVAL: not a Mac OS disk. write: 1, or
 * 2: what is written stays in memory. */
int pp_media(const char *path, int slot, int write);
enum { PP_MEDIA_NONE, PP_MEDIA_THERE, PP_MEDIA_EJECTED }; /* ejected: by the guest, whose device still holds it */
int pp_media_state(int slot);
#ifdef __cplusplus
}
#endif
