/* SPDX-License-Identifier: GPL-2.0-or-later */
/* flat-test.c - the common engine (exec_backend.h, pt_jit_flat): the same programs, made at random of every instruction that
 * reaches memory, by the interpreter, by the translator with page tables, and by it in flat memory. Then the calls to the host,
 * with a second run inside. ports/tests.sh runs it. */
#include "exec_backend.h"
#include "ppc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
void pt_x64_jit_flush(void);
int sys_call(CPU *c) { c->halted = 1; return 0; }
enum { RAM = 1 << 20, CODE = 0x10000, DATA = 0x40000, SPAN = 0x3000, WORDS = 24, STOP = 17 << 26 | 2 };
static uint8_t *ram, *first;
static uint64_t seed = 88172645463325252ULL;
static uint32_t rnd(uint32_t n) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return (uint32_t)(seed >> 11) % n; }
static uint32_t x31(int d, int a, int b, int xo) { return 31u << 26 | d << 21 | a << 16 | b << 11 | xo << 1; }
/* r1 to r3: addresses; r4, r5: distances; r6 to r31, f0 to f31, v0 to v31: what is carried */
static uint32_t one(void) {
    static const int whole[] = {32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45}, real[] = {48, 49, 50, 51, 52, 53, 54, 55},
                     indexed[] = {23, 55, 87, 119, 151, 183, 215, 247, 279, 311, 343, 375, 407, 439, 534, 662, 790, 918},
                     reals[] = {535, 567, 599, 631, 663, 695, 727, 759, 983}, vectors[] = {103, 359, 231, 487, 7, 39, 71, 135, 167, 199};
    int d = 6 + (int)rnd(26), a = 1 + (int)rnd(3), b = 4 + (int)rnd(2), f = (int)rnd(32), odd = (int)rnd(0x700);
    switch (rnd(12)) {
    case 0: case 1: return (uint32_t)whole[rnd(14)] << 26 | d << 21 | a << 16 | odd;
    case 2: case 3: return (uint32_t)real[rnd(8)] << 26 | f << 21 | a << 16 | odd;
    case 4: return x31(d, a, b, indexed[rnd(18)]);
    case 5: return x31(f, a, b, reals[rnd(9)]);
    case 6: case 7: return x31(f, a, b, vectors[rnd(10)]);
    case 8: return x31(20 + (int)rnd(4), a, (int)rnd(32), rnd(2) ? 597 : 725); /* lswi, stswi: 32 bytes at most, r20 to r31 */
    case 9: return rnd(2) ? x31(20, a, b, rnd(2) ? 533 : 661) : (rnd(2) ? 46u : 47u) << 26 | (16 + rnd(16)) << 21 | a << 16 | (rnd(0x700) & ~3u);
    case 10: return x31(0, a, b, 1014); /* dcbz */
    default: return rnd(2) ? x31(d, a, b, 20) : x31(d, a, b, 150) | 1; /* lwarx, stwcx. */
    }
}
static CPU cpu;
static void run(int how, CPU *end, uint8_t *memory) {
    CPU *c = &cpu;
    memcpy(ram + DATA - SPAN, first + DATA - SPAN, 4 * SPAN);
    c->mem = ram, c->preg[0] = (PRegion){0, RAM, ram, 0}, c->npreg = 1, c->sys = 1, c->spr[287] = 0x80030102u;
    c->msr = MSR_FP | MSR_VEC, c->pc = CODE, c->halted = 0;
    pt_jit_flat = how == 2, pt_jit_flat_base = (uintptr_t)ram;
    if (how == 0)
        while (!c->halted)
            interp_step(c);
    else
        pt_x64_jit_flush(), jit_run(c);
    *end = *c;
    memcpy(memory, ram + DATA - SPAN, 4 * SPAN);
}
static int called;
static int host(CPU *c, uint32_t in) {
    called++;
    if ((in & 0xFFFF) == 1) { /* the end of the inner run */
        c->halted = 1;
        return 0;
    }
    uint32_t pc = c->pc;
    c->gpr[6] = c->gpr[6] * 3 + c->pc, c->pc = CODE + 0x800;
    jit_run(c);
    c->halted = 0, c->pc = pc + 4; /* and one instruction is passed over */
    return 0;
}
int main(void) {
    static CPU start, end[3];
    static uint8_t memory[3][4 * SPAN];
    long n = getenv("N") ? atol(getenv("N")) : 4000, bad = 0, whole = 0;
    ram = mmap(0, RAM, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0), first = malloc(RAM);
    for (long i = 0; i < n && bad < 5; i++) {
        uint32_t code[WORDS + 1];
        for (int k = 0; k < WORDS; k++)
            code[k] = one();
        code[WORDS] = STOP;
        for (int k = 0; k <= WORDS; k++)
            wbe32(ram + CODE + 4 * k, code[k]);
        for (int k = 0; k < 4 * SPAN; k += 4)
            wbe32(first + DATA - SPAN + k, rnd(3) ? rnd(~0u) : 0x3F800000 + rnd(1 << 24));
        memset(&start, 0, sizeof start);
        for (int k = 6; k < 32; k++)
            start.gpr[k] = rnd(~0u);
        for (int k = 0; k < 32; k++) {
            uint64_t v = (uint64_t)rnd(~0u) << 32 | rnd(~0u);
            float s = (float)rnd(1000000) / 7;
            start.fpr[k] = s;
            if (!rnd(3))
                memcpy(&start.fpr[k], &v, 8);
            for (int j = 0; j < 16; j++)
                start.vr[k][j] = (uint8_t)rnd(256);
        }
        for (int k = 1; k < 4; k++)
            start.gpr[k] = DATA + rnd(SPAN / 2) - (rnd(2) ? 0 : rnd(4));
        start.gpr[4] = rnd(0x400), start.gpr[5] = 0u - rnd(0x400), start.xer_bc = rnd(48);
        for (int how = 0; how < 3; how++)
            cpu = start, run(how, &end[how], memory[how]);
        whole += end[0].pc - (CODE + 4 * WORDS) <= 4;
        for (int how = 1; how < 3; how++)
            if (memcmp(end[0].gpr, end[how].gpr, sizeof start.gpr) || memcmp(end[0].fpr, end[how].fpr, sizeof start.fpr) ||
                memcmp(end[0].vr, end[how].vr, sizeof start.vr) || memcmp(end[0].cr, end[how].cr, sizeof start.cr) || memcmp(memory[0], memory[how], 4 * SPAN)) {
                bad++, printf("FAIL %s, program %ld:", how == 1 ? "with page tables" : "flat", i);
                for (int k = 0; k < 32; k++)
                    if (end[0].gpr[k] != end[how].gpr[k])
                        printf(" r%d %08x not %08x", k, end[0].gpr[k], end[how].gpr[k]);
                    else if (memcmp(&end[0].fpr[k], &end[how].fpr[k], 8))
                        printf(" f%d", k);
                    else if (memcmp(end[0].vr[k], end[how].vr[k], 16))
                        printf(" v%d", k);
                for (int k = 0; k < 4 * SPAN; k++)
                    if (memory[0][k] != memory[how][k]) {
                        printf(" memory %x", DATA - SPAN + k);
                        break;
                    }
                for (int k = 0; k < WORDS; k++)
                    printf(" %08x", code[k]);
                puts("");
            }
    }
    pt_jit_call = host;
    static const uint32_t outer[] = {0x38600005, 0x18000002, 0x38600007, 0x38630001, 0x3884FFFF, 0x2C040000, 0x4082FFE8, STOP}, /* li r3,5; call; (li r3,7); addi r3,r3,1; addi r4,r4,-1; cmpwi r4,0; bne */
                          inner[] = {0x38A50002, 0x18000001}; /* addi r5,r5,2; the end */
    for (int k = 0; k < 8; k++)
        wbe32(ram + CODE + 4 * k, outer[k]);
    for (int k = 0; k < 2; k++)
        wbe32(ram + CODE + 0x800 + 4 * k, inner[k]);
    for (int how = 1; how < 3; how++) {
        memset(&cpu, 0, sizeof cpu), cpu.gpr[4] = 1000, called = 0;
        run(how, &end[0], memory[0]);
        if (called != 2000 || cpu.gpr[3] != 6 || cpu.gpr[5] != 2000)
            bad++, printf("FAIL calls: %d, r3 %u, r5 %u\n", called, cpu.gpr[3], cpu.gpr[5]);
    }
    bad += whole < n * 9 / 10; /* programs that came to their end */
    printf("%s, %ld programs of %ld to their end\n", bad ? "FAIL" : "PASS", whole, n);
    return bad != 0;
}
