/* lswi and stswi on a page that is not there: the system maps it elsewhere (EA 0x8nn060 -> physical 0xCnn060), then the
 * instruction comes back. Filling the table after the fault, with DR off, gives it the page EA = RA: wrong data read, wrong
 * page written. From the root of the repository; the last line of output counts the faults:
 * gcc -std=gnu11 -O2 -w -DPP_G4 -include ports/compat/pp_compat.h -Iports/compat -iquote include -iquote epicycle -iquote src \
 *   -iquote ports ports/lab/lswi-test.c ports/translator.c ports/fma-bits.c ports/g4.c ports/nohv.c epicycle/interp.c \
 *   epicycle/mmu.c epicycle/altivec.c -o /tmp/lswi-test -pthread -lm && /tmp/lswi-test */
#include "exec_backend.h"
#include "ppc.h"
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
enum { RAM = 16 << 20 };
#define SPR(n) (((n) & 31) << 16 | ((n) >> 5) << 11)
#define MTSPR(n, s) (31u << 26 | (s) << 21 | SPR(n) | 467 << 1)
#define X(d, a, b, xo) (31u << 26 | (d) << 21 | (a) << 16 | (b) << 11 | (xo) << 1)
static uint8_t *ram; static uint32_t ici;
static void w(uint32_t x) { wbe32(ram + ici, x); ici += 4; }
static uint32_t arret(CPU *c, int spr, int e, uint32_t v) { (void)spr; (void)e; (void)v; c->halted = 1; return 0; }
static void li32(int r, uint32_t v) { w(15u << 26 | r << 21 | v >> 16); w(24u << 26 | r << 21 | r << 16 | (v & 0xffff)); }
static uint32_t rd(uint32_t a) { return ram[a]<<24|ram[a+1]<<16|ram[a+2]<<8|ram[a+3]; }
int sys_call(CPU *c) { ppc_exception(c, 0xC00, c->pc, 0); return 0; }
static int fautes;
static void run(const char *nom, int st, int temoin, uint32_t code) {
    static CPU cpu; CPU *c = &cpu;
    uint32_t ea = 0x800060 + (code & 0xF000), pa = ea + 0x400000, pteg = 0x200000 + ((ea >> 12 & 0x3ff) << 6);
    memset(c, 0, sizeof *c);
    wbe32(ram + ea, 0xBADBAD00); wbe32(ram + pa, 0x600D0000); wbe32(ram + pteg, 0);
    ici = 0x300;
    w(36u<<26|22u<<21|20u<<16|4); w(0x7C0004AC); w(36u<<26|21u<<21|20u<<16); w(0x7C0004AC); w(0x4C000064);
    ici = code;
    uint32_t in = temoin ? (st ? 36u<<26 : 32u<<26) | 5u<<21 | 3u<<16 : X(5, 3, 4, st ? 725 : 597);
    w(in); w(0x60000000); w(in); w(MTSPR(22, 11)); w(0x48000000);
    c->mem = ram; c->preg[0] = (PRegion){0, RAM, ram, 0}; c->npreg = 1; c->sys = 2; c->spr[287] = 0x80030102u; c->env_spr = arret;
    c->msr = MSR_FP | MSR_ME | MSR_DR; c->spr[25] = 0x200000;
    c->gpr[20] = pteg; c->gpr[21] = 0x80000000u | (ea >> 22 & 63); c->gpr[22] = (pa & ~0xfffu) | 0x182;
    c->pc = code; c->gpr[3] = ea; c->gpr[5] = 0x12345678;
    jit_run(c);
    int ok = st ? rd(pa) == 0x12345678 && rd(ea) == 0xBADBAD00 : c->gpr[5] == 0x600D0000;
    fautes += !ok;
    printf("%-26s %s  register %08x  its page %08x  other page %08x\n", nom, ok ? "right" : "WRONG", c->gpr[5], rd(pa), rd(ea));
}
int main(void) {
    ram = mmap(0, RAM, PROT_READ|PROT_WRITE, MAP_PRIVATE|MAP_ANONYMOUS, -1, 0);
    setvbuf(stdout,0,_IONBF,0); pt_jit_count = 0;
    run("lwz (reference)", 0, 1, 0x11000); run("stw (reference)", 1, 1, 0x12000);
    run("lswi, page not there", 0, 0, 0x13000); run("stswi, page not there", 1, 0, 0x14000);
    printf("%d wrong\n", fautes);
    return fautes;
}
