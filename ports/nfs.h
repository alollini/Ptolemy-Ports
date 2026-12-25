/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: folders of this computer as volumes of Mac OS X (nfs.c). */
#pragma once
#include <netinet/in.h>
#include <stdint.h>
#define PP_NFS_ADDRESS 0xC0000201 /* 192.0.2.1: an address kept for examples, no computer has it (RFC 5737) */
enum { PP_NFS_VOLUMES = 8 };
/* Volume i shows this folder from now on, NULL: none. complete: everything Mac OS keeps beside its files goes in it; out: a folder
 * of this program, "/" at its end, for what stays out. 0 or an errno. */
int pp_nfs_open(int i, const char *folder, int complete, const char *out);
void pp_nfs_name(int i, char name[256]);         /* the folder's own name; "": no such volume */
int pp_nfs_here(int fd, struct sockaddr_in *to); /* net.c: leads a connection for that address to the server; -1: none */
uint8_t *pp_guest_ram(uint64_t *size); /* machine.c; NULL: no guest */
/* companion.cpp */
#ifdef __cplusplus
extern "C" {
#endif
int pp_companion_matters(const char *file, const char *its); /* this "._" file holds what would be lost without it */
int pp_companion_whole(const char *file);                    /* all that its beginning announces is in it */
void pp_companion_icon(const char *file);                    /* writes the volume's "._.": it has an icon of its own */
#ifdef __cplusplus
}
#endif
