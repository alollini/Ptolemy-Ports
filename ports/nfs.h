/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the Unix folder (nfs.c). */
#pragma once
#include <netinet/in.h>
#define PP_NFS_NAME "Unix"        /* the volume's name, as ShapeShiftShaver's */
#define PP_NFS_ADDRESS 0xC0000201 /* 192.0.2.1: an address kept for examples, no computer has it (RFC 5737) */
int pp_nfs_open(const char *folder);                /* shows this folder from now on; 0 or an errno */
int pp_nfs_here(int fd, struct sockaddr_in *to);    /* net.c: leads a connection for that address to the server; -1: none */
