/* La sonde 1.4 de SSS (21 684 cas) dans le traducteur de Ptolemy-Ports ; argument "interp" : son interpreteur.
   -DCOMMUN : en memoire directe. Le fichier produit se compare avec tools/probe/compare.py de SSS. */
#include "exec_backend.h"
#include "ppc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include "probe_core.h"
#include "runner_code.h"
void pt_x64_jit_flush(void);
int sys_call(CPU *c) { if (c->gpr[0] == 0xDEAD0001u) { c->halted = 1; return 0; } ppc_exception(c, 0xC00, c->pc, 0); return 0; }
enum { RAM = 16 << 20, CODE = 0x10000, RET = 0x18000, DATA = 0x200000, STACK = 0x30ff00, SLOT_W = SLOT_WORDS };
static uint8_t *ram; static CPU cpu; static int interp; static long faults;
static void kexec(void *u, unsigned char *ctx, const unsigned long *insns, int n) {
	CPU *c = &cpu;
	for (int i = 0; i < SLOT_W; i++) wbe32(ram + CODE + 4 * (RUNNER_VEC_SLOT + i), i < n ? (uint32_t)insns[i] : 0x60000000);
	memset(c, 0, sizeof *c); c->mem = ram; c->preg[0] = (PRegion){0, RAM, ram, 0}; c->npreg = 1; c->sys = 1; c->spr[287] = 0x80030102u;
	c->msr = MSR_FP | MSR_VEC; c->pc = CODE; c->gpr[1] = STACK; c->gpr[3] = DATA; c->lr = RET;
	if (interp) { int s = 0; while (!c->halted && s++ < 100000) interp_step(c); ppc_fp_settle(c); }
	else { pt_x64_jit_flush(); jit_run(c); }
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
