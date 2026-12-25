/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the emulated card draws with this computer's (gl/) */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
int pp_gl_open(void);		/* main thread, before the machine: 0: no OpenGL here that can */
extern int pp_card_draws;	/* machine.c: Mac OS X's ATI drivers know the card and use it; 0: it only shows a picture */
#ifdef __cplusplus
}
#endif
