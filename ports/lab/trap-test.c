/* SPDX-License-Identifier: GPL-2.0-or-later */
/* trap-test.c - tw and twi, every condition with every pair of numbers, by the translator and by the interpreter: the same
 * registers after. Then what the translator must not remember: a trap instruction changed to another (icbi), the code of a page
 * that the system has emptied since, and a page of the system's, a program's and real mode's at the same address, each with its
 * own memory, before and after a tlbie. Built as lswi-test.c; the last line counts what is wrong. */
#include "exec_backend.h"
#include "ppc.h"
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
enum { RAM = 16 << 20, CODE = 0x10000, HTAB = 0x200000 };
#define SPR(n) (((n) & 31) << 16 | ((n) >> 5) << 11)
#define MTSPR(n, s) (31u << 26 | (s) << 21 | SPR(n) | 467 << 1)
#define X(d, a, b, xo) (31u << 26 | (d) << 21 | (a) << 16 | (b) << 11 | (xo) << 1)
#define LWZ(d, a) (32u << 26 | (d) << 21 | (a) << 16)
#define STOP MTSPR(22, 11)
static uint8_t *ram;
static uint32_t at;
static CPU cpu;
static int wrong;
static void w(uint32_t x) { wbe32(ram + at, x), at += 4; }
static uint32_t stop(CPU *c, int spr, int e, uint32_t v) { (void)spr, (void)e, (void)v, c->halted = 1; return 0; }
int sys_call(CPU *c) { ppc_exception(c, 0xC00, c->pc, 0); return 0; }
static void fresh(uint32_t msr) {
    memset(&cpu, 0, sizeof cpu);
    cpu.mem = ram, cpu.preg[0] = (PRegion){0, RAM, ram, 0}, cpu.npreg = 1, cpu.sys = 2, cpu.spr[287] = 0x80030102u, cpu.env_spr = stop;
    cpu.msr = msr, cpu.spr[25] = HTAB, cpu.pc = CODE;
}
static void check(const char *what, int right) { if (!right) wrong++, printf("WRONG: %s\n", what); }
static void page(uint32_t vsid, uint32_t ea, uint32_t pa, int way) { /* an entry of the table, read and write for all */
    uint32_t h = (vsid & 0x7FFFF) ^ (ea >> 12 & 0xFFFF), e = HTAB + ((h & 0x3FF) << 6) + 8 * way;
    wbe32(ram + e, 0x80000000u | vsid << 7 | (ea >> 22 & 63)), wbe32(ram + e + 4, (pa & ~0xFFFu) | 0x182);
}
static void small(uint32_t in, uint32_t ea) { /* one instruction for an address (icbi, tlbie), at a new place */
    static uint32_t place = CODE + 0x100000;
    uint32_t was = at;
    fresh(MSR_ME), cpu.gpr[3] = ea, cpu.pc = at = place += 64;
    w(X(0, 0, 0, 598)), w(in), w(X(0, 0, 0, 566)), w(X(0, 0, 0, 598)), w(0x4C00012C), w(STOP), w(0x48000000);
    jit_run(&cpu), at = was;
}
int main(void) {
    static const uint32_t n[] = {0, 1, 5, 0x7FFF, 0xFFFF8000u, 0xFFFFFFFFu, 0x7FFFFFFFu, 0x80000000u};
    ram = mmap(0, RAM, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    pt_jit_count = 0;
    at = 0x700; /* the place of traps: what it was told, and stop */
    w(31u << 26 | 9 << 21 | SPR(26) | 339 << 1), w(31u << 26 | 10 << 21 | SPR(27) | 339 << 1), w(X(12, 0, 0, 83)), w(STOP), w(0x48000000);
    for (int to = 0, k = 0; to < 32; to++)
        for (int i = 0; i < 8; i++)
            for (int j = 0; j < 8; j++)
                for (int imm = 0; imm < 2; imm++) {
                    if (imm && n[j] + 0x8000 > 0xFFFF)
                        continue;
                    uint32_t code = at = CODE + 0x1000 + 32 * k++; /* each its own: no block of another */
                    w(14u << 26 | 7 << 21 | 7 << 16 | 1); /* addi 7,7,1 before, so that a register waits to be written */
                    w(imm ? 3u << 26 | (unsigned)to << 21 | 3 << 16 | (n[j] & 0xFFFF) : X((unsigned)to, 3, 4, 4));
                    w(14u << 26 | 8 << 21 | 7 << 16 | 1), w(STOP), w(0x48000000);
                    CPU after[2];
                    for (int by = 0; by < 2; by++) {
                        fresh(MSR_FP | MSR_ME | MSR_EE);
                        cpu.gpr[3] = n[i], cpu.gpr[4] = n[j], cpu.gpr[7] = 41, cpu.pc = code;
                        if (by)
                            jit_run(&cpu);
                        else
                            while (!cpu.halted)
                                interp_step(&cpu);
                        after[by] = cpu;
                    }
                    int32_t a = (int32_t)n[i], b = (int32_t)n[j];
                    int taken = (to & 16 && a < b) || (to & 8 && a > b) || (to & 4 && a == b) || (to & 2 && n[i] < n[j]) || (to & 1 && n[i] > n[j]);
                    char what[80];
                    snprintf(what, sizeof what, "%s %d, %08x, %08x", imm ? "twi" : "tw", to, n[i], n[j]);
                    for (int by = 0; by < 2; by++)
                        check(what, after[by].gpr[7] == 42 && after[by].gpr[8] == (taken ? 0 : 43) && after[by].gpr[9] == (taken ? code + 4 : 0) &&
                                        after[by].gpr[10] == (taken ? (MSR_FP | MSR_ME | MSR_EE | 0x20000) : 0) && after[by].gpr[12] == (taken ? MSR_ME : 0));
                }
    /* a trap that becomes an addition: dcbst, sync, icbi, sync, isync, and the block made before is gone */
    at = CODE, w(0x4E800421) /* bctrl */, w(X(5, 6, 0, 151)) /* stwx */, w(X(0, 6, 0, 54)), w(X(0, 0, 0, 598)), w(X(0, 6, 0, 982)), w(X(0, 0, 0, 598)), w(0x4C00012C), w(0x4E800421), w(STOP), w(0x48000000);
    at = 0x700, w(31u << 26 | 9 << 21 | SPR(26) | 339 << 1), w(14u << 26 | 8 << 21 | 8 << 16 | 1), w(0x4E800020) /* blr */;
    at = CODE + 0x100, w(0x0FFF0000), w(0x4E800020), small(X(0, 0, 3, 982), 0x700), fresh(MSR_ME);
    cpu.ctr = CODE + 0x100, cpu.gpr[6] = CODE + 0x100, cpu.gpr[5] = 14u << 26 | 12 << 21 | 12 << 16 | 7;
    jit_run(&cpu);
    check("a trap changed to an addition", cpu.gpr[8] == 1 && cpu.gpr[12] == 7 && cpu.gpr[9] == CODE + 0x100);
    /* a page that the system empties and gives to another program: the code of the one before is gone, without any icbi */
    enum { GIVEN = 0x500000 };
    for (int turn = 1; turn < 4; turn++) {
        at = GIVEN + 0x40, w(14u << 26 | 12 << 21 | (unsigned)turn), w(STOP), w(0x48000000);
        fresh(MSR_ME), cpu.pc = GIVEN + 0x40, jit_run(&cpu);
        check("a page emptied and filled again", cpu.gpr[12] == (unsigned)turn);
        small(X(0, 0, 3, 1014), GIVEN);
    }
    /* one address, three memories: real mode, the system's page, a program's page; then the system's page moves, with a tlbie */
    enum { EA = 0x300000, KERN = 0x401000, PROG = 0x402000, MOVED = 0x403000 };
    wbe32(ram + EA, 0x11111111), wbe32(ram + KERN, 0x22222222), wbe32(ram + PROG, 0x33333333), wbe32(ram + MOVED, 0x44444444);
    page(0x123, EA, KERN, 0), page(0x456, EA, PROG, 0), page(0x123, CODE, CODE, 1), page(0x456, CODE, CODE, 1);
    at = 0xC00, w(0x4C000064) /* rfi: to srr0 with srr1, that the program below sets */;
    for (int turn = 0; turn < 4; turn++) {
        uint32_t got[3], want[3] = {0x11111111, turn < 2 ? 0x22222222 : 0x44444444, 0x33333333};
        if (turn == 2) {
            page(0x123, EA, MOVED, 0);
            small(X(0, 0, 3, 306), EA);
        }
        at = CODE + 0x300, w(LWZ(5, 3)), w(LWZ(5, 3)), w(X(5, 3, 0, 151)), w(0x7FE00008), w(0x48000000);
        at = 0x700, w(STOP), w(0x48000000), small(X(0, 0, 3, 982), 0x700);
        for (int m = 0; m < 3; m++) {
            fresh(MSR_ME | (m ? MSR_DR | MSR_IR : 0) | (m == 2 ? MSR_PR : 0));
            for (int i = 0; i < 16; i++)
                cpu.sr[i] = m == 2 ? 0x456 : 0x123;
            cpu.gpr[3] = EA, cpu.pc = CODE + 0x300, jit_run(&cpu), got[m] = cpu.gpr[5];
        }
        char what[80];
        snprintf(what, sizeof what, "three memories, turn %d: %08x %08x %08x", turn, got[0], got[1], got[2]);
        check(what, !memcmp(got, want, sizeof got));
    }
    printf("%d wrong\n", wrong);
    return !!wrong;
}
