/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports, for the two translators: the large pointers of Photoshop 7 in Mac OS X (a brush of 39 pixels on the screen). Adobe's own library
 * draws them, in a thread that looks where the mouse is, draws, and sleeps for 1/60 s (usleep(16666)): 50 to 57 pictures a second, never 60,
 * on a real Mac too, and beside the screen's 60 one is missing now and then: the hand feels it. Here it sleeps for 10 ms, so the window server
 * has a new place for each of its pictures. Known by the instructions around the number and their place in the page; nothing in the guest's memory
 * nor on its disk changes. PP_MEND=0: as Adobe left it. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
static inline uint32_t pp_pace(uint32_t in, uint32_t pc, const uint8_t *page) {
    enum { SLEEP = 0x3860411a /* li r3,16666 */, LESS = 0x38602710 /* li r3,10000 */ };
    static const uint32_t around[2][5] = {{0x2b0, 0x2c1b0000, 0x40a2001c, 0x4800071d, 0x48000010},  /* it draws the pointer in a window */
                                          {0x42c, 0x7fa80120, 0x40a2000c, 0x480005a1, 0x3b400000}}; /* it moves that window */
    static int said;
    if (in != SLEEP || !page)
        return in;
    const uint8_t *p = page + (pc & 4095);
    for (int k = 0; k < 2; k++) {
        const uint32_t *w = around[k];
        if ((pc & 4095) != w[0] || be32(p - 8) != w[1] || be32(p - 4) != w[2] || be32(p + 4) != w[3] || be32(p + 8) != w[4])
            continue;
        const char *no = getenv("PP_MEND");
        if (no && !atoi(no))
            return in;
        if (!said++)
            fprintf(stderr, "machine: Photoshop's large pointers look at the mouse every 10 ms, not 16.7\n");
        return LESS;
    }
    return in;
}
