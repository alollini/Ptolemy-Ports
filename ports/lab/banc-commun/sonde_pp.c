/* La sonde 1.4 de SSS (21 684 cas) dans le traducteur de Ptolemy-Ports ; argument "interp" : son interpreteur.
   -DCOMMUN : en memoire directe. Le fichier produit se compare avec tools/probe/compare.py de SSS.
   Sur ARM (Raspberry Pi 5), avec ports/arm.c, epicycle/softmmu.c et epicycle/nohv.c a la place de translator.c, fma-bits.c, g4.c et nohv.c. */
#include "exec_backend.h"
#include "ppc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include "probe_core.h"
#include "runner_code.h"
#ifdef __aarch64__
CPU *pt_hv_init(int sys);
void pt_hv_map(void *host, uint32_t base, uint64_t size, int ro);
int pt_jit_count;
#else
void pt_x64_jit_flush(void);
#endif
int sys_call(CPU *c) { if (c->gpr[0] == 0xDEAD0001u) { c->halted = 1; return 0; } ppc_exception(c, 0xC00, c->pc, 0); return 0; }
enum { RAM = 16 << 20, CODE = 0x10000, RET = 0x18000, DATA = 0x200000, STACK = 0x30ff00, SLOT_W = SLOT_WORDS };
static uint8_t *ram; static CPU cpu; static int interp; static long faults;
static void kexec(void *u, unsigned char *ctx, const unsigned long *insns, int n) {
#ifdef __aarch64__ /* son processeur garde ses tables d'un cas a l'autre */
	static CPU *c;
	if (!c) c = pt_hv_init(1), pt_hv_map(ram, 0, RAM, 0);
#else
	CPU *c = &cpu;
#endif
	for (int i = 0; i < SLOT_W; i++) wbe32(ram + CODE + 4 * (RUNNER_VEC_SLOT + i), i < n ? (uint32_t)insns[i] : 0x60000000);
#ifdef __aarch64__
	memset(c->gpr, 0, sizeof c->gpr); memset(c->cr, 0, sizeof c->cr); memset(c->fpr, 0, sizeof c->fpr); memset(c->vr, 0, sizeof c->vr);
	c->ctr = c->ca = c->so = c->ov = c->xer_bc = c->fpscr = c->fs_kind = c->reserve = c->vscr = 0; c->halted = 0; c->xgen++;
#else
	memset(c, 0, sizeof *c);
#endif
	c->mem = ram; c->preg[0] = (PRegion){0, RAM, ram, 0}; c->npreg = 1; c->sys = 1; c->spr[287] = 0x80030102u;
	c->msr = MSR_FP | MSR_VEC; c->pc = CODE; c->gpr[1] = STACK; c->gpr[3] = DATA; c->lr = RET;
	if (interp) { int s = 0; while (!c->halted && s++ < 100000) interp_step(c); ppc_fp_settle(c); }
#ifdef __aarch64__
	else jit_run(c), ppc_fp_settle(c);
#else
	else { pt_x64_jit_flush(); jit_run(c); }
#endif
	if (!c->halted) { fprintf(stderr, "pas arrete, pc %08x\n", c->pc); exit(1); }
}
static void kout(void *u, const char *s, long n) { fwrite(s, 1, n, stdout); }
int main(int argc, char **argv) {
	interp = argc > 1 && !strcmp(argv[1], "interp");
	ram = mmap(0, RAM, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	static const uint32_t halt[3] = {0x3C00DEAD, 0x60000001, 17u << 26 | 2};
	for (uint32_t v = 0x100; v < 0x3000; v += 0x100) for (int i = 0; i < 3; i++) wbe32(ram + v + 4 * i, halt[i]);
	for (int i = 0; i < 3; i++) wbe32(ram + RET + 4 * i, halt[i]);
	for (int i = 0; i < RUNNER_VEC_WORDS; i++) wbe32(ram + CODE + 4 * i, (uint32_t)runner_vec[i]);
	ProbeEnv env = {kexec, kout, 0, 1, "\n"};
	pt_jit_count = 0;
#ifdef COMMUN
	pt_jit_flat = 1; pt_jit_flat_base = (uintptr_t)ram;
#endif
	probe_init();
	printf("# ShapeShift Probe on Ptolemy-Ports (%s)\n# start cases=%ld crc=%08lx\n", interp ? "interpreter" : "JIT", probe_ncases, probe_blob_crc());
	for (int g = 0; g < probe_ngroups; g++) { printf("## %s\n", probe_groups[g].name); probe_run_group(&env, g, ram + DATA); printf("# end\n"); }
	printf("# done\n");
	return 0;
}
