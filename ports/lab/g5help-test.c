/* SPDX-License-Identifier: GPL-2.0-or-later */
/* g5help-test.c - lab: ports/g5help.h recognizes the compiler's own functions and answers as arithmetic does. CODE: the thirteen of a
 * program, each at a multiple of 2048 bytes; PAIRS: two 64-bit numbers each; REAL: r3 r4 f1 (a single) for each pair and function, here
 * computed by Python's whole numbers. Not in the repository: the code is a program's. By the interpreter and by the translator. */
#include "exec_backend.h"
#include "ppc.h"
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
static CPU cpu;
static uint32_t stop(CPU *c, int spr, int e, uint32_t v) { (void)spr, (void)e, (void)v, c->halted = 1; return 0; }
int sys_call(CPU *c) { ppc_exception(c, 0xC00, c->pc, 0); return 0; }
static uint32_t rd(FILE *f) { uint8_t b[4]; return fread(b, 1, 4, f) == 4 ? (uint32_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3] : 0; }
int main(int n, char **a) {
    enum { RAM = 16 << 20, CODE = 0x10FF0 }; /* across two pages, as in MachFox */
    uint8_t *ram = mmap(0, RAM, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    FILE *c = n > 3 ? fopen(a[1], "rb") : NULL, *p = n > 3 ? fopen(a[2], "rb") : NULL, *r = n > 3 ? fopen(a[3], "rb") : NULL;
    if (!c || !p || !r)
        return 2;
    for (int f = 0; f < 13; f++)
        fseek(c, 2048 * f, SEEK_SET), (void)!fread(ram + CODE + 0x1000 * f, 1, 2048, c);
    wbe32(ram + 0x8000, 31u << 26 | 11 << 21 | 22 << 16 | 467 << 1), wbe32(ram + 0x8004, 0x48000000);
    int tried = 0, wrong = 0;
    for (;;) {
        uint32_t g[4];
        for (int i = 0; i < 4; i++)
            g[i] = rd(p);
        if (feof(p))
            break;
        for (int f = 0; f < 13; f++) {
            uint32_t w[3] = {rd(r), rd(r), rd(r)};
            for (int by = 0; by < 2; by++) {
                memset(&cpu, 0, sizeof cpu);
                cpu.mem = ram, cpu.preg[0] = (PRegion){0, RAM, ram, 0}, cpu.npreg = 1, cpu.sys = 2, cpu.spr[287] = 0x80030102u, cpu.env_spr = stop;
                cpu.msr = MSR_FP | MSR_ME, cpu.pc = CODE + 0x1000 * f, cpu.lr = 0x8000, cpu.pre_g5 = 1;
                memcpy(&cpu.gpr[3], g, 16);
                if (by)
                    jit_run(&cpu);
                else
                    while (!cpu.halted)
                        interp_step(&cpu);
                double d;
                float s;
                uint32_t z;
                memcpy(&d, &cpu.fpr[1], 8), s = (float)d, memcpy(&z, &s, 4);
                int bad = f >= 11 ? z != w[2] : cpu.gpr[3] != w[0] && f >= 3 && f < 7 ? 1 : f < 3 || f >= 7 ? cpu.gpr[3] != w[0] || cpu.gpr[4] != w[1] : 0;
                tried++;
                if (bad && wrong++ < 8)
                    printf("WRONG: %d by %d: %08x%08x %08x%08x gives %08x %08x %08x, a 970 %08x %08x %08x\n", f, by, g[0], g[1], g[2], g[3], cpu.gpr[3], cpu.gpr[4], z, w[0], w[1], w[2]);
            }
        }
    }
    printf("%d wrong, of %d\n", wrong, tried);
    return wrong || !tried;
}
