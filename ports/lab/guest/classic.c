/* SPDX-License-Identifier: GPL-2.0-or-later */
/* classic.c - Classic's way between the 68k emulator and its small kernel, without Classic: a trap instruction in a table that Tiger's
 * kernel knows (bb_enable_bluebox, osfmk/ppc/PseudoKernel.c and atomic_switch.s) goes to a function of ours, the 17th one comes back.
 * To run as root. After the 17th the program may make no system call: the last trap stays in the "small kernel", where it may.
 * SYMBOLS: getuid */
#include "guest.h"
#define PAGE 0x60800000u  /* what the kernel reads: vectors, the state of interrupts; from 256 on, what a trap saves */
#define TABLE 0x60801000u /* the trap instructions */
__asm__(".globl vector\nvector: lis 11,0x6080\n ori 11,11,0x100\n cmpwi 0,1\n lwz 1,12(11)\n beqlr\n mflr 12\n stw 12,0(11)\n"
        " lis 12,0x6080\n ori 12,12,0x1040\n mtctr 12\n bctr\n"
        ".globl there_and_back\nthere_and_back: mflr 10\n lis 12,0x6080\n ori 12,12,0x1000\n mr 0,3\n mtctr 12\n bctrl\n mtlr 10\n blr\n"
        ".globl nothing\nnothing: blr\n");
extern void vector(void), there_and_back(int stay), nothing(void);
void run_all(void) {
    u32 *p = (u32 *)PAGE, *t = (u32 *)TABLE;
    static char stack[4096];
    calibrate();
    for (int i = 0; i < 32; i++)
        t[i] = 0x0FFF0000 | i;
    p[0] = p[1] = p[2] = p[3] = (u32)vector; /* trap, system call, interrupt, pending */
    p[8] = 0x00020000, p[9] = 0x00020000, p[10] = 0; /* the emulator runs, and will again; nothing waits */
    p[64 + 2] = (u32)stack + 4000;
    __asm__ volatile("dcbf 0,%0\n sync\n icbi 0,%0\n dcbf 0,%1\n sync\n icbi 0,%1\n sync\n isync" : : "r"(t), "r"(t + 16) : "memory");
    int e = gsys(0x6005, 1, TABLE, PAGE + 256);
    ps("user ", 0), pu(F(0), 0), ps(", door: ", 0), pu((u32)e, 0), ps("\n", 0), flush();
    if (e)
        return;
    double best = 1e18;
    for (int r = 0; r < 5; r++) {
        u64 from = tb();
        for (int i = 0; i < 20000; i++)
            there_and_back(0);
        double d = ns(from) / 20000;
        best = d < best ? d : best;
    }
    there_and_back(1); /* system calls are allowed again */
    ps("there and back", 18), pf(best, 10, 1), ps(" ns\n", 0), flush();
    gsys(0x6006);
}
