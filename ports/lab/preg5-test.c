/* SPDX-License-Identifier: GPL-2.0-or-later */
/* preg5-test.c - "pre-G5": the 970's five floating-point instructions on a G4 (fsqrt, fsqrts, fcfid, fctid, fctidz). With the switch,
 * by the translator and by the interpreter: the same register and the same FPSCR, and the value that this computer's own arithmetic
 * gives. Without the switch, each is the illegal instruction that a real G4 answers (0x700, SRR1 0x80000), by both, and no register
 * is written. Built as trap-test.c; the last line counts what is wrong. */
#include "exec_backend.h"
#include "ppc.h"
#include <fenv.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
enum { RAM = 16 << 20, CODE = 0x10000 };
#define STOP (31u << 26 | 11 << 21 | 22 << 16 | 467 << 1) /* mtspr 22: the decrementer, that ends the run here */
#define MFSPR(d, n) (31u << 26 | (unsigned)(d) << 21 | ((n) & 31) << 16 | ((n) >> 5) << 11 | 339 << 1)
extern int pp_pre_g5; /* what the translator reads; the code of each kind of processor has its own place */
static uint8_t *ram;
static CPU cpu;
static int wrong;
static uint32_t stop(CPU *c, int spr, int e, uint32_t v) { (void)spr, (void)e, (void)v, c->halted = 1; return 0; }
int sys_call(CPU *c) { ppc_exception(c, 0xC00, c->pc, 0); return 0; }
static void run(CPU *after, int by, int pre_g5, uint32_t code, uint32_t fpscr, uint64_t b) {
#ifdef __aarch64__ /* its table of conditions is made once, at the first run */
    uint64_t keep[16];
    memcpy(keep, cpu.crtab, sizeof keep);
#endif
    memset(&cpu, 0, sizeof cpu);
#ifdef __aarch64__
    memcpy(cpu.crtab, keep, sizeof keep);
#endif
    pp_pre_g5 = pre_g5;
    cpu.mem = ram, cpu.preg[0] = (PRegion){0, RAM, ram, 0}, cpu.npreg = 1, cpu.sys = 2, cpu.spr[287] = 0x80030102u, cpu.env_spr = stop;
    cpu.msr = MSR_FP | MSR_ME, cpu.pc = code, cpu.fpscr = fpscr, cpu.pre_g5 = pre_g5;
    uint64_t was = UINT64_C(0x4045000000000000); /* 42.0 waits in f3 */
    memcpy(&cpu.fpr[1], &b, 8), memcpy(&cpu.fpr[3], &was, 8);
    if (by)
        jit_run(&cpu);
    else
        while (!cpu.halted)
            interp_step(&cpu);
    *after = cpu;
}
static uint64_t bits(double d) { uint64_t u; memcpy(&u, &d, 8); return u; }
static double dbl(uint64_t u) { double d; memcpy(&d, &u, 8); return d; }
/* What the instruction must leave in f3, round to nearest, nothing enabled; 1 if this value is one we answer for here. */
static int expected(int which, uint64_t b, uint64_t *r) {
    double x = dbl(b);
    switch (which) {
    case 0: /* fsqrt */
    case 1: /* fsqrts */
        if (isnan(x) || x < 0)
            return 0; /* a NaN's bits and the invalid one: the two engines must agree, that is all */
        *r = bits(which ? (double)sqrtf((float)x) : sqrt(x));
        return !which || (double)(float)x == x; /* sqrtf of a double rounds twice: only singles are answered for */
    case 2: /* fcfid */
        *r = bits((double)(int64_t)b);
        return 1;
    default: /* fctid, fctidz */
        if (isnan(x))
            return *r = UINT64_C(0x8000000000000000), 1;
        if (x >= 0x1p63)
            return *r = UINT64_C(0x7fffffffffffffff), 1;
        if (x < -0x1p63)
            return *r = UINT64_C(0x8000000000000000), 1;
        *r = (uint64_t)(int64_t)(which == 4 ? trunc(x) : nearbyint(x));
        return 1;
    }
}
int main(void) {
    static const struct { const char *name; uint32_t in; } op[] = {{"fsqrt", 63u << 26 | 22 << 1}, {"fsqrts", 59u << 26 | 22 << 1},
        {"fcfid", 63u << 26 | 846 << 1}, {"fctid", 63u << 26 | 814 << 1}, {"fctidz", 63u << 26 | 815 << 1}};
    static const double reals[] = {0.0, -0.0, 1.0, 2.0, 4.0, 0.25, 1e300, 5e-324, 3e-310, 0.5, 1.5, 2.5, -0.5, -1.5, -2.5, 1e9, -1e9, 4294967296.5,
        9007199254740993.0, 0x1p62, 0x1p63, -0x1p63, 1e19, -1e19, 1e-30, 3.0, 16777217.0, 1.0000001, -1.0, INFINITY, -INFINITY, NAN};
    static const uint64_t wholes[] = {0, 1, UINT64_C(0xffffffffffffffff), 1000000000, UINT64_C(0x0020000000000001), UINT64_C(0x7fffffffffffffff),
        UINT64_C(0x8000000000000000), UINT64_C(0x7ffffffffffffc00), UINT64_C(0x00000000ffffffff), UINT64_C(0xffffffff00000000), UINT64_C(0x0040000000000003),
        UINT64_C(0x7ff8000000000000), UINT64_C(0x7ff0000000000001) /* a signalling NaN, for the three that read a real number */};
    static const uint32_t state[] = {0, 1, 2, 3, 0x80 /* invalid enabled */, 0x08 /* inexact enabled */};
    int tried = 0;
    ram = mmap(0, RAM, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
#ifndef __aarch64__
    pt_jit_count = 0;
#endif
    /* the place of program exceptions: where, why, and stop */
    wbe32(ram + 0x700, MFSPR(9, 26)), wbe32(ram + 0x704, MFSPR(10, 27)), wbe32(ram + 0x708, STOP), wbe32(ram + 0x70c, 0x48000000);
    for (int o = 0; o < 5; o++)
        for (int rc = 0; rc < 2; rc++) {
            uint32_t code = CODE + 64 * (unsigned)(2 * o + rc), g5 = code + 4096, in = op[o].in | 3 << 21 | 1 << 11 | (unsigned)rc;
            wbe32(ram + code, in), wbe32(ram + code + 4, 63u << 26 | 4 << 21 | 583 << 1 /* mffs f4 */), wbe32(ram + code + 8, STOP), wbe32(ram + code + 12, 0x48000000);
            memcpy(ram + g5, ram + code, 16);
            for (unsigned v = 0; v < sizeof reals / sizeof *reals + sizeof wholes / sizeof *wholes; v++)
                for (unsigned st = 0; st < sizeof state / sizeof *state; st++) {
                    uint64_t b = v < sizeof reals / sizeof *reals ? bits(reals[v]) : wholes[v - sizeof reals / sizeof *reals], r[2], f[2], want;
                    CPU after[2];
                    for (int by = 0; by < 2; by++) { /* a G4: illegal, and f3 keeps its 42 */
                        run(&after[by], by, 0, code, state[st], b);
                        memcpy(&r[by], &after[by].fpr[3], 8);
                        if ((after[by].gpr[9] != code || !(after[by].gpr[10] & 0x80000) || r[by] != UINT64_C(0x4045000000000000)) && wrong++ < 12)
                            printf("WRONG: %s on a G4, by the %s: srr0 %08x srr1 %08x f3 %016llx\n", op[o].name, by ? "translator" : "interpreter", after[by].gpr[9],
                                   after[by].gpr[10], (unsigned long long)r[by]);
                    }
                    for (int by = 0; by < 2; by++) {
                        run(&after[by], by, 1, g5, state[st], b);
                        memcpy(&r[by], &after[by].fpr[3], 8), memcpy(&f[by], &after[by].fpr[4], 8);
                    }
                    tried++;
                    if ((r[0] != r[1] || (uint32_t)f[0] != (uint32_t)f[1] || cr_get(&after[0]) != cr_get(&after[1]) || after[0].gpr[9] != after[1].gpr[9]) && wrong++ < 12)
                        printf("WRONG: %s%s %016llx, fpscr %08x: %016llx %08x, by the interpreter %016llx %08x\n", op[o].name, rc ? "." : "", (unsigned long long)b, state[st],
                               (unsigned long long)r[1], (uint32_t)f[1], (unsigned long long)r[0], (uint32_t)f[0]);
                    if (!state[st] && !after[0].gpr[9] && expected(o, b, &want) && r[0] != want && wrong++ < 12)
                        printf("WRONG: %s %016llx gives %016llx, and here %016llx\n", op[o].name, (unsigned long long)b, (unsigned long long)r[0], (unsigned long long)want);
                }
        }
    printf("%d wrong, of %d\n", wrong, tried);
    return wrong != 0;
}
