/* SPDX-License-Identifier: GPL-2.0-or-later */
/* single-test.c - arithmetic in single precision with operands that are not singles, by the translator and by the interpreter (which has
 * a real G4's results): the same register and the same FPSCR. The compilers of the time make a float of each whole number so (fsubs
 * with 2^52). Then two to five operations in a row, singles and doubles, each on what the others left, with any exception enabled: one
 * that is stopped writes neither its register nor FPRF. Built as trap-test.c; prints what differs. */
#include "exec_backend.h"
#include "ppc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
enum { RAM = 16 << 20, CODE = 0x10000 };
#define STOP (31u << 26 | 11 << 21 | 22 << 16 | 467 << 1) /* mtspr 22: the decrementer, that ends the run here */
static uint8_t *ram;
static CPU cpu;
static uint64_t seed = 88172645463325252u;
static uint64_t rnd(void) { return seed ^= seed << 13, seed ^= seed >> 7, seed ^= seed << 17; }
static uint32_t stop(CPU *c, int spr, int e, uint32_t v) { (void)spr, (void)e, (void)v, c->halted = 1; return 0; }
int sys_call(CPU *c) { ppc_exception(c, 0xC00, c->pc, 0); return 0; }
static uint64_t operand(int kind) {
    union { double d; uint64_t u; float f; uint32_t w; } x = {.u = rnd()};
    static const uint64_t odd[] = {0, UINT64_C(1) << 63, UINT64_C(0x7FF0000000000000), UINT64_C(0xFFF0000000000000), UINT64_C(0x7FF8000000000000), UINT64_C(0x7FF0000000000001), 1, UINT64_C(0x4330000080000000), UINT64_C(0x4330000000000000)};
    switch (kind) {
    case 0: return UINT64_C(0x4330000000000000) | (uint32_t)((int32_t)rnd() >> (rnd() & 31)) ^ 0x80000000u; /* 2^52 + 2^31 + a whole number */
    case 1: return UINT64_C(0x4330000000000000) | (uint32_t)rnd() >> (rnd() & 31);
    case 2: x.d = (float)((double)(int64_t)rnd() / 9e15); return x.u; /* singles */
    case 3: x.d = (double)(int64_t)rnd() / 9e15; return x.u;
    case 4: return odd[rnd() % 9];
    case 5: x.u = (x.u & UINT64_C(0xBFFFFFFFE0000000)) + (rnd() % 5 << 27); return x.u; /* any size, near a single or half-way */
    default: return x.u;
    }
}
static void run(CPU *after, int by, uint32_t code, uint32_t fpscr, const uint64_t *x, size_t n) {
    memset(&cpu, 0, sizeof cpu);
    cpu.mem = ram, cpu.preg[0] = (PRegion){0, RAM, ram, 0}, cpu.npreg = 1, cpu.sys = 2, cpu.spr[287] = 0x80030102u, cpu.env_spr = stop;
    cpu.msr = MSR_FP | MSR_ME, cpu.pc = code, cpu.fpscr = fpscr;
    memcpy(cpu.fpr, x, n);
    if (by)
        jit_run(&cpu);
    else
        while (!cpu.halted)
            interp_step(&cpu);
    *after = cpu;
}
int main(void) {
    ram = mmap(0, RAM, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    pt_jit_count = 0;
    static const uint8_t ops[] = {20, 21, 18, 25, 28, 29, 30, 31};
    static const uint32_t state[] = {0, 0x82000000u, 0x82064000u, 4, 1, 2, 3, 0x82000003u, 0x80};
    int wrong = 0;
    for (int k = 0; k < 400000; k++) {
        int o = k & 1 ? (int)(rnd() & 1) : (int)(rnd() & 7), rc = (int)(rnd() & 1), st = (int)(rnd() % (k & 2 ? 9 : 3)), by_kind = (int)(rnd() % 7);
        uint32_t code = CODE + 64 * (unsigned)(o * 2 + rc), in = 59u << 26 | 3 << 21 | 0 << 16 | 1 << 11 | 2 << 6 | (unsigned)ops[o] << 1 | (unsigned)rc;
        if (ops[o] < 22) in &= ~(31u << 6);
        if (ops[o] == 25) in &= ~(31u << 11);
        uint32_t text[] = {in, 63u << 26 | 4 << 21 | 583 << 1 /* mffs f4 */, STOP, 0x48000000};
        for (int i = 0; i < 4; i++) wbe32(ram + code + 4 * i, text[i]);
        uint64_t x[3] = {operand(by_kind), by_kind < 2 && (rnd() & 7) ? by_kind ? UINT64_C(0x4330000000000000) : UINT64_C(0x4330000080000000) : operand((int)(rnd() % 7)), operand((int)(rnd() % 7))};
        CPU after[2];
        for (int by = 0; by < 2; by++)
            run(&after[by], by, code, state[st], x, sizeof x);
        uint64_t r[2], f[2];
        memcpy(&r[0], &after[0].fpr[3], 8), memcpy(&r[1], &after[1].fpr[3], 8), memcpy(&f[0], &after[0].fpr[4], 8), memcpy(&f[1], &after[1].fpr[4], 8);
        if ((r[0] != r[1] || (uint32_t)f[0] != (uint32_t)f[1] || cr_get(&after[0]) != cr_get(&after[1])) && wrong++ < 12)
            printf("WRONG: op %d%s, fpscr %08x: %016llx %016llx %016llx: %016llx %08x, by the interpreter %016llx %08x\n", ops[o], rc ? "." : "", state[st],
                   (unsigned long long)x[0], (unsigned long long)x[1], (unsigned long long)x[2], (unsigned long long)r[1], (uint32_t)f[1], (unsigned long long)r[0], (uint32_t)f[0]);
    }
    static const uint16_t moves[] = {72, 40, 264, 136};
    for (uint32_t k = 0; k < 2000; k++) {
        uint32_t at = CODE + 0x10000 + 64 * k, n = 2 + rnd() % 4;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t regs = (uint32_t)(rnd() & 3) << 21 | (uint32_t)(rnd() & 3) << 16 | (uint32_t)(rnd() & 3) << 11 | (uint32_t)(rnd() & 3) << 6, o = ops[rnd() & 7];
            if (o < 22) regs &= ~(31u << 6);
            if (o == 25) regs &= ~(31u << 11);
            wbe32(ram + at + 4 * i, rnd() % 6 ? (rnd() & 1 ? 59u : 63u) << 26 | regs | o << 1 | !(rnd() & 3) : 63u << 26 | (regs & ~0x1F07C0u) | (uint32_t)moves[rnd() & 3] << 1);
        }
        wbe32(ram + at + 4 * n, 63u << 26 | 4 << 21 | 583 << 1), wbe32(ram + at + 4 * n + 4, STOP), wbe32(ram + at + 4 * n + 8, 0x48000000);
    }
    for (int k = 0; k < 400000; k++) {
        uint32_t at = CODE + 0x10000 + 64 * (uint32_t)(rnd() % 2000), f = (uint32_t)rnd() & (k & 1 ? 0x9E0000FBu : 0x82000080u);
        f |= f >> 25 & f >> 3 & 31 ? 1u << 30 : 0; /* FEX, as mtfsf makes it */
        uint64_t x[4];
        for (int i = 0; i < 4; i++) x[i] = operand((int)(rnd() % 7));
        CPU after[2];
        for (int by = 0; by < 2; by++) run(&after[by], by, at, f, x, sizeof x);
        if ((memcmp(after[0].fpr, after[1].fpr, 5 * 8) || cr_get(&after[0]) != cr_get(&after[1])) && wrong++ < 12) {
            printf("WRONG: fpscr %08x:", f);
            for (uint32_t i = 0; be32(ram + at + 4 * i) != STOP; i++) printf(" %08x", be32(ram + at + 4 * i));
            for (int i = 0; i < 5; i++) { uint64_t v[2]; memcpy(v, &after[1].fpr[i], 8), memcpy(v + 1, &after[0].fpr[i], 8); printf("; f%d %016llx, by the interpreter %016llx", i, (unsigned long long)v[0], (unsigned long long)v[1]); }
            printf("\n");
        }
    }
    printf("%d differ, of 800000\n", wrong);
    return wrong != 0;
}
