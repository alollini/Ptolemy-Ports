/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: names of sites, by Winsock itself: its layout, without its header (see pp_win.h). */
#pragma once
#include <sys/socket.h>
struct addrinfo {
    int ai_flags, ai_family, ai_socktype, ai_protocol;
    size_t ai_addrlen;
    char *ai_canonname;
    struct sockaddr *ai_addr;
    struct addrinfo *ai_next;
};
int getaddrinfo(const char *name, const char *port, const struct addrinfo *wanted, struct addrinfo **found);
void freeaddrinfo(struct addrinfo *found);
