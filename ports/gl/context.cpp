/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the OpenGL context of the card's renderer. Made with a hidden window by the main thread, before the machine starts;
 * then it is the renderer's thread's (render_owner.h). */
#include "gl.h"
#include "context.h"
#include "foundation.h"
#include <SDL2/SDL.h>
extern "C" {
#include "executor.h"
}
const OpticsExecutor *optics_gl_executor(void); // upstream's front end (objc.py)

pp_gl gl;
struct MTLDevice {
	SDL_Window *window;
	SDL_GLContext context;
} static one;

static bool names() // every function, or none
{
	bool all = true;
#define F(name) all &= (gl.name = (decltype(gl.name))SDL_GL_GetProcAddress("gl" #name)) != NULL;
	PP_GL_NAMES(F)
#undef F
	return all;
}
int pp_gl_open(void)
{
	static const int versions[][2] = {{3, 3}, {3, 1}};
	for (auto &v : versions) {
		SDL_GL_ResetAttributes();
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, v[0]);
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, v[1]);
		if (v[1] == 3)
			SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
		one.window = SDL_CreateWindow("card", 0, 0, 16, 16, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
		one.context = one.window ? SDL_GL_CreateContext(one.window) : NULL;
		if (one.context && names())
			break;
		if (one.context)
			SDL_GL_DeleteContext(one.context);
		if (one.window)
			SDL_DestroyWindow(one.window);
		one = {};
	}
	SDL_GL_ResetAttributes();
	if (!one.context) {
		fprintf(stderr, "card: no OpenGL 3.1 here (%s): the processor draws\n", SDL_GetError());
		return 0;
	}
	fprintf(stderr, "card: %s, OpenGL %s\n", gl.GetString(GL_RENDERER), gl.GetString(GL_VERSION));
	SDL_GL_MakeCurrent(one.window, NULL);
	OpticsExecutor x = *optics_gl_executor();
	x.frame = [](void *, PtRadeon *, uint64_t, uint32_t, uint32_t, uint32_t, void **, void **) -> int { return OPTICS_FRAME_NONE; };
	optics_frontend_set_executor(&x);
	return 1;
}
MTLDevice_p MTLCreateSystemDefaultDevice(void) { return one.context ? &one : NULL; }
bool pp_gl_current(MTLDevice_p d) { return d && !SDL_GL_MakeCurrent(d->window, d->context); }
