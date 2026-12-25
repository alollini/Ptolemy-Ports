/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the card's programs in GLSL (gl/shader.cpp) against upstream's interpreter of them (shader_eval.c): random programs of the
 * pixel shader and of the vertex shader, each run once on OpenGL, the numbers it gives compared. gl-test [how many] [first seed]
 * With gl/test.cpp, which opens OpenGL. */
#include "gl/gl.h"
#include "gl/shader.h"
#include <math.h>

static uint64_t seed;
static uint32_t rnd(uint32_t n) // 0 to n - 1
{
	seed = seed * 6364136223846793005u + 1442695040888963407u;
	return (uint32_t)((seed >> 33) % n);
}
static float number()
{
	static const float often[] = {0, 1, -1, 0.5f, 2, -0.25f, 3.75f, 0.125f};
	return rnd(3) ? (float)((int)rnd(4001) - 2000) / 700.0f : often[rnd(8)];
}
/* A pixel program of n operations on four inputs and the constants, its colour in output 0 */
static std::vector<uint32_t> pixels(unsigned n)
{
	std::vector<uint32_t> w = {0, 8, (n - 1) << 6, 0, 0, 0, (n - 1) << 6, 0};
	std::vector<uint32_t> part[4];
	for (unsigned k = 0; k < n; k++) {
		const bool last = k + 1 == n;
		uint32_t ra = 0, aa = 0, ri = 0, ai = 0;
		static const uint8_t color[] = {0, 1, 2, 3, 4, 5, 7, 8, 9, 10}, alpha[] = {0, 1, 2, 3, 5, 6, 7, 8, 9, 10, 11};
		for (int j = 0; j < 3; j++) {
			ra |= (rnd(3) ? rnd(6) : 32 + rnd(8)) << (6 * j);
			aa |= (rnd(3) ? rnd(6) : 32 + rnd(8)) << (6 * j);
			ri |= (rnd(32) | rnd(4) << 5) << (7 * j);
			ai |= (rnd(19) | rnd(4) << 5) << (7 * j);
		}
		ra |= rnd(6) << 18 | (last ? 7u << 26 : (1 + rnd(7)) << 23);
		aa |= rnd(6) << 18 | (last ? 1u << 24 : rnd(2) << 23);
		ri |= rnd(4) << 21 | (uint32_t)color[rnd(sizeof color)] << 23 | (rnd(2) ? 0 : rnd(7)) << 27 | (uint32_t)!rnd(4) << 30;
		ai |= rnd(4) << 21 | (uint32_t)alpha[rnd(sizeof alpha)] << 23 | (rnd(2) ? 0 : rnd(7)) << 27 | (uint32_t)!rnd(4) << 30;
		part[0].push_back(ra), part[1].push_back(aa), part[2].push_back(ri), part[3].push_back(ai);
	}
	for (auto &p : part)
		w.insert(w.end(), p.begin(), p.end());
	return w;
}
/* A vertex program of n operations on four inputs and the constants, then its outputs 0 to 4 */
static std::vector<uint32_t> vertices(unsigned n)
{
	std::vector<uint32_t> w = {(n + 4) << 20, 0};
	auto source = [] {
		const uint32_t bank = rnd(4), i = bank == 1 ? rnd(4) : bank == 2 ? rnd(16) : bank == 3 ? rnd(4) : rnd(6);
		uint32_t x = bank | (uint32_t)!rnd(6) << 3 | i << 5 | rnd(16) << 25;
		if (bank == 2 && !rnd(4))
			x |= 1u << 4 | rnd(4) << 29;
		for (int k = 0; k < 4; k++)
			x |= (rnd(5) ? rnd(4) : 4 + rnd(2)) << (13 + 3 * k);
		return x;
	};
	for (unsigned k = 0; k < n + 5; k++) {
		if (k >= n) { // output = a temporary + 0
			w.insert(w.end(), {3u | 2u << 8 | (k - n) << 13 | 15u << 20, 0u | (k - n) << 5 | 0u << 13 | 1u << 16 | 2u << 19 | 3u << 22,
				2u | 0u << 5 | 4u << 13 | 4u << 16 | 4u << 19 | 4u << 22, 0u});
			continue;
		}
		static const uint8_t plain[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, math[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 15, 16, 17, 18, 19, 20};
		const uint32_t kind = rnd(8);
		uint32_t d = rnd(6) << 13 | (1 + rnd(15)) << 20;
		if (!kind) // the address register
			d = (13 + rnd(2)) | 1u << 8 | (1 + rnd(15)) << 20;
		else if (kind < 4)
			d |= math[rnd(sizeof math)] | 64u | (rnd(4) ? 0 : 4u << 8) | (uint32_t)!rnd(5) << 25;
		else
			d |= plain[rnd(sizeof plain)] | (rnd(4) ? 0 : 4u << 8) | (uint32_t)!rnd(5) << 24;
		if ((d >> 8 & 15) == 4)
			d = (d & ~(127u << 13)) | rnd(4) << 13;
		w.insert(w.end(), {d, source(), source(), source()});
	}
	return w;
}
static bool near(float a, float b)
{
	if (isnan(b)) // no picture depends on it
		return true;
	if (!(fabsf(b) < 3e3f)) // the two run away together, or nearly
		return !(fabsf(a) < 2e3f);
	return fabsf(a - b) <= 3e-3f * fmaxf(1, fabsf(b));
}
int main(int argc, char **argv)
{
	const int many = argc > 1 ? atoi(argv[1]) : 300;
	const uint64_t from = argc > 2 ? strtoull(argv[2], NULL, 0) : 1;
	GLuint vao, buffer, color, frame;
	gl.GenVertexArrays(1, &vao);
	gl.BindVertexArray(vao);
	gl.GenBuffers(1, &buffer);
	gl.BindBuffer(GL_ARRAY_BUFFER, buffer);
	gl.GenTextures(1, &color);
	gl.BindTexture(GL_TEXTURE_2D, color);
	gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 4, 1, 0, GL_RGBA, GL_FLOAT, NULL);
	gl.GenFramebuffers(1, &frame);
	gl.BindFramebuffer(GL_FRAMEBUFFER, frame);
	gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
	gl.Viewport(0, 0, 4, 1);
	int bad[2] = {}, run[2] = {};
	const char *const one = getenv("ONE");
	for (int i = one ? atoi(one) : 0; i < (one ? atoi(one) + 1 : many * 2); i++) {
		seed = from * 1000003u + (uint64_t)i * 7919u;
		const bool vertex = i & 1;
		const std::vector<uint32_t> w = vertex ? vertices(1 + rnd(8)) : pixels(1 + rnd(8));
		static PtR2ShaderIR ir;
		static PtR2ShaderIO io;
		PtR2ShaderError error;
		PtR2ShaderInterface face = {};
		face.abi = PT_R2_SHADER_ABI;
		face.input_count = 4;
		face.output_count = vertex ? 5 : 4;
		face.constant_count = vertex ? 256 : 32;
		if (pt_r2_shader_decode(vertex ? PT_R2_SHADER_PVS : PT_R2_SHADER_US, PT_R2_SHADER_FP32_FTZ0, w.data(), w.size(), 0, &ir, &error)) {
			printf("%d: a program that is none: %s\n", i, error.reason);
			return 1;
		}
		memset(&io, 0, sizeof io);
		for (auto &x : io.input)
			for (float &y : x)
				y = number();
		for (auto &x : io.constant)
			for (float &y : x)
				y = number();
		if (pt_r2_shader_run(&ir, &face, &io, NULL, NULL, &error)) {
			printf("%d: not run: %s\n", i, error.reason);
			return 1;
		}
		PtR2Route r = {};
		pp_glsl made;
		std::string why, other;
		GLuint p;
		r.varyingCount = 4;
		if (vertex) {
			r.flat = 15;
			r.stride = 64;
			for (uint8_t j = 0; j < 4; j++) {
				r.pvsOutput[j] = (uint8_t)(j + 1);
				r.attribute[j] = {(uint16_t)(16 * j), 4, 0};
			}
			if (!pp_glsl_vertex(&ir, &face, r, made, why))
				return printf("%d: %s\n", i, why.c_str());
			const char place[] = "gl_Position = vec4(p.x, -p.y, 2.0 * p.z - p.w, p.w);";
			made.text.replace(made.text.find(place), strlen(place), "gl_Position = vec4(float(gl_VertexID & 1) * 4.0 - 1.0, float(gl_VertexID & 2) * 2.0 - 1.0, 0.0, 1.0);");
			p = pp_gl_program(made.text, "flat in vec4 v0, v1, v2, v3;\nout vec4 c;\n"
				"void main() { int x = int(gl_FragCoord.x); c = x == 0 ? v0 : x == 1 ? v1 : x == 2 ? v2 : v3; }\n", 4, why);
		} else {
			for (uint8_t j = 0; j < 4; j++)
				r.usInput[j] = j;
			if (!pp_glsl_fragment(&ir, &face, r, false, made, why))
				return printf("%d: %s\n", i, why.c_str());
			for (int j = 0; j < 4; j++)
				other += pp_format("in vec4 in_%d;\nout vec4 v%d;\n", j, j);
			p = pp_gl_program(other + "void main() { v0 = in_0; v1 = in_1; v2 = in_2; v3 = in_3;\n"
				"	gl_Position = vec4(float(gl_VertexID & 1) * 4.0 - 1.0, float(gl_VertexID & 2) * 2.0 - 1.0, 0.0, 1.0); }\n", made.text, 4, why);
		}
		if (!p) {
			printf("%d: %s\n%s", i, why.c_str(), made.text.c_str());
			return 1;
		}
		float in[3][4][4], got[4][4];
		for (auto &v : in)
			memcpy(v, io.input, sizeof v);
		gl.BufferData(GL_ARRAY_BUFFER, sizeof in, in, GL_STREAM_DRAW);
		for (GLuint j = 0; j < 4; j++) {
			gl.EnableVertexAttribArray(j);
			gl.VertexAttribPointer(j, 4, GL_FLOAT, 0, 64, (void *)(uintptr_t)(16 * j));
		}
		const GLint k = gl.GetUniformLocation(p, vertex ? "pt_v" : "pt_k");
		if (k >= 0)
			gl.Uniform4fv(k, (GLsizei)made.constants, io.constant[0]);
		gl.DrawArrays(GL_TRIANGLES, 0, 3);
		gl.ReadPixels(0, 0, 4, 1, GL_RGBA, GL_FLOAT, got);
		gl.DeleteProgram(p);
		bool ok = gl.GetError() == GL_NO_ERROR;
		for (int o = 0; o < (vertex ? 4 : 1); o++)
			for (int c = 0; c < 4; c++)
				if (!near(got[o][c], io.output[vertex ? o + 1 : 0][c])) {
					if (ok && bad[vertex] < 4)
						printf("%s program %d: output %d.%c is %g, not %g\n", vertex ? "vertex" : "pixel", i, o, "xyzw"[c], got[o][c], io.output[vertex ? o + 1 : 0][c]);
					ok = false;
				}
		if (!ok && getenv("PP_GL_TEXT"))
			puts(made.text.c_str());
		bad[vertex] += !ok;
		run[vertex]++;
	}
	printf("gl-test: %d pixel programs, %d otherwise; %d vertex programs, %d otherwise\n", run[0], bad[0], run[1], bad[1]);
	return bad[0] + bad[1] > many / 50;
}
