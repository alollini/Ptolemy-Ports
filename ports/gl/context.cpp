/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the two OpenGL contexts, which share their textures. The window's, the main thread's: it shows the guest's screen, the
 * pointer over it and the Mac's own colour curves. The card's, made with a hidden window before the machine starts, then the renderer's
 * thread's (render_owner.h). So what the card draws goes to the window without passing through the processor. */
#include "context.h"
#include "renderer.h"
#include <SDL.h>
#include <algorithm>
#include <atomic>
#include <chrono>
extern "C" {
#include "executor.h"
}

pp_gl gl;
struct MTLDevice {
	SDL_Window *window;
	SDL_GLContext context;
} static view, card;
static GLuint program, rows, pointer, curves;
static GLint size_at, pointer_at;
static float pointer_w, pointer_h, curves_on;

/* With the setting jitcounters: what the card's thread spends in each function of OpenGL, for log.txt (pp_gl_spent). */
enum {
#define F(name) at_##name,
	PP_GL_NAMES(F) PP_GL_MAYBE(F) FUNCTIONS
#undef F
};
static struct Spent {
	const char *its;
	uint64_t n, ns, longest;
} spent[FUNCTIONS];
static SDL_threadID card_thread;
template <int I, class F> struct Watched;
template <int I, class R, class... A> struct Watched<I, R (*)(A...)> {
	static inline R (*real)(A...);
	struct Clock {
		const std::chrono::steady_clock::time_point from = std::chrono::steady_clock::now();
		~Clock()
		{
			const uint64_t ns = (uint64_t)(std::chrono::steady_clock::now() - from).count();
			if (SDL_ThreadID() == card_thread)
				spent[I].n++, spent[I].ns += ns, spent[I].longest = std::max(spent[I].longest, ns);
		}
	};
	static R call(A... a) { Clock clock; return real(a...); }
};
static bool names() // every function, or none
{
	bool all = true;
	const char *watch = getenv("PT_PROFILE");
#define F(name) all &= (gl.name = (decltype(gl.name))SDL_GL_GetProcAddress("gl" #name)) != NULL;
	PP_GL_NAMES(F)
#undef F
#define F(name) gl.name = SDL_GL_ExtensionSupported("GL_ARB_buffer_storage") ? (decltype(gl.name))SDL_GL_GetProcAddress("gl" #name) : NULL;
	PP_GL_MAYBE(F)
#undef F
	if (watch && *watch == '1') {
#define F(name) \
	spent[at_##name].its = #name; \
	if (gl.name) \
		Watched<at_##name, decltype(gl.name)>::real = gl.name, gl.name = Watched<at_##name, decltype(gl.name)>::call;
		PP_GL_NAMES(F) PP_GL_MAYBE(F)
#undef F
	}
	return all;
}
std::atomic<uint64_t> pp_gl_asked, pp_gl_waited; // render_owner.h: on()
void pp_gl_spent(void)
{
	static Spent before[FUNCTIONS];
	Spent now[FUNCTIONS];
	uint64_t all = 0;
	std::string line;
	for (int i = 0; i < FUNCTIONS; i++) {
		now[i] = {spent[i].its, spent[i].n - before[i].n, spent[i].ns - before[i].ns, spent[i].longest};
		before[i] = spent[i], spent[i].longest = 0, all += now[i].ns;
	}
	std::sort(now, now + FUNCTIONS, [](const Spent &a, const Spent &b) { return a.ns > b.ns; });
	char text[120];
	for (int i = 0; i < 6 && now[i].ns >= 1000000; i++) {
		snprintf(text, sizeof text, ", %s %.0f (%llu times, longest %.1f)", now[i].its, now[i].ns / 1e6, (unsigned long long)now[i].n, now[i].longest / 1e6);
		line += text;
	}
	const uint64_t asked = pp_gl_asked, waited = pp_gl_waited;
	static uint64_t was_asked, was_waited;
	if (all >= 1000000)
		fprintf(stderr, "card: asked %llu times, waited for %.0f ms; in OpenGL's functions %.0f ms%s\n", (unsigned long long)(asked - was_asked),
			(waited - was_waited) / 1e6, all / 1e6, line.c_str());
	was_asked = asked, was_waited = waited;
}
static GLuint compile(GLenum kind, const std::string &text, std::string &why)
{
	GLint major = 0, minor = 0, ok = 0;
	gl.GetIntegerv(GL_MAJOR_VERSION, &major);
	gl.GetIntegerv(GL_MINOR_VERSION, &minor);
	const char *const all[] = {major * 10 + minor >= 33 ? "#version 330\n" : "#version 140\n#extension GL_ARB_shader_bit_encoding : require\n", text.c_str()};
	const GLuint s = gl.CreateShader(kind);
	gl.ShaderSource(s, 2, all, NULL);
	gl.CompileShader(s);
	gl.GetShaderiv(s, GL_COMPILE_STATUS, &ok);
	if (ok)
		return s;
	char log[2048] = "";
	gl.GetShaderInfoLog(s, sizeof log, NULL, log);
	gl.DeleteShader(s);
	why = log;
	if (getenv("PP_GL_TEXT"))
		fprintf(stderr, "%s%s\n%s\n", all[0], text.c_str(), log);
	return 0;
}
GLuint pp_gl_program(const std::string &vertex, const std::string &fragment, unsigned inputs, std::string &why)
{
	const GLuint v = compile(GL_VERTEX_SHADER, vertex, why), f = v ? compile(GL_FRAGMENT_SHADER, fragment, why) : 0;
	GLuint p = f ? gl.CreateProgram() : 0;
	GLint ok = 0;
	if (p) {
		gl.AttachShader(p, v);
		gl.AttachShader(p, f);
		for (unsigned j = 0; j < inputs; j++)
			gl.BindAttribLocation(p, j, ("in_" + std::to_string(j)).c_str());
		gl.LinkProgram(p);
		gl.GetProgramiv(p, GL_LINK_STATUS, &ok);
	}
	if (v)
		gl.DeleteShader(v);
	if (f)
		gl.DeleteShader(f);
	if (p && !ok) {
		char log[2048] = "";
		gl.GetProgramInfoLog(p, sizeof log, NULL, log);
		why = log;
		gl.DeleteProgram(p);
		p = 0;
	}
	if (p)
		gl.UseProgram(p);
	for (int j = 0; p && j < 16; j++) {
		const GLint at = gl.GetUniformLocation(p, ("tx" + std::to_string(j)).c_str());
		if (at >= 0)
			gl.Uniform1i(at, j);
	}
	return p;
}

// ---- the window
static GLuint plain_texture(int w, int h)
{
	GLuint t;
	gl.GenTextures(1, &t);
	gl.BindTexture(GL_TEXTURE_2D, t);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, NULL);
	return t;
}
static void words(GLuint t, int x, int y, int w, int h, const uint32_t *p)
{
	gl.BindTexture(GL_TEXTURE_2D, t);
	gl.TexSubImage2D(GL_TEXTURE_2D, 0, x, y, w, h, GL_BGRA, GL_UNSIGNED_INT_8_8_8_8_REV, p);
}
static bool window_ready()
{
	static const char vertex[] = "out vec2 at;\n"
		"void main() { vec2 p = vec2(float(gl_VertexID & 1), float(gl_VertexID >> 1)); at = vec2(p.x, 1.0 - p.y); gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); }\n";
	static const char fragment[] = "in vec2 at;\nout vec4 color;\nuniform sampler2D tx0, tx1, tx2;\n"
		"uniform vec4 size;\n"		// the guest's screen; its pointer's corner
		"uniform vec4 pointer;\n"	// the pointer's size; 1: with the curves; 1: smooth
		"vec3 over(vec2 p, vec3 c) {\n"	// this pixel of the pointer over that colour
		"	if (any(lessThan(p, vec2(0.0))) || any(greaterThanEqual(p, pointer.xy))) return c;\n"
		"	vec4 q = texelFetch(tx1, ivec2(p), 0);\n"
		"	return q == vec4(1.0, 1.0, 1.0, 0.0) ? 1.0 - c : mix(c, q.rgb, q.a);\n"
		"}\n"
		"void main() {\n"
		"	vec3 c = texture(tx0, min(at * size.xy, size.xy - 0.5) / vec2(textureSize(tx0, 0))).rgb;\n"	// its rows may be longer
		"	vec2 p = at * size.xy - size.zw;\n"
		"	if (pointer.w == 0.0) c = over(floor(p), c);\n"
		"	else {\n"	// between the pixels, as the picture under it
		"		p -= 0.5;\n"
		"		vec2 i = floor(p), f = p - i;\n"
		"		c = mix(mix(over(i, c), over(i + vec2(1.0, 0.0), c), f.x), mix(over(i + vec2(0.0, 1.0), c), over(i + 1.0, c), f.x), f.y);\n"
		"	}\n"
		"	if (pointer.z != 0.0) {\n"
		"		ivec3 i = ivec3(c * 255.0 + 0.5);\n"
		"		c = vec3(texelFetch(tx2, ivec2(i.r, 0), 0).r, texelFetch(tx2, ivec2(i.g, 0), 0).g, texelFetch(tx2, ivec2(i.b, 0), 0).b);\n"
		"	}\n"
		"	color = vec4(c, 1.0);\n"
		"}\n";
	std::string why;
	GLuint none;
	if (!(program = pp_gl_program(vertex, fragment, 0, why))) {
		fprintf(stderr, "card: %s\n", why.c_str());
		return false;
	}
	size_at = gl.GetUniformLocation(program, "size");
	pointer_at = gl.GetUniformLocation(program, "pointer");
	gl.GenVertexArrays(1, &none);
	gl.BindVertexArray(none);
	gl.ActiveTexture(GL_TEXTURE1);
	pointer = plain_texture(64, 64);
	gl.ActiveTexture(GL_TEXTURE2);
	curves = plain_texture(256, 1);
	gl.ActiveTexture(GL_TEXTURE0);
	SDL_GL_SetSwapInterval(0);
	return gl.GetError() == GL_NO_ERROR;
}
void pp_gl_rows(const uint32_t *p, int w, int h, int y, int n)
{
	static int is_w, is_h;
	gl.ActiveTexture(GL_TEXTURE0);
	if (w != is_w || h != is_h) {
		gl.DeleteTextures(1, &rows);
		rows = plain_texture(is_w = w, is_h = h);
	}
	words(rows, 0, y, w, n, p);
}
void pp_gl_pointer(const uint32_t *image, unsigned w, unsigned h)
{
	gl.ActiveTexture(GL_TEXTURE1);
	if (w && h)
		words(pointer, 0, 0, (int)w, (int)h, image);
	pointer_w = (float)w;
	pointer_h = (float)h;
}
void pp_gl_curves(const uint32_t *table)
{
	gl.ActiveTexture(GL_TEXTURE2);
	if (table)
		words(curves, 0, 0, 256, 1, table);
	curves_on = table != NULL;
}
void pp_gl_show(const SDL_Rect *where, int smooth, int w, int h, int pointer_shown, int x, int y, void *drawn)
{
	int high;
	const PtR2Frame *f = (const PtR2Frame *)drawn;
	const float a[4] = {(float)w, (float)h, (float)x, (float)y}, b[4] = {pointer_shown ? pointer_w : 0, pointer_h, curves_on, smooth ? 1.f : 0.f};
	SDL_GL_GetDrawableSize(view.window, NULL, &high);
	gl.Disable(GL_SCISSOR_TEST);
	gl.ClearColor(0, 0, 0, 1);
	gl.Clear(GL_COLOR_BUFFER_BIT);
	gl.Viewport(where->x, high - where->y - where->h, where->w, where->h);
	gl.ActiveTexture(GL_TEXTURE0);
	if (f && f->source->sync)
		gl.WaitSync((GLsync)f->source->sync, 0, GL_TIMEOUT_IGNORED);
	gl.BindTexture(GL_TEXTURE_2D, f ? f->source->name.id : rows);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, smooth ? GL_LINEAR : GL_NEAREST);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	gl.UseProgram(program);
	gl.Uniform4fv(size_at, 1, a);
	gl.Uniform4fv(pointer_at, 1, b);
	gl.DrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	SDL_GL_SwapWindow(view.window);
}

// ---- both
static void versions(const int v[2], int shared)
{
	SDL_GL_ResetAttributes();
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, v[0]);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, v[1]);
	if (v[1] == 3)
		SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
	SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, shared);
}
SDL_Window *pp_gl_open(const char *title, int w, int h, uint32_t flags)
{
	static const int tried[][2] = {{3, 3}, {3, 1}}; // the second: the Raspberry Pi 5
	for (auto &v : tried) {
		versions(v, 0);
		view.window = SDL_CreateWindow(title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w, h, flags | SDL_WINDOW_OPENGL);
		view.context = view.window ? SDL_GL_CreateContext(view.window) : NULL;
		if (view.context && names() && window_ready()) {
			versions(v, 1);
			card.window = SDL_CreateWindow("card", 0, 0, 16, 16, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
			card.context = card.window ? SDL_GL_CreateContext(card.window) : NULL;
			SDL_GL_MakeCurrent(view.window, view.context);
		}
		if (card.context)
			break;
		if (card.window)
			SDL_DestroyWindow(card.window);
		if (view.context)
			SDL_GL_DeleteContext(view.context);
		if (view.window)
			SDL_DestroyWindow(view.window);
		view = card = {};
	}
	SDL_GL_ResetAttributes();
	if (!card.context) {
		fprintf(stderr, "card: no OpenGL 3.1 here (%s): the processor draws\n", SDL_GetError());
		return NULL;
	}
	fprintf(stderr, "card: %s, OpenGL %s\n", gl.GetString(GL_RENDERER), gl.GetString(GL_VERSION));
	optics_frontend_set_executor(optics_metal_executor()); // upstream's name for its front end: here objc.py's
	return view.window;
}
void pp_gl_close(void)
{
	SDL_GL_DeleteContext(card.context);
	SDL_DestroyWindow(card.window);
	SDL_GL_DeleteContext(view.context);
}
MTLDevice_p MTLCreateSystemDefaultDevice(void) { return card.context ? &card : NULL; }
bool pp_gl_current(MTLDevice_p d)
{
	card_thread = SDL_ThreadID();
	return d && !SDL_GL_MakeCurrent(d->window, d->context);
}
// The settings window draws with a context of its own, and leaves this thread without any: every call would be lost without a word
void pp_gl_mine(void)
{
	if (SDL_GL_GetCurrentContext() != view.context)
		SDL_GL_MakeCurrent(view.window, view.context);
}
