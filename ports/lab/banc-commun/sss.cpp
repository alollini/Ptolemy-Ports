// Les boucles dans le moteur de ShapeShiftShaver (meme colle que tools/kprobe)
#include "glue.inc"
#include <time.h>
extern "C++" {
#include "boucles.h"
}
static double now() { timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec + ts.tv_nsec * 1e-9; }
int main(int argc, char **argv)
{
	setvbuf(stdout, 0, _IONBF, 0); const uint32 SRC = 0x20000000, DST = 0x20100000; TABLE = 0x10800000; PROG68 = 0x20200000; CODEAT = CODE_BASE + 0x1000;
	map_fixed(CODE_BASE, 0x10000); map_fixed(SRC, 0x300000); map_fixed(TABLE, 0x80000);
	test_cpu *cpu = new test_cpu; cpu->enable_jit();
	const int turns0[N_LOOPS] = {4000000,1000000,1000000,300000,300000,1000000,300000,300000,300000,300000,1000000,2000000,3000000,1000000,1000000,2000000,1000000,1000000,300000,100000,1000000};
	for (int k = 0; k < N_LOOPS; k++) {
		CODEAT = CODE_BASE + 0x1000 + 0x400 * k; build(k); W[fin_at] = POWERPC_EMUL_OP;
		for (int i = 0; i <= fin_at; i++) vm_write_memory_4(CODEAT + 4*i, W[i]);
		if (k == 13) for (int i = 0; i < 8; i++) { vm_write_memory_4(TABLE + prog68[i]*8, tab_words[i][0]); vm_write_memory_4(TABLE + prog68[i]*8 + 4, tab_words[i][1]); vm_write_memory_2(PROG68 + 2*i, prog68[i]); }
		union { double d; uint64 u; } v; double best = 1e9; uint32 chk = 0;
		for (uint32 a = 0; a < 0x5000; a += 8) { v.d = 1.0 + a * 1e-6; vm_write_memory_8(SRC + a, v.u); v.d = 0.5; vm_write_memory_8(DST + a, v.u); }
		for (int r = 0; r < 5; r++) {
			cpu->g(3) = cpu->g(13) = SRC; cpu->g(4) = cpu->g(14) = DST; cpu->g(5) = 1; cpu->g(6) = 1103515245; cpu->g(7) = 0; cpu->g(8) = 0; cpu->g(10) = 5; cpu->g(9) = turns0[k];
			cpu->g(24) = PROG68 - 2; cpu->g(25) = PROG68 - 2; cpu->g(29) = TABLE; cpu->g(28) = LINE; cpu->g(27) = 0;
			v.d = 1.0; cpu->f(1) = v.u; for (int i = 0; i < 8; i++) { v.d = 1.0 + i * 0.01; cpu->f(10+i) = v.u; v.d = (float)v.d; cpu->f(20+i) = v.u; } v.d = 1e-7f; cpu->f(28) = v.u; v.d = 0.9999999f; cpu->f(29) = v.u;
			v.d = 1e-7; cpu->f(2) = v.u; cpu->f(3) = v.u; v.d = 0.99999988079071044921875; cpu->f(4) = v.u;
			for (int j = 0; j < 4; j++) { cpu->vr(1).f[j] = 1.0f; cpu->vr(2).f[j] = 1e-7f; cpu->vr(3).f[j] = 1e-7f; cpu->vr(4).f[j] = 0.9999999f; for (int i = 0; i < 8; i++) cpu->vr(10+i).f[j] = 1.0f + i * 0.01f; cpu->vr(5).w[j] = 0x03020100u + 0x04040404u * j; }
			const double t = now(); cpu->execute(CODEAT); const double d = now() - t; if (d < best) best = d;
		}
		v.u = cpu->f(1); chk = cpu->g(8) ^ cpu->g(3) ^ (uint32)v.u;
		printf("%-34s %8.1f  %08x\n", NAMES[k], turns0[k] * (double)per_turn[k] / best / 1e6, chk);
	}
}
