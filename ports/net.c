/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: upstream's network (src/net_user.c), where one address is this program itself: the Unix folder's (nfs.c). */
#include "nfs.h"
#include <netinet/in.h>
#include <sys/socket.h>
static int connect_from_guest(int fd, const struct sockaddr *to, socklen_t n) {
    struct sockaddr_in a = *(const struct sockaddr_in *)to;
    return pp_nfs_here(fd, &a) ? -1 : connect(fd, (struct sockaddr *)&a, n);
}
#undef connect
#define connect connect_from_guest
#include "../src/net_user.c"
