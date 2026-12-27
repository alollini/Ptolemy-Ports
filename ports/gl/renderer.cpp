/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the card's drawing in OpenGL: what src/optics/renderer.mm does in Metal, call by call (renderer.h).
 *
 * OpenGL 3.3, or 3.1 with its extensions (the Raspberry Pi 5). The first row of a surface is the guest's first row: the vertex programs
 * turn y over (shader.cpp), so the triangles turn the other way round (draw). Textures keep the guest's bytes; the order of the
 * components is the texture's own swizzle. */
#include "render_owner.h"
#include "shader.h"
#include "../threads.h"
extern "C" {
#include "raw_vertex.h"
#include "foundation/internal_scale.h"
}
#include <climits>
#include <map>

static BOOL fail(NSError_p *e, const std::string &text, int code = 1)
{
	if (e)
		*e = std::make_shared<NSError>(text, code);
	return NO;
}
static bool trouble(NSError_p *e, const char *where) // what OpenGL refused, if something
{
	const GLenum x = gl.GetError();
	if (x == GL_NO_ERROR)
		return false;
	while (gl.GetError() != GL_NO_ERROR)
		;
	fail(e, pp_format("OpenGL error %x: %s", x, where));
	return true;
}

// ---- the owner's thread
static bool same_since; // nothing but drawings since the last drawing: OpenGL is as that one left it
void OpticsRenderOwner::serve()
{
	pp_thread("card");
	for (uint32_t n = 0;; n++) {
		if (!look([&] { return asked != n || ending; })) {
			std::unique_lock<std::mutex> g(nap);
			idle = 1;
			changed.wait(g, [&] { return asked != n || ending; });
			idle = 0;
		}
		if (asked == n)
			return;
		Job &j = jobs[n % ROOM];
		if (j.call) {
			j.call(j.with);
			same_since = false;
		} else {
			NSError_p why;
			if (!failed && !j.renderer->draw(j.program, j.target, j.vertex.data(), j.count, j.stride, j.index.data(), (uint32_t)j.index.size(),
				j.vc, j.fc, j.textures, j.raster, &why)) {
				std::lock_guard<std::mutex> g(nap);
				failure = why ? why->text : "drawing";
				failed = true;
			}
			j.renderer.reset(), j.program.reset(), j.target.reset(), j.textures.reset();
			if (j.vertex.capacity() > 1u << 20)
				std::vector<uint8_t>().swap(j.vertex); // a large one is not kept 256 times
			bytes -= j.charge;
		}
		served = n + 1;
		if (waiting) {
			std::lock_guard<std::mutex> g(nap);
			done.notify_all();
		}
	}
}
bool OpticsRenderOwner::draw(const PtR2Renderer_p &renderer, const PtR2Program_p &program, const PtR2Target_p &target, const void *vertices,
	uint32_t count, size_t stride, const uint32_t *indices, uint32_t indexCount, const float *vc, size_t vcBytes, const float *fc, size_t fcBytes,
	const NSMutableArray_p &textures, BOOL, const PtR2Raster &raster, NSError_p *e)
{
	const size_t vb = count * stride, charge = vb + indexCount * 4 + vcBytes + fcBytes;
	if (!stride || charge > byteLimit || vcBytes > sizeof Job::vc || fcBytes > sizeof Job::fc)
		return fail(e, "a drawing too large");
	std::lock_guard<std::mutex> g(asking);
	Job &j = place(charge);
	if (closing || failed) {
		error(e);
		return false;
	}
	j.call = NULL;
	j.renderer = renderer, j.program = program, j.target = target, j.textures = textures, j.raster = raster;
	j.vertex.assign((const uint8_t *)vertices, (const uint8_t *)vertices + vb);
	j.index.assign(indices, indices + indexCount);
	memcpy(j.vc, vc, vcBytes), memset((char *)j.vc + vcBytes, 0, sizeof j.vc - vcBytes);
	memcpy(j.fc, fc, fcBytes), memset((char *)j.fc + fcBytes, 0, sizeof j.fc - fcBytes);
	j.count = count, j.stride = stride, j.charge = charge;
	bytes += charge;
	give();
	return true;
}

// ---- OpenGL's objects: made by the owner's thread, given back by it, whoever lets go of them
static std::mutex dead_lock;
static std::vector<std::pair<pp_name::Kind, GLuint>> dead;
pp_name::~pp_name()
{
	if (!id)
		return;
	std::lock_guard<std::mutex> g(dead_lock);
	dead.push_back({kind, id});
}
static void bury()
{
	std::vector<std::pair<pp_name::Kind, GLuint>> all;
	{
		std::lock_guard<std::mutex> g(dead_lock);
		all.swap(dead);
	}
	for (auto &x : all)
		if (x.first == pp_name::TEXTURE)
			gl.DeleteTextures(1, &x.second);
		else if (x.first == pp_name::RENDERBUFFER)
			gl.DeleteRenderbuffers(1, &x.second);
		else if (x.first == pp_name::FRAMEBUFFER)
			gl.DeleteFramebuffers(1, &x.second);
		else
			gl.DeleteProgram(x.second);
}

struct Linked { // a program as OpenGL has it, with what it was last given
	pp_name name{pp_name::PROGRAM};
	GLint k, v, vte, ucp, alpha, fog_color, fog_term, stipple, border, key, lod, mode;
	std::vector<float> last_k, last_v, last_vte, last_alpha;
};
struct PtR2Program {
	PtR2Route route;
	PtR2ShaderIR us;
	PtR2ShaderInterface fi;
	std::string vertex;
	unsigned constants_v = 0, constants_k = 0, inputs = 0;
	std::shared_ptr<Linked> gl[2]; // without and with the alpha test
};
struct PtR2Renderer::Own {
	int samples = 0;
	GLuint vao = 0, none = 0, ring[2] = {}, scratch = 0;
	size_t size[2] = {}, at[2] = {};
	uint8_t *mapped[2] = {}; // for as long as they live, where OpenGL can
	std::map<std::string, std::shared_ptr<Linked>> linked;
	std::map<uint32_t, GLuint> samplers;
	std::shared_ptr<Linked> copy, yuv;
	std::map<uint32_t, std::vector<GLuint>> queries;
	std::vector<GLuint> free_queries;
	uint32_t query = 0;
	std::deque<GLsync> fences;
	std::vector<PtR2Texture_p> shots;
	PtR2Program_p layout; // whose attributes the vertex array has
	PtR2Raster last;      // the last drawing's; with same_since, those of its things that are still there
	const PtR2Program *last_program = NULL;
	const PtR2Target *last_target = NULL;
	std::vector<PtR2Texture_p> last_textures;
	std::mutex lock;
	std::deque<PtR2Completion> done;
	dispatch_block_t wake;
	uint64_t epoch = 1, sequence = 0, draws = 0, compiled = 0, compile_ns = 0;
	bool pending = false;

	std::shared_ptr<Linked> link(const std::string &vertex, const std::string &fragment, unsigned inputs, std::string &why);
	size_t upload(int which, const void *data, size_t n, size_t align);
	void end_query();
	bool depth_of(const PtR2Target_p &, bool wanted);
	void fill(const std::shared_ptr<Linked> &, const PtR2Texture_p &, GLuint frame, uint32_t x, uint32_t y, uint32_t w, uint32_t h, int a = 0, int b = 0);
	GLuint sampler(uint32_t code);
};

// ---- programs
std::shared_ptr<Linked> PtR2Renderer::Own::link(const std::string &vertex, const std::string &fragment, unsigned inputs, std::string &why)
{
	auto &known = linked[vertex + "\f" + fragment];
	if (known)
		return known;
	const uint64_t begin = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
	auto l = std::make_shared<Linked>();
	const GLuint p = l->name.id = pp_gl_program(vertex, fragment, inputs, why);
	if (!p)
		return nullptr;
	auto at = [&](const char *name) { return gl.GetUniformLocation(p, name); };
	l->k = at("pt_k");
	l->v = at("pt_v");
	l->vte = at("pt_vte");
	l->ucp = at("pt_ucp");
	l->alpha = at("pt_alpha");
	l->fog_color = at("pt_fog_color");
	l->fog_term = at("pt_fog_term");
	l->stipple = at("pt_stipple");
	l->border = at("pt_border");
	l->key = at("pt_key");
	l->lod = at("pt_lod");
	l->mode = at("pt_mode");
	compiled++;
	compile_ns += clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - begin;
	return known = l;
}
PtR2Program_p PtR2Renderer::preparePVS_vertexInterface_fragment_interface_route_error(const PtR2ShaderIR *pvs, const PtR2ShaderInterface *vi,
	const PtR2ShaderIR *us, const PtR2ShaderInterface *fi, PtR2Route r, NSError_p *e)
{
	std::string why;
	for (unsigned j = 0; j < vi->input_count; j++) {
		const unsigned n = j < 16 ? optics_raw_width(r.attribute[j].format, r.attribute[j].components) : UINT_MAX;
		if (n == UINT_MAX || r.attribute[j].offset + n > r.stride) {
			fail(e, "a vertex's form");
			return nullptr;
		}
	}
	auto p = std::make_shared<PtR2Program>();
	p->route = r;
	p->us = *us;
	p->fi = *fi;
	p->inputs = vi->input_count;
	pp_glsl v, f;
	if (!pp_glsl_vertex(pvs, vi, r, v, why) || !pp_glsl_fragment(us, fi, r, false, f, why)) {
		fail(e, why);
		return nullptr;
	}
	p->vertex = v.text;
	p->constants_v = v.constants;
	p->constants_k = f.constants;
	if (!(p->gl[0] = own->link(v.text, f.text, p->inputs, why))) {
		fail(e, why);
		return nullptr;
	}
	return p;
}

// ---- textures
static void swizzle(GLenum target, const int *select)
{
	static const GLint names[] = {GL_RED, GL_GREEN, GL_BLUE, GL_ALPHA, GL_ZERO, GL_ONE};
	for (int c = 0; c < 4; c++)
		gl.TexParameteri(target, GL_TEXTURE_SWIZZLE_R + c, names[select[c] < 0 ? c : select[c]]);
}
static PtR2Texture_p texture(GLenum kind, uint32_t w, uint32_t h, unsigned levels, const uint8_t *component)
{
	auto t = std::make_shared<PtR2Texture>();
	t->kind = kind;
	t->width = w;
	t->height = h;
	gl.GenTextures(1, &t->name.id);
	gl.ActiveTexture(GL_TEXTURE0);
	gl.BindTexture(kind, t->name);
	gl.TexParameteri(kind, GL_TEXTURE_MAX_LEVEL, (GLint)levels - 1);
	if (component) {
		bool plain = true;
		for (int c = 0; c < 4; c++)
			plain &= (t->select[c] = component[c]) == c;
		if (!plain)
			swizzle(kind, t->select);
	}
	return t;
}
static const struct { GLenum inside, format, type; } forms[] = {
	{GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE},
	{GL_RGB565, GL_RGB, GL_UNSIGNED_SHORT_5_6_5}, {GL_RGB565, GL_RGB, GL_UNSIGNED_SHORT_5_6_5},
	{GL_RGB5_A1, GL_BGRA, GL_UNSIGNED_SHORT_1_5_5_5_REV}, {GL_RGB5_A1, GL_BGRA, GL_UNSIGNED_SHORT_1_5_5_5_REV},
	{GL_RGBA4, GL_BGRA, GL_UNSIGNED_SHORT_4_4_4_4_REV}, {GL_RGBA4, GL_BGRA, GL_UNSIGNED_SHORT_4_4_4_4_REV},
	{GL_R8, GL_RED, GL_UNSIGNED_BYTE}, {GL_RG8, GL_RG, GL_UNSIGNED_BYTE},
	{GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE}, {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE}, {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE}, {GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE},
	{GL_COMPRESSED_RGBA_S3TC_DXT1_EXT, 0, 0}, {GL_COMPRESSED_RGBA_S3TC_DXT3_EXT, 0, 0}, {GL_COMPRESSED_RGBA_S3TC_DXT5_EXT, 0, 0},
};
/* One level of a texture that is bound: d slices (0: not a texture in depth) of h rows of w texels, the rows and the slices as far apart
 * as the guest has them. */
static void level(GLenum where, unsigned k, uint32_t w, uint32_t h, uint32_t d, OpticsPixelLayout l, const uint8_t *p, size_t row, size_t slice)
{
	const auto &f = forms[l.format];
	const size_t unit = optics_pixel_bytes(l), rows = OPTICS_PIXEL_UNITS(l.format, h), line = OPTICS_PIXEL_UNITS(l.format, w) * unit;
	std::vector<uint8_t> tight;
	if (row % unit || (l.format >= OPTICS_PIXEL_DXT1 && row != line) || (d > 1 && slice != row * rows)) {
		for (uint32_t z = 0; z < (d ? d : 1); z++)
			for (size_t y = 0; y < rows; y++)
				tight.insert(tight.end(), p + z * slice + y * row, p + z * slice + y * row + line);
		p = tight.data();
		row = line;
	}
	if (l.format >= OPTICS_PIXEL_DXT1) {
		gl.CompressedTexImage2D(where, (GLint)k, f.inside, (GLsizei)w, (GLsizei)h, 0, (GLsizei)(line * rows), p);
		return;
	}
	gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
	gl.PixelStorei(GL_UNPACK_ROW_LENGTH, (GLint)(row / unit));
	gl.PixelStorei(GL_UNPACK_SWAP_BYTES, l.format >= OPTICS_PIXEL_RGB565_LE && l.format <= OPTICS_PIXEL_ARGB4444_BE && !(l.format & 1));
	if (d)
		gl.TexImage3D(where, (GLint)k, (GLint)f.inside, (GLsizei)w, (GLsizei)h, (GLsizei)d, 0, f.format, f.type, p);
	else
		gl.TexImage2D(where, (GLint)k, (GLint)f.inside, (GLsizei)w, (GLsizei)h, 0, f.format, f.type, p);
	gl.PixelStorei(GL_UNPACK_ROW_LENGTH, 0);
	gl.PixelStorei(GL_UNPACK_SWAP_BYTES, 0);
}
PtR2Texture_p PtR2Renderer::textureWidth_height_bytes_rowBytes_layout_error(uint32_t w, uint32_t h, const void *bytes, size_t row, OpticsPixelLayout l, NSError_p *e)
{
	PtR2Levels one = {};
	one.levels = 1;
	one.row[0] = row;
	return textureWidth_height_faces_levels_bytes_length_layout_error(w, h, 1, &one, bytes, row * OPTICS_PIXEL_UNITS(l.format, h), l, e);
}
PtR2Texture_p PtR2Renderer::textureWidth_height_faces_levels_bytes_length_layout_error(uint32_t w, uint32_t h, unsigned faces, const PtR2Levels *lv,
	const void *bytes, size_t length, OpticsPixelLayout l, NSError_p *e)
{
	const size_t unit = optics_pixel_bytes(l);
	const bool yuv = l.format >= OPTICS_PIXEL_YUYV601_SIGNED && l.format < OPTICS_PIXEL_DXT1;
	bool good = unit && bytes && w && h && lv->levels && lv->levels <= 13 && (faces == 1 || faces == 6) && !(yuv && (w & 1 || faces == 6));
	for (unsigned k = 0; good && k < lv->levels; k++) {
		const size_t line = OPTICS_PIXEL_UNITS(l.format, std::max(1u, w >> k)) * unit, rows = OPTICS_PIXEL_UNITS(l.format, std::max(1u, h >> k));
		good = lv->row[k] >= line && lv->offset[k] + (faces - 1) * lv->face[k] + lv->row[k] * (rows - 1) + line <= length;
	}
	if (!good) {
		fail(e, "a texture's form");
		return nullptr;
	}
	const GLenum kind = faces == 6 ? GL_TEXTURE_CUBE_MAP : GL_TEXTURE_2D;
	const uint8_t *p = (const uint8_t *)bytes;
	auto t = texture(kind, w, h, lv->levels, l.component);
	for (unsigned k = 0; k < lv->levels; k++)
		for (unsigned f = 0; f < faces; f++)
			if (!yuv)
				level(faces == 6 ? GL_TEXTURE_CUBE_MAP_POSITIVE_X + f : kind, k, std::max(1u, w >> k), std::max(1u, h >> k), 0, l,
					p + lv->offset[k] + f * lv->face[k], lv->row[k], 0);
			else { // two points of a line in four bytes: a drawing makes the colours
				const uint32_t lw = std::max(2u, w >> k) & ~1u, lh = std::max(1u, h >> k);
				static const uint8_t plain[4] = {0, 1, 2, 3};
				auto raw = texture(GL_TEXTURE_2D, lw / 2, lh, 1, plain);
				level(GL_TEXTURE_2D, 0, lw / 2, lh, 0, {OPTICS_PIXEL_RGBA8, {0, 1, 2, 3}}, p + lv->offset[k], lv->row[k], 0);
				gl.BindTexture(GL_TEXTURE_2D, t->name);
				gl.TexImage2D(GL_TEXTURE_2D, (GLint)k, GL_RGBA8, (GLsizei)std::max(1u, w >> k), (GLsizei)lh, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
				gl.BindFramebuffer(GL_FRAMEBUFFER, own->scratch);
				gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->name, (GLint)k);
				own->fill(own->yuv, raw, own->scratch, 0, 0, lw, lh, (l.format - OPTICS_PIXEL_YUYV601_SIGNED) & 1, l.format >= OPTICS_PIXEL_YUYV601_UNSIGNED);
			}
	return trouble(e, "a texture") ? nullptr : t;
}
PtR2Texture_p PtR2Renderer::textureWidth_height_depth_levels_bytes_length_layout_error(uint32_t w, uint32_t h, uint32_t depth, const PtR2Levels *lv,
	const void *bytes, size_t length, OpticsPixelLayout l, NSError_p *e)
{
	const size_t unit = optics_pixel_bytes(l);
	bool good = unit && bytes && w && h && depth && lv->levels && lv->levels <= 12 && l.format < OPTICS_PIXEL_YUYV601_SIGNED;
	for (unsigned k = 0; good && k < lv->levels; k++) {
		const size_t line = std::max(1u, w >> k) * unit;
		good = lv->row[k] >= line && lv->offset[k] + (std::max(1u, depth >> k) - 1) * lv->face[k] + lv->row[k] * (std::max(1u, h >> k) - 1) + line <= length;
	}
	if (!good) {
		fail(e, "a texture's form");
		return nullptr;
	}
	auto t = texture(GL_TEXTURE_3D, w, h, lv->levels, l.component);
	for (unsigned k = 0; k < lv->levels; k++)
		level(GL_TEXTURE_3D, k, std::max(1u, w >> k), std::max(1u, h >> k), std::max(1u, depth >> k), l, (const uint8_t *)bytes + lv->offset[k], lv->row[k], lv->face[k]);
	return trouble(e, "a texture in depth") ? nullptr : t;
}
PtR2Texture_p PtR2Renderer::floatTextureWidth_height_levels_bytes_error(uint32_t w, uint32_t h, unsigned levels, const float *p, NSError_p *e)
{
	auto t = texture(GL_TEXTURE_2D, w, h, levels, NULL);
	for (unsigned k = 0; k < levels; k++) {
		const uint32_t lw = std::max(1u, w >> k), lh = std::max(1u, h >> k);
		gl.TexImage2D(GL_TEXTURE_2D, (GLint)k, GL_RGBA32F, (GLsizei)lw, (GLsizei)lh, 0, GL_RGBA, GL_FLOAT, p);
		p += (size_t)lw * lh * 4;
	}
	return trouble(e, "a texture of floats") ? nullptr : t;
}

// ---- surfaces
static void frame_check(NSError_p *e, bool &ok)
{
	const GLenum x = gl.CheckFramebufferStatus(GL_FRAMEBUFFER);
	if (x != GL_FRAMEBUFFER_COMPLETE)
		ok = fail(e, pp_format("a surface OpenGL refuses: %x", x));
}
static void open_masks() // what a clear and a blit would respect
{
	gl.Disable(GL_SCISSOR_TEST);
	gl.ColorMask(1, 1, 1, 1);
	gl.DepthMask(1);
	gl.StencilMask(~0u);
}
static void clear(unsigned mask, MTLClearColor c, double depth, uint8_t stencil)
{
	open_masks();
	gl.ClearColor((float)c.red, (float)c.green, (float)c.blue, (float)c.alpha);
	gl.ClearDepth(depth);
	gl.ClearStencil(stencil);
	gl.Clear((mask & 1 ? GL_COLOR_BUFFER_BIT : 0) | (mask & 2 ? GL_DEPTH_BUFFER_BIT : 0) | (mask & 4 ? GL_STENCIL_BUFFER_BIT : 0));
}
static PtR2Depth_p depth(uint32_t w, uint32_t h, unsigned samples)
{
	auto z = std::make_shared<PtR2Depth>();
	z->width = w;
	z->height = h;
	z->samples = samples;
	gl.GenFramebuffers(1, &z->frame.id);
	gl.BindFramebuffer(GL_FRAMEBUFFER, z->frame);
	if (samples > 1) {
		gl.GenRenderbuffers(1, &z->buffer.id);
		gl.BindRenderbuffer(GL_RENDERBUFFER, z->buffer);
		gl.RenderbufferStorageMultisample(GL_RENDERBUFFER, (GLsizei)samples, GL_DEPTH24_STENCIL8, (GLsizei)w, (GLsizei)h);
		gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, z->buffer);
	} else {
		gl.GenTextures(1, &z->name.id);
		gl.ActiveTexture(GL_TEXTURE0);
		gl.BindTexture(GL_TEXTURE_2D, z->name);
		gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 0);
		gl.TexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, (GLsizei)w, (GLsizei)h, 0, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, NULL);
		gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, z->name, 0);
	}
	gl.DrawBuffer(GL_NONE);
	clear(6, {}, 1, 0);
	return z;
}
PtR2Target_p PtR2Renderer::targetWidth_height_samples_error(uint32_t w, uint32_t h, PtR2MsaaInput input, NSError_p *e)
{
	auto t = std::make_shared<PtR2Target>();
	const unsigned asked = pt_r2_msaa_plan(input).count;
	t->width = w;
	t->height = h;
	t->samples = std::min(asked >= 4 ? 4u : asked >= 2 ? 2u : 1u, (unsigned)own->samples);
	gl.GenFramebuffers(1, &t->frame.id);
	if (t->samples > 1) {
		gl.GenRenderbuffers(1, &t->buffer.id);
		gl.BindRenderbuffer(GL_RENDERBUFFER, t->buffer);
		gl.RenderbufferStorageMultisample(GL_RENDERBUFFER, (GLsizei)t->samples, GL_RGBA8, (GLsizei)w, (GLsizei)h);
		gl.BindFramebuffer(GL_FRAMEBUFFER, t->frame);
		gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, t->buffer);
	} else {
		t->color = texture(GL_TEXTURE_2D, w, h, 1, NULL);
		gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
		gl.BindFramebuffer(GL_FRAMEBUFFER, t->frame);
		gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->color->name, 0);
	}
	bool ok = true;
	frame_check(e, ok);
	return !ok || trouble(e, "a surface") ? nullptr : t;
}
/* The depths a surface's drawing uses: the one it was given, else its own, made the first time it is wanted */
bool PtR2Renderer::Own::depth_of(const PtR2Target_p &t, bool wanted)
{
	PtR2Depth_p z = t->bound;
	if (!z && wanted && !t->own)
		t->own = ::depth(t->width, t->height, t->samples);
	if (!z)
		z = t->own;
	gl.BindFramebuffer(GL_FRAMEBUFFER, t->frame);
	if (z == t->attached)
		return true;
	if (z && z->samples > 1)
		gl.FramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, z->buffer);
	else
		gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_TEXTURE_2D, z ? z->name.id : 0, 0);
	t->attached = z;
	return true;
}
/* A rectangle of a surface from a texture's texels, one for one (copy), or through the program for video (a, b: its kind) */
void PtR2Renderer::Own::fill(const std::shared_ptr<Linked> &p, const PtR2Texture_p &from, GLuint frame, uint32_t x, uint32_t y, uint32_t w, uint32_t h, int a, int b)
{
	end_query();
	gl.BindFramebuffer(GL_FRAMEBUFFER, frame);
	gl.UseProgram(p->name);
	const float place[4] = {(float)x, (float)y, (float)a, (float)b};
	gl.Uniform4fv(p->alpha, 1, place);
	gl.ActiveTexture(GL_TEXTURE0);
	gl.BindTexture(GL_TEXTURE_2D, from->name);
	gl.BindSampler(0, 0);
	gl.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	open_masks();
	for (GLenum x : {GL_BLEND, GL_CULL_FACE, GL_DEPTH_TEST, GL_STENCIL_TEST, GL_COLOR_LOGIC_OP, GL_POLYGON_OFFSET_FILL})
		gl.Disable(x);
	for (int j = 0; j < 6; j++)
		gl.Disable(GL_CLIP_DISTANCE0 + j);
	gl.PolygonMode(GL_FRONT_AND_BACK, GL_FILL);
	gl.Viewport((GLint)x, (GLint)y, (GLsizei)w, (GLsizei)h);
	gl.BindVertexArray(none);
	gl.DrawArrays(GL_TRIANGLES, 0, 3);
	gl.BindVertexArray(vao);
	pending = true;
}
static void blit(GLuint from, uint32_t sx, uint32_t sy, uint32_t w, uint32_t h, GLuint to, uint32_t dx, uint32_t dy, GLbitfield what = GL_COLOR_BUFFER_BIT)
{
	open_masks();
	gl.BindFramebuffer(GL_READ_FRAMEBUFFER, from);
	gl.BindFramebuffer(GL_DRAW_FRAMEBUFFER, to);
	gl.BlitFramebuffer((GLint)sx, (GLint)sy, (GLint)(sx + w), (GLint)(sy + h), (GLint)dx, (GLint)dy, (GLint)(dx + w), (GLint)(dy + h), what, GL_NEAREST);
}
static bool inside(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const PtR2Target_p &t)
{
	return w && h && x <= t->width && w <= t->width - x && y <= t->height && h <= t->height - y;
}
BOOL PtR2Renderer::copyTexture_to_x_y_error(const PtR2Texture_p &s, const PtR2Target_p &d, uint32_t x, uint32_t y, NSError_p *e)
{
	if (!s || !d || d->samples != 1 || !inside(x, y, s->width, s->height, d))
		return fail(e, "a texture copied out of a surface");
	own->fill(own->copy, s, d->frame, x, y, s->width, s->height);
	return !trouble(e, "a texture's copy");
}
BOOL PtR2Renderer::load_from_error(const PtR2Target_p &t, const PtR2Texture_p &s, NSError_p *e)
{
	if (!copyTexture_to_x_y_error(s, t, 0, 0, e))
		return NO;
	return !t->own || t->bound || clearDepth_mask_depth_stencil_error(t->own, 6, 1, 0, e);
}
BOOL PtR2Renderer::resolve_control_x_y_width_height_to_x_y_error(const PtR2Target_p &s, uint32_t, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
	const PtR2Target_p &d, uint32_t tx, uint32_t ty, NSError_p *e)
{
	if (!s || !d || s == d || d->samples != 1 || !inside(x, y, w, h, s) || !inside(tx, ty, w, h, d))
		return fail(e, "a resolve out of a surface");
	own->end_query();
	blit(s->frame, x, y, w, h, d->frame, tx, ty);
	own->pending = true;
	return !trouble(e, "a resolve");
}
BOOL PtR2Renderer::copy_x_y_width_height_to_x_y_error(const PtR2Target_p &s, uint32_t sx, uint32_t sy, uint32_t w, uint32_t h, const PtR2Target_p &d,
	uint32_t dx, uint32_t dy, NSError_p *e)
{
	if (!s || !d || s->samples != 1 || d->samples != 1 || !inside(sx, sy, w, h, s) || !inside(dx, dy, w, h, d))
		return fail(e, "a copy out of a surface");
	own->end_query();
	own->pending = true;
	if (s != d)
		blit(s->frame, sx, sy, w, h, d->frame, dx, dy);
	else { // onto itself (a window that scrolls): by a texture between
		auto t = texture(GL_TEXTURE_2D, w, h, 1, NULL);
		gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
		gl.BindFramebuffer(GL_READ_FRAMEBUFFER, s->frame);
		gl.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLint)sx, (GLint)sy, (GLsizei)w, (GLsizei)h);
		own->fill(own->copy, t, d->frame, dx, dy, w, h);
	}
	return !trouble(e, "a copy");
}
PtR2Texture_p PtR2Renderer::view_component_error(const PtR2Target_p &t, const uint8_t *component, NSError_p *e)
{
	if (!t || t->samples != 1) {
		fail(e, "a view of a surface with several samples");
		return nullptr;
	}
	auto v = std::make_shared<PtR2Texture>();
	v->kind = GL_TEXTURE_2D;
	v->width = t->width;
	v->height = t->height;
	v->of = t;
	for (int c = 0; c < 4; c++)
		v->select[c] = component[c];
	return v;
}
PtR2Texture_p PtR2Renderer::copyView_width_height_component_error(const PtR2Target_p &t, uint32_t w, uint32_t h, const uint8_t *component, NSError_p *e)
{
	if (!t || !inside(0, 0, w, h, t)) {
		fail(e, "a view out of a surface");
		return nullptr;
	}
	own->end_query();
	GLuint from = t->frame;
	PtR2Target_p flat;
	if (t->samples > 1) {
		if (!(flat = targetWidth_height_samples_error(t->width, t->height, {}, e)))
			return nullptr;
		blit(from, 0, 0, w, h, flat->frame, 0, 0);
		from = flat->frame;
	}
	auto v = texture(GL_TEXTURE_2D, w, h, 1, component);
	gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
	gl.BindFramebuffer(GL_READ_FRAMEBUFFER, from);
	gl.CopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, (GLsizei)w, (GLsizei)h);
	own->pending = true;
	return trouble(e, "a view") ? nullptr : v;
}
/* A picture of the screen for the window, in a texture that no frame holds any more */
PtR2Texture_p PtR2Renderer::snapshot_resolveControl_error(const PtR2Target_p &t, uint32_t, NSError_p *e)
{
	PtR2Texture_p s;
	for (size_t i = own->shots.size(); i--;)
		if (own->shots[i].use_count() == 1) {
			if (own->shots[i]->width == t->width && own->shots[i]->height == t->height)
				s = own->shots[i];
			else
				own->shots.erase(own->shots.begin() + (long)i);
		}
	if (!s) {
		s = texture(GL_TEXTURE_2D, t->width, t->height, 1, NULL);
		gl.TexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)t->width, (GLsizei)t->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
		own->shots.push_back(s);
	}
	own->end_query();
	gl.BindFramebuffer(GL_FRAMEBUFFER, own->scratch);
	gl.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s->name, 0);
	blit(t->frame, 0, 0, t->width, t->height, own->scratch, 0, 0);
	if (s->sync)
		gl.DeleteSync(s->sync);
	s->sync = gl.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
	own->pending = true;
	return trouble(e, "a picture of the screen") ? nullptr : s;
}
PtR2Frame_p PtR2Renderer::frame_error(const PtR2Texture_p &t, NSError_p *) { return std::make_shared<PtR2Frame>(PtR2Frame{t}); }
BOOL PtR2Renderer::clear_mask_color_depth_stencil_error(const PtR2Target_p &t, uint8_t mask, MTLClearColor c, double depth, uint8_t stencil, NSError_p *e)
{
	own->end_query();
	own->depth_of(t, mask & 6);
	::clear(mask, c, depth, stencil);
	own->pending = true;
	return !trouble(e, "a clear");
}

// ---- depths
PtR2Depth_p PtR2Renderer::depthWidth_height_error(uint32_t w, uint32_t h, NSError_p *e)
{
	auto z = depth(w, h, 1);
	return trouble(e, "a depth") ? nullptr : z;
}
BOOL PtR2Renderer::target_depth_error(const PtR2Target_p &t, const PtR2Depth_p &z, NSError_p *e)
{
	if (z && (z->width != t->width || z->height != t->height || z->samples != t->samples))
		return fail(e, "a depth of another size");
	t->bound = z;
	return YES;
}
BOOL PtR2Renderer::clearDepth_mask_depth_stencil_error(const PtR2Depth_p &z, uint8_t mask, double depth, uint8_t stencil, NSError_p *e)
{
	own->end_query();
	gl.BindFramebuffer(GL_FRAMEBUFFER, z->frame);
	::clear(mask & 6, {}, depth, stencil);
	own->pending = true;
	return !trouble(e, "a depth's clear");
}
BOOL PtR2Renderer::copyDepth_to_error(const PtR2Depth_p &s, const PtR2Depth_p &d, NSError_p *e)
{
	if (!clearDepth_mask_depth_stencil_error(d, 6, 1, 0, e))
		return NO;
	blit(s->frame, 0, 0, s->width, s->height, d->frame, 0, 0, GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
	return !trouble(e, "a depth's copy");
}
BOOL PtR2Renderer::resolveDepth_into_error(const PtR2Target_p &t, const PtR2Depth_p &z, NSError_p *e)
{
	own->end_query();
	own->depth_of(t, true);
	blit(t->frame, 0, 0, t->width, t->height, z->frame, 0, 0, GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
	own->pending = true;
	return !trouble(e, "a depth's resolve");
}
BOOL PtR2Renderer::loadDepth_y_height_bytes_format_error(const PtR2Depth_p &z, uint32_t y, uint32_t h, const void *bytes, unsigned format, NSError_p *e)
{
	std::vector<uint32_t> word;
	if (format == 1) { // 16 bits: the nearest of 24
		const uint16_t *p = (const uint16_t *)bytes;
		word.resize((size_t)z->width * h);
		for (uint32_t &w : word) {
			w = (uint32_t)((*p++ * 16777215ull + 32767) / 65535) << 8;
		}
		bytes = word.data();
	}
	gl.ActiveTexture(GL_TEXTURE0);
	gl.BindTexture(GL_TEXTURE_2D, z->name);
	gl.PixelStorei(GL_UNPACK_ALIGNMENT, 1);
	gl.TexSubImage2D(GL_TEXTURE_2D, 0, 0, (GLint)y, (GLsizei)z->width, (GLsizei)h, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, bytes);
	own->pending = true;
	return !trouble(e, "a depth from memory");
}
PtR2Readback_p PtR2Renderer::readbackDepth_y_height_error(const PtR2Depth_p &z, uint32_t y, uint32_t h, NSError_p *e)
{
	own->end_query();
	auto r = std::make_shared<PtR2Readback>();
	r->width = z->width;
	r->height = h;
	r->bytes.resize((size_t)z->width * h * 4);
	gl.BindFramebuffer(GL_READ_FRAMEBUFFER, z->frame);
	gl.PixelStorei(GL_PACK_ALIGNMENT, 1);
	gl.ReadPixels(0, (GLint)y, (GLsizei)z->width, (GLsizei)h, GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, r->bytes.data());
	own->pending = true;
	return trouble(e, "a depth to memory") ? nullptr : r;
}
NSData_p PtR2Renderer::copyDepthReadback_format_error(const PtR2Readback_p &r, unsigned format, NSError_p *)
{
	auto d = std::make_shared<NSData>();
	if (format == 2)
		d->all = r->bytes;
	else {
		const uint32_t *p = (const uint32_t *)r->bytes.data();
		d->all.resize(r->bytes.size() / 2);
		for (size_t i = 0; i < d->all.size() / 2; i++)
			((uint16_t *)d->all.data())[i] = (uint16_t)(((p[i] >> 8) * 65535ull + 8388607) / 16777215);
	}
	return d;
}

// ---- back to the guest's memory
PtR2Readback_p PtR2Renderer::readback_y_height_resolveControl_error(const PtR2Target_p &t, uint32_t y, uint32_t h, uint32_t, NSError_p *e)
{
	own->end_query();
	GLuint from = t->frame;
	PtR2Target_p flat;
	if (t->samples > 1) {
		if (!(flat = targetWidth_height_samples_error(t->width, t->height, {}, e)))
			return nullptr;
		blit(from, 0, y, t->width, h, flat->frame, 0, y);
		from = flat->frame;
	}
	auto r = std::make_shared<PtR2Readback>();
	r->width = t->width;
	r->height = h;
	r->bytes.resize((size_t)t->width * h * 4);
	gl.BindFramebuffer(GL_READ_FRAMEBUFFER, from);
	gl.PixelStorei(GL_PACK_ALIGNMENT, 1);
	gl.ReadPixels(0, (GLint)y, (GLsizei)t->width, (GLsizei)h, GL_RGBA, GL_UNSIGNED_BYTE, r->bytes.data());
	own->pending = true;
	return trouble(e, "a surface to memory") ? nullptr : r;
}
NSData_p PtR2Renderer::copyReadback_error(const PtR2Readback_p &r, NSError_p *)
{
	auto d = std::make_shared<NSData>();
	d->all.swap(r->bytes);
	return d;
}

// ---- drawing
size_t PtR2Renderer::Own::upload(int which, const void *data, size_t n, size_t align)
{
	const GLenum target = which ? GL_ELEMENT_ARRAY_BUFFER : GL_ARRAY_BUFFER;
	size_t place = (at[which] + align - 1) / align * align;
	const bool full = place + n > size[which];
	if (full || !mapped[which])
		gl.BindBuffer(target, ring[which]);
	if (full) { // a new piece of memory; the driver keeps the old one until it is drawn
		size[which] = std::max(size[which], std::max(n, (size_t)(which ? 1 : 4) << 20));
		if (gl.BufferStorage) {
			const GLbitfield how = GL_MAP_WRITE_BIT | GL_MAP_PERSISTENT_BIT | GL_MAP_COHERENT_BIT;
			gl.DeleteBuffers(1, &ring[which]);
			gl.GenBuffers(1, &ring[which]);
			gl.BindBuffer(target, ring[which]);
			gl.BufferStorage(target, (GLsizeiptr)size[which], NULL, how);
			mapped[which] = (uint8_t *)gl.MapBufferRange(target, 0, (GLsizeiptr)size[which], how);
			layout.reset(); // the vertex array had the old one
		} else
			gl.BufferData(target, (GLsizeiptr)size[which], NULL, GL_STREAM_DRAW);
		place = 0;
	}
	at[which] = place + n;
	if (mapped[which]) {
		memcpy(mapped[which] + place, data, n);
		return place;
	}
	void *p = gl.MapBufferRange(target, (GLintptr)place, (GLsizeiptr)n, GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_RANGE_BIT | GL_MAP_UNSYNCHRONIZED_BIT);
	if (p)
		memcpy(p, data, n);
	gl.UnmapBuffer(target);
	return place;
}
GLuint PtR2Renderer::Own::sampler(uint32_t c)
{
	GLuint &s = samplers[c];
	if (s)
		return s;
	gl.GenSamplers(1, &s);
	static const GLint way[8] = {GL_CLAMP_TO_EDGE, GL_MIRROR_CLAMP_TO_EDGE_EXT, GL_REPEAT, GL_MIRRORED_REPEAT, GL_CLAMP_TO_BORDER, GL_CLAMP_TO_BORDER, GL_CLAMP_TO_EDGE, GL_CLAMP_TO_EDGE};
	const unsigned between = c >> 8 & 3, first = c >> 13 & 15;
	const bool small = c & 128;
	gl.SamplerParameteri(s, GL_TEXTURE_WRAP_S, way[c & 7]);
	gl.SamplerParameteri(s, GL_TEXTURE_WRAP_T, way[c >> 3 & 7]);
	gl.SamplerParameteri(s, GL_TEXTURE_WRAP_R, way[c >> 17 & 7]);
	gl.SamplerParameteri(s, GL_TEXTURE_MAG_FILTER, c & 64 ? GL_LINEAR : GL_NEAREST);
	gl.SamplerParameteri(s, GL_TEXTURE_MIN_FILTER, between == 2 ? (small ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_LINEAR)
		: between || first ? (small ? GL_LINEAR_MIPMAP_NEAREST : GL_NEAREST_MIPMAP_NEAREST) : small ? GL_LINEAR : GL_NEAREST);
	if (first)
		gl.SamplerParameterf(s, GL_TEXTURE_MIN_LOD, (float)first);
	if (!between && first)
		gl.SamplerParameterf(s, GL_TEXTURE_MAX_LOD, (float)first);
	if (c >> 10 & 7)
		gl.SamplerParameterf(s, GL_TEXTURE_MAX_ANISOTROPY_EXT, (float)(1u << (c >> 10 & 7)));
	gl.GetError(); // an extension the computer has not
	return s;
}
void PtR2Renderer::Own::end_query()
{
	if (query)
		gl.EndQuery(GL_SAMPLES_PASSED);
	query = 0;
}
static GLsizei changed(std::vector<float> &last, const float *now, size_t n) // given to a program only when it is new: how many fours
{
	size_t to = n;
	if (last.size() == n)
		while (to && !memcmp(&last[to - 4], &now[to - 4], 16))
			to -= 4;
	else
		last.resize(n);
	memcpy(last.data(), now, to * 4);
	return (GLsizei)(to / 4);
}
static void enable(GLenum what, bool on)
{
	if (on)
		gl.Enable(what);
	else
		gl.Disable(what);
}
/* All that OpenGL must know for a drawing, but its constants and its vertices */
BOOL PtR2Renderer::state(const PtR2Program_p &p, const PtR2Target_p &t, const NSMutableArray_p &textures, const PtR2Raster &r, Linked &l, bool deep, NSError_p *e)
{
	const PtR2Route &route = p->route;
	own->depth_of(t, deep || r.stencilEnable);
	gl.Viewport((GLint)r.x, (GLint)r.y, (GLsizei)r.width, (GLsizei)r.height);
	gl.Enable(GL_SCISSOR_TEST);
	gl.Scissor((GLint)r.scissorX, (GLint)r.scissorY, (GLsizei)r.scissorWidth, (GLsizei)r.scissorHeight);
	gl.ColorMask(route.colorMask & 1, route.colorMask >> 1 & 1, route.colorMask >> 2 & 1, route.colorMask >> 3 & 1);

	// how
	static const GLenum factor[16] = {GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_DST_COLOR,
		GL_ONE_MINUS_DST_COLOR, GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_SRC_ALPHA_SATURATE, GL_CONSTANT_COLOR, GL_ONE_MINUS_CONSTANT_COLOR,
		GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA, GL_ZERO};
	static const GLenum equation[8] = {GL_FUNC_ADD, GL_FUNC_SUBTRACT, GL_FUNC_REVERSE_SUBTRACT, GL_MIN, GL_MAX, GL_FUNC_ADD, GL_FUNC_ADD, GL_FUNC_ADD};
	const uint32_t b = route.blendState;
	enable(GL_BLEND, (b || route.blend) && !route.rop);
	if (b) {
		gl.BlendFuncSeparate(factor[b & 15], factor[b >> 4 & 15], factor[b >> 12 & 15], factor[b >> 16 & 15]);
		gl.BlendEquationSeparate(equation[b >> 8 & 7], equation[b >> 20 & 7]);
		gl.BlendColor(r.blendColor[0], r.blendColor[1], r.blendColor[2], r.blendColor[3]);
	} else if (route.blend) {
		const GLenum to = route.blend == 3 ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA;
		gl.BlendFuncSeparate(route.blend == 1 ? GL_SRC_ALPHA : GL_ONE, to, GL_ONE, to);
		gl.BlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
	}
	enable(GL_COLOR_LOGIC_OP, route.rop);
	if (route.rop) { // the card's table, bit (source, destination); OpenGL's sixteen names have the four bits the other way round
		const unsigned c = route.rop - 1u;
		gl.LogicOp(GL_CLEAR + ((c >> 3 & 1) | (c >> 1 & 2) | (c << 1 & 4) | (c << 3 & 8)));
	}
	enable(GL_DEPTH_TEST, deep);
	gl.DepthFunc(GL_NEVER + r.depthCompare);
	gl.DepthMask(r.depthWrite);
	enable(GL_STENCIL_TEST, r.stencilEnable);
	if (r.stencilEnable) {
		static const GLenum what[8] = {GL_KEEP, GL_ZERO, GL_REPLACE, GL_INCR, GL_DECR, GL_INVERT, GL_INCR_WRAP, GL_DECR_WRAP};
		for (int back = 0; back < 2; back++) {
			const PtR2StencilFace &f = back ? r.stencilBack : r.stencilFront;
			gl.StencilFuncSeparate(back ? GL_BACK : GL_FRONT, GL_NEVER + (f.compare & 7), r.stencilReference, r.stencilReadMask);
			gl.StencilOpSeparate(back ? GL_BACK : GL_FRONT, what[f.fail & 7], what[f.depthFail & 7], what[f.pass & 7]);
		}
		gl.StencilMask(r.stencilWriteMask);
	}
	enable(GL_CULL_FACE, r.cull);
	gl.CullFace(r.cull == 1 ? GL_FRONT : GL_BACK);
	gl.FrontFace(r.frontCCW ? GL_CW : GL_CCW); // y is turned over
	enable(GL_POLYGON_OFFSET_FILL, r.depthBias != 0 || r.depthSlope != 0);
	gl.PolygonOffset(r.depthSlope, r.depthBias);
	gl.PolygonMode(GL_FRONT_AND_BACK, r.fill ? GL_LINE : GL_FILL);
	for (int j = 0; j < 6; j++)
		enable(GL_CLIP_DISTANCE0 + j, route.clipPlanes >> j & 1);

	// its textures
	for (unsigned j = 0; j < 16; j++)
		if (p->us.textures >> j & 1) {
			PtR2Texture_p x = j < textures->all.size() ? textures->all[j] : nullptr;
			if (!x)
				return fail(e, "a texture that is missing");
			gl.ActiveTexture(GL_TEXTURE0 + j);
			gl.BindTexture(x->kind, x->of ? x->of->color->name : x->name);
			if (x->of && memcmp(x->of->select, x->select, sizeof x->select)) { // a surface seen as a texture has its components as the view says
				swizzle(GL_TEXTURE_2D, x->select);
				memcpy(x->of->select, x->select, sizeof x->select);
			}
			uint32_t c = r.sampler[j];
			if (route.textureFixed) { // a border: the shader's (shader.cpp), over the edge
				if (r.textureMode[j] & 3)
					c &= ~7u;
				if (r.textureMode[j] >> 2 & 3)
					c &= ~0x38u;
			}
			gl.BindSampler(j, own->sampler(c));
		}

	// its numbers
	gl.UseProgram(l.name);
	if (l.vte >= 0 && changed(l.last_vte, r.vertexEpilogue, 12))
		gl.Uniform4fv(l.vte, 3, r.vertexEpilogue);
	if (l.ucp >= 0)
		gl.Uniform4fv(l.ucp, 6, r.clipPlane[0]);
	const float alpha[4] = {(float)r.alphaCompare, r.alphaReference, 0, 0};
	if (l.alpha >= 0 && changed(l.last_alpha, alpha, 4))
		gl.Uniform4fv(l.alpha, 1, alpha);
	if (route.fog) {
		const float color[4] = {r.fog[0], r.fog[1], r.fog[2], 0}, term[4] = {r.fog[3], r.fog[4], 0, 0};
		gl.Uniform4fv(l.fog_color, 1, color);
		gl.Uniform4fv(l.fog_term, 1, term);
	}
	if (route.stipple)
		gl.Uniform1uiv(l.stipple, 32, r.stipple);
	if (route.textureFixed) {
		gl.Uniform4fv(l.border, 16, r.border[0]);
		gl.Uniform4fv(l.key, 16, r.chromaKey[0]);
		gl.Uniform1fv(l.lod, 16, r.lodBias);
		gl.Uniform1uiv(l.mode, 16, r.textureMode);
	}
	own->last = r, own->last_program = p.get(), own->last_target = t.get();
	if (p->us.textures)
		own->last_textures = textures->all;
	return YES;
}
BOOL PtR2Renderer::draw(const PtR2Program_p &p, const PtR2Target_p &t, const void *vertices, uint32_t count, size_t stride, const uint32_t *index,
	uint32_t n, const float *vc, const float *fc, const NSMutableArray_p &textures, const PtR2Raster &r, NSError_p *e)
{
	const PtR2Route &route = p->route;
	if (!count || !n || stride != route.stride || n % (r.lines ? 2 : 3) || !r.scissorWidth || !r.scissorHeight ||
		!inside(r.scissorX, r.scissorY, r.scissorWidth, r.scissorHeight, t) || (p->us.textures && !textures))
		return fail(e, "a drawing's form");
	uint32_t most = 0;
	for (uint32_t i = 0; i < n; i++)
		most = std::max(most, index[i]);
	if (most >= count)
		return fail(e, "an index past the vertices");
	auto &l = p->gl[r.alphaTest];
	std::string why;
	if (!l) {
		pp_glsl f;
		if (!pp_glsl_fragment(&p->us, &p->fi, route, true, f, why) || !(l = own->link(p->vertex, f.text, p->inputs, why)))
			return fail(e, why);
	}

	// where
	const bool deep = r.depthCompare != 7 || r.depthWrite;
	if (own->query != r.query)
		own->end_query();
	const bool same = same_since && own->last_program == p.get() && own->last_target == t.get() && !memcmp(&own->last, &r, sizeof r) &&
		(!p->us.textures || own->last_textures == textures->all); // a game's next triangles, most of the time
	same_since = false;
	if (!same && !state(p, t, textures, r, *l, deep, e))
		return NO;
	if (l->v >= 0)
		if (const GLsizei to = changed(l->last_v, vc, p->constants_v * 4))
			gl.Uniform4fv(l->v, to, vc);
	if (l->k >= 0)
		if (const GLsizei to = changed(l->last_k, fc, p->constants_k * 4))
			gl.Uniform4fv(l->k, to, fc);

	// its vertices
	const size_t first = own->upload(0, vertices, count * stride, stride), ib = own->upload(1, index, n * 4ull, 4);
	if (!own->layout || own->layout->inputs != p->inputs || own->layout->route.stride != route.stride ||
		memcmp(own->layout->route.attribute, route.attribute, sizeof route.attribute)) {
		gl.BindBuffer(GL_ARRAY_BUFFER, own->ring[0]);
		for (unsigned j = 0; j < 16; j++) {
			const PtR2Attribute a = route.attribute[j];
			if (j >= p->inputs || a.format == OPTICS_RAW_DEFAULT || !a.components) {
				gl.DisableVertexAttribArray(j);
				continue;
			}
			gl.EnableVertexAttribArray(j);
			const void *at = (const void *)(uintptr_t)a.offset;
			if (a.format == 0 || a.format == 2)
				gl.VertexAttribPointer(j, a.components, a.format ? GL_UNSIGNED_BYTE : GL_FLOAT, a.format == 2, (GLsizei)stride, at);
			else
				gl.VertexAttribIPointer(j, (GLint)optics_raw_width(a.format, a.components) / 4, GL_UNSIGNED_INT, (GLsizei)stride, at);
		}
		own->layout = p;
	}
	if (r.query && own->query != r.query) {
		GLuint q;
		if (own->free_queries.empty())
			gl.GenQueries(1, &q);
		else {
			q = own->free_queries.back();
			own->free_queries.pop_back();
		}
		if (own->queries.size() >= 4096)
			own->queries.clear(); // never asked for
		own->queries[own->query = r.query].push_back(q);
		gl.BeginQuery(GL_SAMPLES_PASSED, q);
	}
	gl.DrawElementsBaseVertex(r.lines ? GL_LINES : GL_TRIANGLES, (GLsizei)n, GL_UNSIGNED_INT, (const void *)ib, (GLint)(first / stride));
	own->pending = true;
	own->draws++;
	same_since = true;
	return YES; // what OpenGL thinks of it: asked once for all of a batch (commit)
}
uint64_t PtR2Renderer::queryCount(uint32_t query)
{
	uint64_t n = 0;
	own->end_query();
	auto i = own->queries.find(query);
	if (i == own->queries.end())
		return 0;
	for (GLuint q : i->second) {
		GLuint x = 0;
		gl.GetQueryObjectuiv(q, GL_QUERY_RESULT, &x);
		n += x;
		own->free_queries.push_back(q);
	}
	own->queries.erase(i);
	return n;
}

// ---- batches
PtR2Ticket PtR2Renderer::commit(NSError_p *e)
{
	bury();
	if (!own->pending)
		return {own->epoch, 0};
	own->end_query();
	own->pending = false;
	own->fences.push_back(gl.FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0));
	gl.Flush();
	/* The guest is told at once that its batch is done: but not a hundred frames ahead of the card. The wait has no limit on purpose. One with
	 * a limit is, in Mesa for Linux's driver "radeon", a question asked every 10 us; and Linux 6.12.60 to 7.1.9 answers it from memory, "not
	 * done", until something else makes the driver look at the card: 4 pictures a second on a Mac Pro 2013, 12 while the mouse moved. */
	while (own->fences.size() > 6) {
		while (gl.ClientWaitSync(own->fences.front(), 0, GL_TIMEOUT_IGNORED) == GL_TIMEOUT_EXPIRED)
			;
		gl.DeleteSync(own->fences.front());
		own->fences.pop_front();
	}
	const PtR2Ticket t = {own->epoch, ++own->sequence};
	const bool ok = !trouble(e, "a batch");
	{
		std::lock_guard<std::mutex> g(own->lock);
		own->done.push_back({t, ok});
	}
	if (own->wake)
		own->wake();
	return t;
}
BOOL PtR2Renderer::poll(PtR2Completion *c)
{
	std::lock_guard<std::mutex> g(own->lock);
	if (own->done.empty())
		return NO;
	*c = own->done.front();
	own->done.pop_front();
	return YES;
}
BOOL PtR2Renderer::setCompletionWake_error(dispatch_block_t wake, NSError_p *)
{
	own->wake = wake;
	return YES;
}
BOOL PtR2Renderer::reset(NSError_p *)
{
	own->end_query();
	own->epoch++;
	own->queries.clear();
	return YES;
}
void PtR2Renderer::close()
{
	if (!own)
		return;
	own->end_query();
	for (GLsync s : own->fences)
		gl.DeleteSync(s);
	for (auto &s : own->shots)
		gl.DeleteSync(s->sync);
	own.reset();
	gl.Finish();
	bury();
}
NSDictionary_p PtR2Renderer::diagnostics()
{
	auto d = std::make_shared<NSDictionary>();
	(*d)["draws"] = {(double)own->draws};
	(*d)["commits"] = {(double)own->sequence};
	(*d)["compiledPipelines"] = {(double)own->compiled};
	(*d)["compileNS"] = {(double)own->compile_ns};
	return d;
}
void optics_status_renderer(OpticsStatus *s, const PtR2Renderer_p &r)
{
	if (!r)
		return;
	const NSDictionary_p d = r->diagnostics();
	s->features |= OPTICS_ENGINE | OPTICS_DIRECT_SHADER;
	s->state = s->state == OPTICS_FAILED ? OPTICS_FAILED : OPTICS_READY;
	static const struct { const char *name; int at; } all[] = {{"draws", OPTICS_DRAWS}, {"commits", OPTICS_BATCHES}, {"compileNS", OPTICS_COMPILE_NS}};
	for (auto &x : all) {
		s->metric[x.at] = (uint64_t)d->at(x.name).value;
		s->known |= 1ull << x.at;
	}
}

// ---- the beginning
PtR2Limits pt_r2_default_limits(MTLDevice_p) { return {6, 4096, 512u << 20, 64u << 20}; }
PtR2Renderer_p PtR2Renderer::initWithDevice_limits_ownerQueue_error(MTLDevice_p device, PtR2Limits, int, NSError_p *e)
{
	if (!pp_gl_current(device)) {
		fail(e, "no OpenGL for this thread");
		return nullptr;
	}
	own = std::make_shared<Own>();
	gl.GetIntegerv(GL_MAX_SAMPLES, &own->samples);
	gl.GenVertexArrays(1, &own->vao);
	gl.GenVertexArrays(1, &own->none);
	gl.BindVertexArray(own->vao);
	gl.GenBuffers(2, own->ring);
	gl.GenFramebuffers(1, &own->scratch);
	gl.ProvokingVertex(GL_FIRST_VERTEX_CONVENTION);
	static const char whole[] = "void main() { gl_Position = vec4(float(gl_VertexID & 1) * 4.0 - 1.0, float(gl_VertexID & 2) * 2.0 - 1.0, 0.0, 1.0); }\n";
	static const char copy[] = "uniform sampler2D tx0;\nuniform vec4 pt_alpha;\nout vec4 pt_color;\n"
		"void main() { pt_color = texelFetch(tx0, ivec2(gl_FragCoord.xy) - ivec2(pt_alpha.xy), 0); }\n";
	static const char yuv[] = "uniform sampler2D tx0;\nuniform vec4 pt_alpha;\nout vec4 pt_color;\n" // z: U Y V Y, not Y U Y V; w: the colours from 128
		"void main() {\n"
		"	ivec2 p = ivec2(gl_FragCoord.xy);\n"
		"	vec4 q = floor(texelFetch(tx0, ivec2(p.x >> 1, p.y), 0) * 255.0 + 0.5);\n"
		"	if (pt_alpha.z != 0.0) q = q.yxwz;\n"
		"	vec2 c = pt_alpha.w != 0.0 ? q.yw - 128.0 : q.yw - step(128.0, q.yw) * 256.0;\n"
		"	float y = 1.1643835616 * (((p.x & 1) == 0 ? q.x : q.z) - 16.0);\n"
		"	pt_color = vec4(vec3(y + 1.5960267857 * c.y, y - 0.3917622901 * c.x - 0.8129676472 * c.y, y + 2.0172321429 * c.x) / 255.0, 1.0);\n"
		"}\n";
	std::string why;
	if (!(own->copy = own->link(whole, copy, 0, why)) || !(own->yuv = own->link(whole, yuv, 0, why)) || trouble(e, "the beginning")) {
		if (!why.empty())
			fail(e, why);
		own.reset();
		return nullptr;
	}
	return shared_from_this();
}
