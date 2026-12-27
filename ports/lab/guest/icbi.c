/* SPDX-License-Identifier: GPL-2.0-or-later */
/* icbi.c - what it costs to say "this is code", in a page where sixty pieces of code have run, as Classic's own translator does all day.
 * SYMBOLS: mach_absolute_time mmap pthread_create */
#include "guest.h"
enum { CLOCK, MMAP, CREATE };
static void say(volatile u32 *at) { __asm__ volatile("dcbst 0,%0\n sync\n icbi 0,%0\n sync\n isync" : : "r"(at) : "memory"); }
void turn(void) { for (;;) __asm__ volatile("" : : : "memory"); } /* the other G4 */
__asm__(".globl other\nother: b turn\n");
extern void other(void);
void run_all(void) {
    u32 *page = (u32 *)gsys(197, 0, 8192, 7, 0x1002, -1), thread;
    calibrate();
    for (int i = 0; i < 60; i++)
        page[16 * i] = 0x38630001, page[16 * i + 1] = 0x4E800020, say(page + 16 * i); /* addi r3,r3,1; blr */
    for (int i = 0; i < 60; i++)
        ((u32(*)(u32))(page + 16 * i))(1);
    TIME("beside, nothing new", 5000, page[1000] = i; say(page + 1000));
    TIME("one piece changed, and run", 5000, page[0] = 0x38630001 + (i & 7); say(page); ((u32(*)(u32))page)(1));
    F(CREATE, &thread, 0, other, 0);
    TIME("beside, another G4 works", 5000, page[1000] = i; say(page + 1000));
    TIME("one changed, another works", 5000, page[0] = 0x38630001 + (i & 7); say(page); ((u32(*)(u32))page)(1));
}
