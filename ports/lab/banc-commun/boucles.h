/* Boucles PowerPC communes aux deux moteurs (SSS et Ptolemy-Ports). Mots d'instructions fabriques ici. */
#include <stdint.h>
#include <string.h>
static uint32_t W[4096]; static int nW;
static void e(uint32_t w) { W[nW++] = w; }
static uint32_t D_(int op, int d, int a, int imm) { return (uint32_t)op << 26 | d << 21 | a << 16 | (imm & 0xffff); }
static uint32_t X_(int d, int a, int b, int xo) { return 31u << 26 | d << 21 | a << 16 | b << 11 | xo << 1; }
static uint32_t A_(int op, int t, int a, int b, int c, int xo) { return (uint32_t)op << 26 | t << 21 | a << 16 | b << 11 | c << 6 | xo << 1; }
static uint32_t M_(int op, int s, int a, int sh, int mb, int me) { return (uint32_t)op << 26 | s << 21 | a << 16 | sh << 11 | mb << 6 | me << 1; }
static uint32_t VA_(int d, int a, int b, int c, int xo) { return 4u << 26 | d << 21 | a << 16 | b << 11 | c << 6 | xo; }
static uint32_t VX_(int d, int a, int b, int xo) { return 4u << 26 | d << 21 | a << 16 | b << 11 | xo; }
static uint32_t BC_(int bo, int bi, int from, int to) { return 16u << 26 | bo << 21 | bi << 16 | ((4 * (to - from)) & 0xfffc); }
static uint32_t B_(int from, int to, int lk) { return 18u << 26 | ((4 * (to - from)) & 0x03fffffc) | lk; }
#define MTCTR(r) (31u << 26 | (r) << 21 | 0x00090000 | 467 << 1)
#define MTLR(r) (31u << 26 | (r) << 21 | 0x00080000 | 467 << 1)
#define BLR 0x4E800020u
#define BDNZ(to) e(BC_(16, 0, nW, to))
enum { N_LOOPS = 17 };
static const char *const NAMES[N_LOOPS] = {"entiers (mullw addi srwi xor)", "fadd enchaines", "fmul enchaines", "fmadd enchaines",
	"fmadd independants", "axpy double (lfdu fmadd stfd)", "fmadds enchaines", "vaddfp enchaines", "vmaddfp enchaines",
	"vmaddfp independants", "vperm enchaines", "copie memoire (lwzu stwu)", "appel et retour (bl addi blr)", "aiguillage facon emulateur 68k",
	"fmadds independants, simples", "copie memoire (lfd stfd)", "stfd puis lfd, enchaines"};
/* ce que compte une boucle : instructions PowerPC (ou "instructions 68k" pour la derniere) par tour */
static int per_turn[N_LOOPS];
static int fin_at;	/* indice du mot ou l'arret doit etre place par le moteur */
/* Registres : r3 source, r4 destination, r9 tours, r13/r14 copies de r3/r4, r15 elements, r24.. emulateur ; TABLE alignee 512 Ko */
static uint32_t TABLE, PROG68, CODEAT;
static uint32_t tab_words[8][2]; static uint16_t prog68[16];
static void build(int k) {
	nW = 0; int top;
	switch (k) {
	case 0: e(MTCTR(9)); top = nW; e(X_(5, 5, 6, 235)); e(D_(14, 5, 5, 0x3039)); e(M_(21, 5, 7, 25, 7, 31)); e(X_(8, 8, 7, 316)); BDNZ(top); per_turn[k] = 5; break;
	case 1: e(MTCTR(9)); top = nW; for (int i = 0; i < 8; i++) e(A_(63, 1, 1, 2, 0, 21)); BDNZ(top); per_turn[k] = 8; break;
	case 2: e(MTCTR(9)); top = nW; for (int i = 0; i < 8; i++) e(A_(63, 1, 1, 0, 4, 25)); BDNZ(top); per_turn[k] = 8; break;
	case 3: e(MTCTR(9)); top = nW; for (int i = 0; i < 8; i++) e(A_(63, 1, 1, 3, 4, 29)); BDNZ(top); per_turn[k] = 8; break;
	case 4: e(MTCTR(9)); top = nW; for (int i = 0; i < 8; i++) e(A_(63, 10 + i, 10 + i, 3, 4, 29)); BDNZ(top); per_turn[k] = 8; break;
	case 5: { e(MTCTR(9)); /* r9 = tours x 512 elements ; adresses remises tous les 512 par masque */
		top = nW; e(D_(50, 5, 3, 0)); e(D_(50, 6, 4, 0)); e(A_(63, 6, 5, 6, 4, 29)); e(D_(54, 6, 4, 0));
		e(D_(14, 7, 7, 8)); e(M_(21, 7, 7, 0, 20, 31)); e(X_(3, 13, 7, 266)); e(X_(4, 14, 7, 266)); BDNZ(top); per_turn[k] = 9; break; }
	case 6: e(MTCTR(9)); top = nW; for (int i = 0; i < 8; i++) e(A_(59, 1, 1, 3, 4, 29)); BDNZ(top); per_turn[k] = 8; break;
	case 7: e(MTCTR(9)); top = nW; for (int i = 0; i < 8; i++) e(VX_(1, 1, 2, 10)); BDNZ(top); per_turn[k] = 8; break;
	case 8: e(MTCTR(9)); top = nW; for (int i = 0; i < 8; i++) e(VA_(1, 1, 3, 4, 46)); BDNZ(top); per_turn[k] = 8; break;
	case 9: e(MTCTR(9)); top = nW; for (int i = 0; i < 8; i++) e(VA_(10 + i, 10 + i, 3, 4, 46)); BDNZ(top); per_turn[k] = 8; break;
	case 10: e(MTCTR(9)); top = nW; for (int i = 0; i < 8; i++) e(VA_(1, 1, 3, 5, 43)); BDNZ(top); per_turn[k] = 8; break;
	case 11: e(MTCTR(9)); top = nW; for (int i = 0; i < 4; i++) { e(D_(32, 5, 3, 4 * i)); e(D_(36, 5, 4, 4 * i)); }
		e(D_(14, 7, 7, 16)); e(M_(21, 7, 7, 0, 18, 31)); e(X_(3, 13, 7, 266)); e(X_(4, 14, 7, 266)); BDNZ(top); per_turn[k] = 13; break;
	case 12: { e(MTCTR(9)); top = nW; int call = nW; e(0); BDNZ(top); int over = nW; e(0); int f = nW; e(D_(14, 3, 3, 1)); e(BLR); W[call] = B_(call, f, 1); W[over] = B_(over, nW, 0); per_turn[k] = 4; break; }
	case 13: { /* aiguillage : table de 65536 entrees de 8 octets, une par opcode : operation, puis saut vers la suite commune */
		int start = nW; e(0); int tail = nW; e(43u << 26 | 27 << 21 | 24 << 16 | 2); /* lhau r27,2(r24) */
		e(M_(20, 27, 29, 3, 13, 28)); /* rlwimi r29,r27,3,13,28 */ e(MTLR(29)); e(BLR);
		int loop = nW; e(D_(13, 9, 9, -1)); /* addic. r9 */ int b = nW; e(0); e(X_(25, 24, 25, 444)); /* mr r24,r25 */ e(B_(nW, tail, 0));
		W[start] = B_(start, tail, 0); W[b] = BC_(12, 2, b, nW);
		static const uint32_t ops[4] = {0x39080001 /* addi r8,r8,1 */, 0x7D295278 /* xor-like */, 0x5507103A /* rlwinm r7,r8,2,0,29 */, 0x7CE83A14 /* add r7,r8,r7 */};
		static const uint16_t codes[8] = {0x5280, 0x2001, 0xE588, 0xD081, 0x5480, 0x2203, 0xE788, 0x51C8};
		for (int i = 0; i < 8; i++) { uint32_t at = TABLE + codes[i] * 8u; prog68[i] = codes[i];
			tab_words[i][0] = i == 7 ? 0x60000000 : i % 4 == 1 ? 0x7D0A4278 : ops[i % 4];
			tab_words[i][1] = 18u << 26 | ((CODEAT + 4 * (i == 7 ? loop : tail) - (at + 4)) & 0x03fffffc); }
		per_turn[k] = 8; break; }
	/* f20-f27, f28, f29 : des nombres simples */
	case 14: e(MTCTR(9)); top = nW; for (int i = 0; i < 8; i++) e(A_(59, 20 + i, 20 + i, 28, 29, 29)); BDNZ(top); per_turn[k] = 8; break;
	case 15: e(MTCTR(9)); top = nW; for (int i = 0; i < 4; i++) { e(D_(50, 5, 3, 8 * i)); e(D_(54, 5, 4, 8 * i)); }
		e(D_(14, 7, 7, 32)); e(M_(21, 7, 7, 0, 18, 31)); e(X_(3, 13, 7, 266)); e(X_(4, 14, 7, 266)); BDNZ(top); per_turn[k] = 13; break;
	case 16: e(MTCTR(9)); top = nW; for (int i = 0; i < 4; i++) { e(D_(54, 1, 4, 0)); e(D_(50, 1, 4, 0)); } BDNZ(top); per_turn[k] = 9; break;
	}
	fin_at = nW;
}
