/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports, pre-G5: a program made for the G5 in 32 bits (gcc -mcpu=970 -mno-powerpc64) has no 64-bit instruction of its own, but the
 * compiler's own small functions for "long long" (libgcc) were made with them: thirteen in MachFox 3.3 and 3.4, among 90 MB without one. A
 * G4 has no 64-bit registers to give: each is answered here in one step, as a whole. Known by twelve instructions from its first 64-bit one
 * (operation 30, which both translators leave to the interpreter; the one that may stand before it only compares or prepares); nothing in
 * the guest's memory nor on its disk changes. Included by interp.c. ports/lab/preg5-test.c tries them. */
static int pp_g5_helper(CPU *c, uint32_t pc) {
    enum { LSHR, ASHL, ASHR, CMP, UCMP, CTZ, POP, UDIV, UMOD, DIV, MOD, FLOAT, UFLOAT, ALL };
    static const uint32_t known[ALL] = {0x0630F882, 0x93F70526, 0x6FCFD282, 0x37014955, 0x835AD195, 0x6B0EA261, 0x7070EF53,
                                        0x7ECF004D, 0xE92C13F9, 0x7BEEBE4B, 0x1045BE4B, 0x2FB69468, 0x08484373};
    uint32_t w, h = 2166136261u;
    int k = 0, n = (int)(c->gpr[5] & 63);
    for (uint32_t i = 0; i < 12; i++) {
        if (ppc_peek_insn32(c, pc + 4 * i, &w))
            return 0;
        h = (h ^ w) * 16777619u;
    }
    while (k < ALL && known[k] != h)
        k++;
    uint64_t x = (uint64_t)c->gpr[3] << 32 | c->gpr[4], y = (uint64_t)c->gpr[5] << 32 | c->gpr[6], r = 0;
    int64_t a = (int64_t)x, b = (int64_t)y;
    double f;
    int lost = !y || (y == UINT64_MAX && x == 1ull << 63); /* no quotient: a real one leaves anything */
    switch (k) {
    case LSHR: r = x >> n; break;
    case ASHL: r = x << n; break;
    case ASHR: r = (uint64_t)(a >> n); break;
    case CMP: r = a < b ? 0 : a == b ? 1 : 2; break;
    case UCMP: r = x < y ? 0 : x == y ? 1 : 2; break;
    case CTZ: r = x ? (uint64_t)__builtin_ctzll(x) : 64; break;
    case POP: r = (uint64_t)__builtin_popcountll(x); break;
    case UDIV: r = y ? x / y : 0; break;
    case UMOD: r = y ? x % y : x; break;
    case DIV: r = lost ? 0 - x : (uint64_t)(a / b); break;
    case MOD: r = lost ? (y ? 0 : x) : (uint64_t)(a % b); break;
    case FLOAT: f = (float)a; break;
    case UFLOAT: f = (float)x; break;
    default: return 0;
    }
    if (k == FLOAT || k == UFLOAT)
        memcpy(&c->fpr[1], &f, 8);
    else if (k >= CMP && k <= POP) /* an int */
        c->gpr[3] = (uint32_t)r;
    else
        c->gpr[3] = (uint32_t)(r >> 32), c->gpr[4] = (uint32_t)r;
    static int said;
    if (!said++)
        fprintf(stderr, "processor: pre-G5: the compiler's 64-bit helpers of this program are answered whole\n");
    c->pc = c->lr & ~3u;
    return 1;
}
