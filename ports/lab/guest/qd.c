/* SPDX-License-Identifier: GPL-2.0-or-later */
/* qd.c - QuickDraw straight on the screen, as games and Classic do it, at 256 colours, thousands and millions; and the
 * bare memory of the card. The screen is taken for half a minute.
 * SYMBOLS: CGMainDisplayID CGDisplayBestModeForParameters CGDisplaySwitchToMode CGDisplayCapture CGReleaseAllDisplays
 * CreateNewPortForCGDisplayID SetPort PaintRect PaintOval MoveTo LineTo DrawString ScrollRect CopyBits ForeColor
 * CGDisplayBaseAddress CGDisplayBytesPerRow CGDisplayPixelsWide CGDisplayPixelsHigh NewRgn InvertRect TextSize
 * CGDisplayCurrentMode GetPortBitMapForCopyBits */
#include "guest.h"
enum { ID, MODE, SWITCH, CAPTURE, RELEASE, PORT, SETPORT, RECT, OVAL, MOVETO, LINETO, TEXT, SCROLL, COPY, COLOR, BASE, ROW, WIDTH, HEIGHT,
       REGION, INVERT, SIZE, CURRENT, BITMAP };
typedef struct {
    short top, left, bottom, right;
} Rect;
static u32 seed;
static int W, H;
static const u32 colors[8] = {33, 30, 69, 205, 341, 409, 273, 137};
static u32 rnd(u32 n) { return seed = seed * 1103515245 + 12345, (seed >> 8) % n; }
static Rect somewhere(void) {
    Rect r = {.left = (short)rnd(W - 200), .top = (short)(40 + rnd(H - 240))};
    r.right = r.left + 10 + rnd(190), r.bottom = r.top + 10 + rnd(190);
    return r;
}
#define RATE(name, BODY)                                                                                                     \
    do {                                                                                                                    \
        seed = 1;                                                                                                           \
        u64 t = tb();                                                                                                       \
        int n = 0;                                                                                                          \
        do                                                                                                                  \
            for (int i = 0; i < 10; i++, n++) {                                                                             \
                BODY;                                                                                                       \
            }                                                                                                               \
        while (ns(t) < 5e8);                                                                                                \
        ps(name, 0), pc(' '), pu((u32)(n * 1e9 / ns(t)), 0), ps("/s  ", 0), flush();                                        \
    } while (0)
#define FILL(name, type)                                                                                                     \
    do {                                                                                                                    \
        u64 t = tb();                                                                                                       \
        int n = 0;                                                                                                          \
        for (; ns(t) < 2e8; n++)                                                                                            \
            for (volatile type *p = (type *)base; (u8 *)p < base + bytes; p++)                                              \
                *p = 7;                                                                                                     \
        ps(name, 0), pc(' '), pu((u32)((double)bytes * n * 1e3 / ns(t)), 0), ps(" MB/s  ", 0), flush();                     \
    } while (0)
void run_all(void) {
    calibrate();
    u32 id = F(ID), before = F(CURRENT, id), exact;
    if (F(CAPTURE, id))
        return;
    W = F(WIDTH, id), H = F(HEIGHT, id);
    for (int bits = 8; bits <= 32; bits *= 2) {
        u32 mode = F(MODE, id, bits, W, H, &exact);
        F(SWITCH, id, mode);
        u32 port = F(PORT, id), region = F(REGION), map = F(BITMAP, port), row = F(ROW, id), bytes = row * (H - 40);
        u8 *base = (u8 *)F(BASE, id) + 40 * row;
        Rect big = {100, 100, 500, 600}, a = {100, 100, 400, 400}, b = {200, 450, 500, 750};
        pu(W, 0), pc('x'), pu(H, 0), pc('x'), pu(bits, 0), ps(": ", 0);
        F(SETPORT, port), F(SIZE, 12);
        RATE("copy", F(COPY, map, map, i & 1 ? &a : &b, i & 1 ? &b : &a, 0, 0));
        RATE("rectangles", Rect r = somewhere(); F(COLOR, colors[i & 7]); F(RECT, &r));
        RATE("ovals", Rect r = somewhere(); F(COLOR, colors[i & 7]); F(OVAL, &r));
        RATE("lines", F(COLOR, colors[i & 7]); F(MOVETO, rnd(W), 40 + rnd(H - 40)); F(LINETO, rnd(W), 40 + rnd(H - 40)));
        RATE("text", F(COLOR, colors[i & 7]); F(MOVETO, rnd(W - 200), 60 + rnd(H - 80)); F(TEXT, "\031The quick brown fox jumps"));
        RATE("invert", Rect r = somewhere(); F(INVERT, &r));
        RATE("scroll", F(SCROLL, &big, 0, i & 1 ? 3 : -3, region));
        F(COLOR, 341);
        RATE("copy in green", F(COPY, map, map, i & 1 ? &a : &b, i & 1 ? &b : &a, 0, 0));
        ps("| ", 0);
        FILL("stb", u8);
        FILL("stw", u32);
        FILL("stfd", double);
        pc('\n');
    }
    F(SWITCH, id, before), F(RELEASE);
}
