/* Les boucles dans le traducteur de Ptolemy-Ports. -DCOMMUN : en memoire directe, comme dans SSS */
#include "exec_backend.h"
#include "ppc.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <sys/mman.h>
#ifdef COMMUN
#define HOST (6u << 26 | 1)
static int host(CPU *c, uint32_t w) { c->gpr[7]++; return 0; }
#endif
#include "boucles.h"
int sys_call(CPU *c) { if (c->gpr[0] == 0xDEAD0001u) { c->halted = 1; return 0; } ppc_exception(c, 0xC00, c->pc, 0); return 0; }
#define VF(n, v) do { float v_ = (v); uint32_t u_; memcpy(&u_, &v_, 4); wbe32(c->vr[n] + 4 * j, u_); } while (0)
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
enum { RAM = 16 << 20, SRC = 0x200000, DST = 0x300000 };
static uint8_t *ram;
static void w64(uint32_t a, double d) { uint64_t u; memcpy(&u, &d, 8); wbe32(ram + a, (uint32_t)(u >> 32)); wbe32(ram + a + 4, (uint32_t)u); }
int main(int argc, char **argv) { /* NUMERO TOURS : une seule boucle, pour perf */
	const int only = argc > 1 ? atoi(argv[1]) : -1;
	ram = mmap(0, RAM, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); TABLE = 0x800000; PROG68 = 0x400000;
	static CPU cpu; CPU *c = &cpu;
	pt_jit_count = 0;
#ifdef COMMUN
	pt_jit_flat = 1; pt_jit_flat_base = (uintptr_t)ram; pt_jit_call = host;
#endif
	const int turns0[N_LOOPS] = {4000000,1000000,1000000,300000,300000,1000000,300000,300000,300000,300000,1000000,2000000,3000000,1000000,1000000,2000000,1000000,1000000,300000,100000,1000000};
	for (int k = 0; k < N_LOOPS; k++) {
		if (only >= 0 && k != only) continue;
		CODEAT = 0x10000 + 0x400 * k; build(k); W[fin_at] = 0x3C00DEAD; W[fin_at + 1] = 0x60000001; W[fin_at + 2] = 17u << 26 | 2;
		for (int i = 0; i < fin_at + 3; i++) wbe32(ram + CODEAT + 4 * i, W[i]);
		if (k == 13) for (int i = 0; i < 8; i++) { wbe32(ram + TABLE + prog68[i] * 8, tab_words[i][0]); wbe32(ram + TABLE + prog68[i] * 8 + 4, tab_words[i][1]); ram[PROG68 + 2 * i] = prog68[i] >> 8; ram[PROG68 + 2 * i + 1] = (uint8_t)prog68[i]; }
		double best = 1e9; uint32_t chk = 0;
		for (uint32_t a = 0; a < 0x5000; a += 8) w64(SRC + a, 1.0 + a * 1e-6), w64(DST + a, 0.5);
		for (int r = 0; r < (argc > 2 ? atoi(argv[2]) : 5); r++) {
			memset(c, 0, sizeof *c); c->mem = ram; c->preg[0] = (PRegion){0, RAM, ram, 0}; c->npreg = 1; c->sys = 1; c->spr[287] = 0x80030102u; c->msr = MSR_FP | MSR_VEC; c->pc = CODEAT;
			c->gpr[3] = c->gpr[13] = SRC; c->gpr[4] = c->gpr[14] = DST; c->gpr[5] = 1; c->gpr[6] = 1103515245; c->gpr[10] = 5; c->gpr[9] = turns0[k];
			c->gpr[24] = c->gpr[25] = PROG68 - 2; c->gpr[29] = TABLE; c->gpr[28] = LINE; c->gpr[2] = LINE;
			double d1 = 1.0, sm = 1e-7, f4 = 0.99999988079071044921875; memcpy(&c->fpr[1], &d1, 8); memcpy(&c->fpr[2], &sm, 8); memcpy(&c->fpr[3], &sm, 8); memcpy(&c->fpr[4], &f4, 8);
			for (int i = 0; i < 8; i++) { double x = 1.0 + i * 0.01; memcpy(&c->fpr[10 + i], &x, 8); x = (float)x; memcpy(&c->fpr[20 + i], &x, 8); }
			f4 = 1e-7f; memcpy(&c->fpr[28], &f4, 8); f4 = 0.9999999f; memcpy(&c->fpr[29], &f4, 8);
			for (int j = 0; j < 4; j++) { float a = 1.0f, b = 1e-7f, m = 0.9999999f; uint32_t p = 0x03020100u + 0x04040404u * j;
				VF(1, a); VF(2, b); VF(3, b); VF(4, m); wbe32(c->vr[5] + 4 * j, p);
				for (int i = 0; i < 8; i++) { float x = 1.0f + i * 0.01f; VF(10 + i, x); } }
			double t = now(); jit_run(c); double d = now() - t; if (d < best) best = d;
			if (!c->halted) { printf("pas fini\n"); return 1; }
		}
		uint64_t u; memcpy(&u, &c->fpr[1], 8); chk = c->gpr[8] ^ (uint32_t)u;
		printf("%-34s %8.1f  %08x\n", NAMES[k], turns0[k] * (double)per_turn[k] / best / 1e6, chk);
	}
	return 0;
}
