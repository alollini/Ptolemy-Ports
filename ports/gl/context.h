/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the emulated card draws with this computer's (gl/), and the window is OpenGL's too. The main thread's calls. */
#pragma once
#include <SDL_video.h>
#ifdef __cplusplus
extern "C" {
#endif
extern int pp_card_draws; /* machine.c: Mac OS X's ATI drivers know the card and use it; 0: it only shows a picture */
/* The window, before the machine starts, and the card's renderer. NULL: no OpenGL here that can. */
SDL_Window *pp_gl_open(const char *title, int w, int h, uint32_t flags);
void pp_gl_close(void);
void pp_gl_spent(void); /* with the setting jitcounters: a line in log.txt, what the card's thread did since the last one */
void pp_gl_mine(void); /* before the calls below, when another window has drawn since (the settings) */
/* What it shows: n rows from y on of a w by h screen that the processor draws, 0x00RRGGBB; the pointer's picture (at most 64 by 64);
 * the Mac's colour curves, 256 words, NULL: none. */
void pp_gl_rows(const uint32_t *, int w, int h, int y, int n);
void pp_gl_pointer(const uint32_t *image, unsigned w, unsigned h);
void pp_gl_curves(const uint32_t *);
/* A w by h screen there in the window (in its pixels), the pointer's corner at x, y. drawn: the card's own picture of it
 * (PtRadeonFrame.metal_texture), NULL: the rows above. */
void pp_gl_show(const SDL_Rect *where, int smooth, int w, int h, int pointer_shown, int x, int y, void *drawn);
#ifdef __cplusplus
}
#endif
