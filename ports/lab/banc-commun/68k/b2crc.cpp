// Le code 68k que Gaia chronometre ('GV68' 128, CRC-32, extrait de Gaia_r28.bin) dans le processeur de Basilisk II.
#include "sysdeps.h"
#include "cpu_emulation.h"
#include "main.h"
#include "prefs.h"
#include "vm_alloc.h"
#include "uae_cpu/readcpu.h"
#include "uae_cpu/newcpu.h"
#include "uae_cpu/fpu/fpu.h"
#include <time.h>
extern void *vm_acquire_mac(size_t size);
#ifdef COEUR_2021
extern int quit_program;
#else
extern bool quit_program;
#endif
#ifdef AVEC_JIT
extern void m68k_compile_execute(void);
extern void set_cache_state(int enabled);
#endif
extern uint32 ROMSize;
extern uint8 *ScratchMem;
#ifdef COEUR_2021
#define M68K_SUPER regs.s = 1;
#else
#define M68K_SUPER
#endif
static double now() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
int main(int argc, char **argv)
{
	bool jit = argc > 1 && !strcmp(argv[1], "jit");
	int one = 1; char *a0[] = {argv[0], 0}; char **av = a0;
	setvbuf(stdout, 0, _IONBF, 0);
	PrefsInit(NULL, one, av);
	PrefsReplaceBool("jit", jit); PrefsReplaceBool("jitfpu", true); PrefsReplaceInt32("jitcachesize", 8192);
	vm_init();
	RAMSize = 16 << 20; CPUType = 4; FPUType = 1; CPUIs68060 = false; TwentyFourBitAddressing = false; ROMSize = 1 << 20;
	RAMBaseHost = (uint8 *)vm_acquire_mac(RAMSize + 0x100000 + 0x10000); ROMBaseHost = RAMBaseHost + RAMSize; ScratchMem = ROMBaseHost + 0x100000 + 0x8000;
	MEMBaseDiff = (uintptr)RAMBaseHost;
	memset(RAMBaseHost, 0, RAMSize);
	if (!Init680x0()) { puts("init"); return 1; }
#ifdef AVEC_JIT
	if (jit) set_cache_state(1);
#endif
	const uint32 CODE = 0x20000, TAB = 0x30000, DON = 0x40000, DEB = 0x11000;
	FILE *f = fopen(CRC68K, "rb"); if (!f) return 1;
	fread(RAMBaseHost + CODE, 1, 200, f); fclose(f);
	for (uint32 i = 0; i < 256; i++) { uint32 c = i; for (int k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xEDB88320 : c >> 1; WriteMacInt32(TAB + 4 * i, c); }
	for (uint32 i = 0; i < 4096; i++) WriteMacInt8(DON + i, (uint8)(i * 7 + (i >> 5)));
	uint32 attendu = 0xffffffff; for (int i = 0; i < 4096; i++) attendu = ReadMacInt32(TAB + 4 * ((attendu ^ ReadMacInt8(DON + i)) & 255)) ^ attendu >> 8;
	attendu = ~attendu;
	const uint16 w[] = {0x2f3c, 0, 0, 0x2f3c, TAB >> 16, TAB & 0xffff, 0x2f3c, 0, 4096, 0x2f3c, DON >> 16, DON & 0xffff, 0x4eb9, CODE >> 16, CODE & 0xffff, 0x4fef, 16, 0x5387, 0x66da, 0x7100};
	for (unsigned i = 0; i < sizeof w / 2; i++) WriteMacInt16(DEB + 2 * i, w[i]);
	const uint32 tours = jit ? 60000 : 12000;
	double best = 1e9;
	for (int r = 0; r < 5; r++) {
		for (int i = 0; i < 8; i++) m68k_dreg(regs, i) = 1, m68k_areg(regs, i) = 0;
		m68k_dreg(regs, 7) = tours; m68k_areg(regs, 7) = 0x8000;
		M68K_SUPER m68k_setpc(DEB); fill_prefetch_0(); quit_program = false; SPCFLAGS_INIT(0);
		double t = now();
#ifdef AVEC_JIT
		if (jit) m68k_compile_execute(); else
#endif
		m68k_execute();
		t = now() - t; if (t < best) best = t;
	}
	printf("CRC-32 en code 68k : %7.1f Mo/s, soit %5.0f M instructions 68k/s   resultat %s\n", tours * 4096.0 / best * 1e-6, tours * 40960.0 / best * 1e-6,
	       m68k_dreg(regs, 0) == attendu ? "juste" : "FAUX");
	_exit(0);
}
