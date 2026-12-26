/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: several G4s, a loop that only waits for another one. It goes back to its own start, reads, compares, stores nothing, and
 * each turn is the same as the one before. A computer has seldom one free core for each G4: the G4 that is waited for then stands in
 * line behind the one that waits, and a turn of a few instructions took the host's whole slice, 4 ms; Tiger with two G4s on two cores,
 * one of them busy with another program, had not started after two minutes. The translated loop leaves after a hundred turns or so (a
 * few microseconds) and its thread lets the others go first. Included by translator.c. */
#include <sched.h>
static int pp_waits(const uint8_t *page, uint32_t pc) {
    uint32_t first_read = 0, written = 0, fields_read = 0, fields = 0, reads = 0; /* registers, fields of CR: read before written here */
    for (uint32_t at = pc & 4095, n = 0; n < 16 && at < 4096; n++, at += 4) {
        const uint32_t in = be32(page + at), xo = in >> 1 & 1023, d = in >> 21 & 31, a = in >> 16 & 31, b = in >> 11 & 31, D = 1u << d, A = 1u << a, B = 1u << b, A0 = a ? A : 0;
        uint32_t uses = 0, sets = 0, uses_f = 0, sets_f = 0;
        switch (in >> 26) {
        case 16: /* bc: not with CTR, not a call */
            if (in & 3 || !(d & 4))
                return 0;
            uses_f = d & 16 ? 0 : 1u << (a >> 2);
            if (at + (uint32_t)(int16_t)in == (pc & 4095))
                return reads && !(first_read & written) && !((fields_read | (uses_f & ~fields)) & fields);
            break;
        case 18:
            return !(in & 3) && at + (uint32_t)((int32_t)(in << 6) >> 6) == (pc & 4095) && reads && !(first_read & written) && !(fields_read & fields);
        case 32: case 34: case 40: case 42: uses = A0, sets = D, reads = 1; break; /* lwz, lbz, lhz, lha */
        case 7: case 8: case 12: uses = A, sets = D; break;
        case 13: uses = A, sets = D, sets_f = 1; break;
        case 14: case 15: uses = A0, sets = D; break;
        case 10: case 11: uses = A, sets_f = 1u << (d >> 2); break;
        case 20: uses = A | D, sets = A, sets_f = in & 1; break;
        case 21: uses = D, sets = A, sets_f = in & 1; break;
        case 23: uses = D | B, sets = A, sets_f = in & 1; break;
        case 24: case 25: case 26: case 27: uses = D, sets = A; break;
        case 28: case 29: uses = D, sets = A, sets_f = 1; break;
        case 19:
            if (xo != 150) /* isync */
                return 0;
            break;
        case 31:
            switch (xo) {
            case 0: case 32: uses = A | B, sets_f = 1u << (d >> 2); break;
            case 20: case 23: case 87: case 279: case 343: uses = A0 | B, sets = D, reads = 1; break; /* lwarx, lwzx, lbzx, lhzx, lhax */
            case 24: case 28: case 60: case 124: case 284: case 316: case 412: case 444: case 476: case 536: uses = D | B, sets = A, sets_f = in & 1; break;
            case 26: case 824: case 922: case 954: uses = D, sets = A, sets_f = in & 1; break;
            case 40: case 266: uses = A | B, sets = D, sets_f = in & 1; break;
            case 104: uses = A, sets = D, sets_f = in & 1; break;
            case 83: case 339: case 371: sets = D; break; /* mfmsr, mfspr, mftb */
            case 598: case 854: break;                    /* sync, eieio */
            default: return 0;
            }
            break;
        default: return 0;
        }
        first_read |= uses & ~written, written |= sets, fields_read |= uses_f & ~fields, fields |= sets_f;
    }
    return 0;
}
/* The thread's turn is over, for the moment. The lock is not held meanwhile. */
static void pp_let_others(void) {
    pt_smp_sleep_begin();
    sched_yield();
    pt_smp_sleep_end();
}
#define PP_WAITS(page, pc) (pt_smp_cpus() > 1 && pp_waits(page, pc))
