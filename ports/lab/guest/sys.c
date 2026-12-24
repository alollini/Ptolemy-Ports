/* SPDX-License-Identifier: GPL-2.0-or-later */
/* sys.c - what Tiger's basic services cost.
 * SYMBOLS: mach_absolute_time gettimeofday mach_reply_port mach_msg mach_task_self pipe read write pthread_create pthread_join
 * semaphore_create semaphore_signal semaphore_wait mmap munmap malloc free memcpy memset */
#include "guest.h"
enum { CLOCK, TOD, PORT, MSG, SELF, PIPE, READ, WRITE, CREATE, JOIN, SCREATE, SIGNAL, WAIT, MMAP, MUNMAP, MALLOC, FREE, MEMCPY, MEMSET };
static u32 s1, s2;
static volatile int stop;
void answer(void) { /* the other thread */
    while (!stop)
        F(WAIT, s1), F(SIGNAL, s2);
}
__asm__(".globl other\nother: mflr 0\n stwu 1,-256(1)\n stw 0,200(1)\n bl answer\n lwz 0,200(1)\n mtlr 0\n addi 1,1,256\n blr\n");
extern void other(void);
void run_all(void) {
    static struct {
        u32 bits, size, remote, local, more, id, trailer[8];
    } m;
    u32 self = F(SELF), port = F(PORT), fds[2], thread, x;
    u8 *page = 0;
    calibrate();
    TIME("clock", 20000, F(CLOCK));
    TIME("gettimeofday", 10000, F(TOD, &m, 0));
    TIME("system call", 20000, gsys(20));
    TIME("message to itself", 5000, m.bits = 20; m.size = 24; m.remote = port; m.local = 0; F(MSG, &m, 3, 24, sizeof m, port, 0, 0));
    F(PIPE, fds);
    TIME("pipe, 1 byte", 5000, F(WRITE, fds[1], &x, 1); F(READ, fds[0], &x, 1));
    F(SCREATE, self, &s1, 0, 0), F(SCREATE, self, &s2, 0, 0), F(CREATE, &thread, 0, other, 0);
    TIME("two threads", 2000, F(SIGNAL, s1); F(WAIT, s2));
    stop = 1, F(SIGNAL, s1), F(JOIN, thread, 0);
    TIME("page fault", 1000, if (!i) { if (page) F(MUNMAP, page, 4096000); page = (u8 *)gsys(197, 0, 4096000, 3, 0x1002, -1); } page[4096 * i] = 1);
    TIME("malloc and free", 20000, x = F(MALLOC, 100); F(FREE, x));
    u8 *a = (u8 *)F(MALLOC, 2 << 20), *b = (u8 *)F(MALLOC, 2 << 20);
    F(MEMSET, a, 1, 2 << 20), F(MEMSET, b, 1, 2 << 20);
    TIME("memcpy, 4 KB", 5000, F(MEMCPY, a, b, 4096));
    TIME("memcpy, 1 MB", 50, F(MEMCPY, a, b, 1 << 20));
    TIME("memset, 1 MB", 50, F(MEMSET, a, 0, 1 << 20));
}
