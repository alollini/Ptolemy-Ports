/* SPDX-License-Identifier: GPL-2.0-or-later */
/* vec-test.c - AltiVec's arithmetic on numbers, ordinary or not, by the translator and by the interpreter (which has a real G4's
 * results): the same register and the same VSCR. Built as trap-test.c; prints what differs. */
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
static uint32_t lane(int kind) {
    static const uint32_t odd[] = {0, 0x80000000u, 0x7f800000u, 0xff800000u, 0x7fc00000u, 0x7f800001u, 0xffc12345u, 1, 0x807fffffu, 0x00800000u, 0x80800000u, 0x7f7fffffu, 0xff7fffffu, 0x00400000u};
    float f;
    uint32_t u = (uint32_t)rnd();
    switch (kind) {
    case 0: f = (float)(int32_t)u / 65536; memcpy(&u, &f, 4); return u;                   /* ordinary */
    case 1: return (u & 0x80ffffffu) | (uint32_t)(rnd() % 9) << 24;                       /* near the smallest */
    case 2: return (u & 0x80ffffffu) | 0x7b000000u;                                       /* near the largest */
    case 3: return odd[rnd() % 14];
    default: return u;
    }
}
int main(void) {
    enum { MANY = 600000 };
    static const struct { const char *name; uint32_t op; } ops[] = {{"vaddfp", 10}, {"vsubfp", 74}, {"vmaddfp", 46}, {"vnmsubfp", 47}, {"vsum4ubs", 0x608}, {"vmaxfp", 0x40a}, {"vminfp", 0x44a}, {"vsumsws", 0x788}};
    int wrong = 0;
    ram = mmap(0, RAM, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    pt_jit_count = 0;
    for (int k = 0; k < MANY; k++) {
        unsigned o = (unsigned)(rnd() % 8), same = (unsigned)(rnd() % 4);
        uint32_t code = CODE + 64 * (o * 4 + same), d = same == 1 ? 0 : same == 2 ? 1 : 3, vscr = k & 1 ? 0x10000 : 0;
        uint32_t in = 4u << 26 | d << 21 | 0 << 16 | 1 << 11 | (o == 2 || o == 3 ? 2u << 6 : 0) | ops[o].op;
        wbe32(ram + code, in), wbe32(ram + code + 4, STOP), wbe32(ram + code + 8, 0x48000000);
        uint8_t v[3][16];
        int kind = (int)(rnd() % 6); /* 5: each lane its own */
        for (int i = 0; i < 12; i++) wbe32(v[i / 4] + i % 4 * 4, lane(kind == 5 ? (int)(rnd() % 5) : rnd() % 16 ? kind : 3));
        CPU after[2];
        for (int by = 0; by < 2; by++) {
            memset(&cpu, 0, sizeof cpu);
            cpu.mem = ram, cpu.preg[0] = (PRegion){0, RAM, ram, 0}, cpu.npreg = 1, cpu.sys = 2, cpu.spr[287] = 0x80030102u, cpu.env_spr = stop;
            cpu.msr = MSR_FP | MSR_ME | 0x02000000u, cpu.pc = code, cpu.vscr = vscr;
            memcpy(cpu.vr, v, sizeof v);
            if (by)
                jit_run(&cpu);
            else
                while (!cpu.halted)
                    interp_step(&cpu);
            after[by] = cpu;
        }
        if ((memcmp(after[0].vr[d], after[1].vr[d], 16) || after[0].vscr != after[1].vscr) && wrong++ < 12) {
            printf("WRONG: %s, vscr %05x:", ops[o].name, vscr);
            for (int i = 0; i < 12; i++) printf("%s%08x", i % 4 ? " " : "  ", be32(v[i / 4] + i % 4 * 4));
            for (int by = 0; by < 2; by++) {
                printf(by ? "  translated" : "  interpreted");
                for (int i = 0; i < 4; i++) printf(" %08x", be32(after[by].vr[d] + 4 * i));
                printf(" %05x", after[by].vscr);
            }
            puts("");
        }
    }
    printf("%d differ, of %d\n", wrong, MANY);
    return wrong != 0;
}
