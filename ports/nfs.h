/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: folders of this computer as volumes of Mac OS X (nfs.c). */
#pragma once
#include <stdint.h>
struct sockaddr_in;
#define PP_NFS_ADDRESS 0xC0000201 /* 192.0.2.1: an address kept for examples, no computer has it (RFC 5737) */
enum { PP_NFS_VOLUMES = 8 };
/* Volume i shows this folder from now on, NULL: none. complete: everything Mac OS keeps beside its files goes in it; out: a folder
 * of this program, "/" at its end, for what stays out. 0 or an errno. */
int pp_nfs_open(int i, const char *folder, int complete, const char *out);
void pp_nfs_name(int i, char name[256]);         /* the folder's own name; "": no such volume */
extern char pp_nfs_about[201]; /* a line for the Mac's programs, in Ptolemy-Ports.txt at the root of each volume; the Finder hides it */
int pp_nfs_here(int fd, struct sockaddr_in *to); /* net.c: leads a connection for that address to the server; -1: none */
uint8_t *pp_guest_ram(uint64_t *size); /* machine.c; NULL: no guest */
/* companion.cpp */
#ifdef __cplusplus
extern "C" {
#endif
int pp_companion_matters(const char *file, const char *its); /* this "._" file holds what would be lost without it */
int pp_companion_whole(const char *file);                    /* all that its beginning announces is in it */
void pp_alone_start(int volume, const char *folder, const char *settings); /* those whose file is gone: a thread looks for them (alone.cpp) */
void pp_alone_end(void);
void pp_companion_make(const char *file, int hidden);        /* the volume's "._.": an icon of its own; hidden: a text not to be seen */
void pp_computer(char line[201], const char *settings); /* computer.cpp: this program, this computer, these settings */
#ifdef __cplusplus
}
#endif
