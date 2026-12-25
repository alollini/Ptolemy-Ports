/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: before a test's main(): OpenGL's contexts, so that upstream's tests of its Metal executor run as they are on ours
 * (tests.sh). */
#include "context.h"
#include <SDL.h>
#include <stdlib.h>
__attribute__((constructor)) static void open()
{
	SDL_SetMainReady();
	if (SDL_Init(SDL_INIT_VIDEO) || !pp_gl_open("test", 64, 64, SDL_WINDOW_HIDDEN))
		exit(77);
}
