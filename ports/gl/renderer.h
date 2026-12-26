/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: upstream's renderer (src/optics/renderer.h, where each call is described) in OpenGL 3.3. The structures are
 * upstream's own, taken from there at each build (structs.h, objc.py).
 *
 * Every call that asks OpenGL for something is made by the owner's thread. OpenGL keeps by itself what a drawing still needs, and
 * copies what it is given: so for the guest a batch is done as soon as it is asked for (commit), and a readback is there at once. */
#pragma once
#include "foundation.h"
extern "C" {
#include "foundation/shader_ir.h"
#include "foundation/msaa.h"
#include "pixel.h"
#include "diagnostics.h"
}
#include "gl.h"
#include "structs.h"
struct PtR2Program;
struct PtR2Target;
struct PtR2Texture;
struct PtR2Readback;
struct PtR2Frame;
struct PtR2Depth;
struct PtR2Renderer;
typedef std::shared_ptr<PtR2Program> PtR2Program_p;
typedef std::shared_ptr<PtR2Target> PtR2Target_p;
typedef std::shared_ptr<PtR2Texture> PtR2Texture_p;
typedef std::shared_ptr<PtR2Readback> PtR2Readback_p;
typedef std::shared_ptr<PtR2Frame> PtR2Frame_p;
typedef std::shared_ptr<PtR2Depth> PtR2Depth_p;
typedef std::shared_ptr<PtR2Renderer> PtR2Renderer_p;

struct pp_name { // an OpenGL object, given back by the thread that may
	enum Kind { TEXTURE, RENDERBUFFER, FRAMEBUFFER, PROGRAM } kind;
	unsigned id = 0;
	explicit pp_name(Kind k) : kind(k) {}
	pp_name(const pp_name &) = delete;
	~pp_name();
	operator unsigned() const { return id; }
};
struct PtR2Texture {
	pp_name name{pp_name::TEXTURE};
	unsigned kind = 0, width = 0, height = 0;
	int select[4] = {-1, -1, -1, -1}; // what each component is, as OpenGL's texture swizzle; -1: as it is
	PtR2Target_p of;		// view: of this target's colour
	GLsync sync = NULL;		// a picture for the window: when it is ready
};
struct PtR2Depth {
	uint32_t width, height;
	unsigned samples;
	pp_name name{pp_name::TEXTURE}, buffer{pp_name::RENDERBUFFER}, frame{pp_name::FRAMEBUFFER};
};
struct PtR2Target {
	uint32_t width, height, samples = 1;
	unsigned scale = 2;		// PT_R2_SCALE_ONE
	PtR2Texture_p color;	// samples > 1: buffer
	pp_name buffer{pp_name::RENDERBUFFER}, frame{pp_name::FRAMEBUFFER};
	PtR2Depth_p own, bound, attached;
	int select[4] = {-2, 0, 0, 0}; // the texture's swizzle at this moment
};
struct PtR2Readback { std::vector<uint8_t> bytes; uint32_t width, height; };
struct PtR2Frame { PtR2Texture_p source; }; // context.cpp shows it
struct NSNull { static PtR2Texture_p null() { return nullptr; } };
struct NSMutableArray {
	std::vector<PtR2Texture_p> all;
	static std::shared_ptr<NSMutableArray> arrayWithCapacity(unsigned) { return std::make_shared<NSMutableArray>(); }
	void addObject(const PtR2Texture_p &t) { all.push_back(t); }
	void fill()				// a unit without a texture gets the first one there is
	{
		PtR2Texture_p first;
		for (auto &t : all)
			first = first ? first : t;
		for (auto &t : all)
			t = t ? t : first;
	}
};
typedef std::shared_ptr<NSMutableArray> NSMutableArray_p;

struct PtR2Renderer : std::enable_shared_from_this<PtR2Renderer> {
	OpticsGPUCaps gpuCaps{true, true};	// upstream's ways for a card with its own memory are not needed here
	static PtR2Renderer_p alloc() { return std::make_shared<PtR2Renderer>(); }
	PtR2Renderer_p initWithDevice_limits_ownerQueue_error(MTLDevice_p, PtR2Limits, int, NSError_p *e);
	void adoptOwner() {}
	PtR2Program_p preparePVS_vertexInterface_fragment_interface_route_error(const PtR2ShaderIR *pvs, const PtR2ShaderInterface *vi,
		const PtR2ShaderIR *us, const PtR2ShaderInterface *fi, PtR2Route route, NSError_p *e);
	BOOL startLibrariesForPVS_vertexInterface_fragment_interface_route_wake(const PtR2ShaderIR *, const PtR2ShaderInterface *,
		const PtR2ShaderIR *, const PtR2ShaderInterface *, PtR2Route, dispatch_block_t) { return NO; }
	unsigned librariesCompiling() { return 0; }
	void waitForLibraries() {}
	BOOL waitForLibrariesNS(uint64_t) { return YES; }
	PtR2Target_p targetWidth_height_samples_error(uint32_t w, uint32_t h, PtR2MsaaInput samples, NSError_p *e);
	PtR2Texture_p textureWidth_height_bytes_rowBytes_layout_error(uint32_t w, uint32_t h, const void *bytes, size_t row, OpticsPixelLayout, NSError_p *e);
	PtR2Texture_p textureWidth_height_faces_levels_bytes_length_layout_error(uint32_t w, uint32_t h, unsigned faces, const PtR2Levels *,
		const void *bytes, size_t length, OpticsPixelLayout, NSError_p *e);
	PtR2Texture_p textureWidth_height_depth_levels_bytes_length_layout_error(uint32_t w, uint32_t h, uint32_t depth, const PtR2Levels *,
		const void *bytes, size_t length, OpticsPixelLayout, NSError_p *e);
	PtR2Texture_p floatTextureWidth_height_levels_bytes_error(uint32_t w, uint32_t h, unsigned levels, const float *, NSError_p *e);
	BOOL copyTexture_to_x_y_error(const PtR2Texture_p &, const PtR2Target_p &, uint32_t x, uint32_t y, NSError_p *e);
	BOOL resolve_control_x_y_width_height_to_x_y_error(const PtR2Target_p &, uint32_t control, uint32_t x, uint32_t y, uint32_t w, uint32_t h,
		const PtR2Target_p &, uint32_t tx, uint32_t ty, NSError_p *e);
	BOOL load_from_error(const PtR2Target_p &, const PtR2Texture_p &, NSError_p *e);
	PtR2Texture_p view_component_error(const PtR2Target_p &, const uint8_t *component, NSError_p *e);
	PtR2Texture_p copyView_width_height_component_error(const PtR2Target_p &, uint32_t w, uint32_t h, const uint8_t *component, NSError_p *e);
	BOOL copy_x_y_width_height_to_x_y_error(const PtR2Target_p &, uint32_t sx, uint32_t sy, uint32_t w, uint32_t h, const PtR2Target_p &,
		uint32_t dx, uint32_t dy, NSError_p *e);
	PtR2Depth_p depthWidth_height_error(uint32_t w, uint32_t h, NSError_p *e);
	BOOL target_depth_error(const PtR2Target_p &, const PtR2Depth_p &, NSError_p *e);
	BOOL clearDepth_mask_depth_stencil_error(const PtR2Depth_p &, uint8_t mask, double depth, uint8_t stencil, NSError_p *e);
	BOOL copyDepth_to_error(const PtR2Depth_p &, const PtR2Depth_p &, NSError_p *e);
	BOOL loadDepth_y_height_bytes_format_error(const PtR2Depth_p &, uint32_t y, uint32_t h, const void *, unsigned format, NSError_p *e);
	PtR2Readback_p readbackDepth_y_height_error(const PtR2Depth_p &, uint32_t y, uint32_t h, NSError_p *e);
	NSData_p copyDepthReadback_format_error(const PtR2Readback_p &, unsigned format, NSError_p *e);
	BOOL resolveDepth_into_error(const PtR2Target_p &, const PtR2Depth_p &, NSError_p *e);
	BOOL clear_mask_color_depth_stencil_error(const PtR2Target_p &, uint8_t mask, MTLClearColor, double depth, uint8_t stencil, NSError_p *e);
	BOOL state(const PtR2Program_p &, const PtR2Target_p &, const NSMutableArray_p &textures, const PtR2Raster &, struct Linked &, bool deep, NSError_p *e); // draw()'s
	BOOL draw(const PtR2Program_p &, const PtR2Target_p &, const void *vertices, uint32_t count, size_t stride, const uint32_t *indices,
		uint32_t indexCount, const float *vc, const float *fc, const NSMutableArray_p &textures, const PtR2Raster &, NSError_p *e);
	PtR2Texture_p snapshot_resolveControl_error(const PtR2Target_p &, uint32_t control, NSError_p *e);
	PtR2Frame_p frame_error(const PtR2Texture_p &, NSError_p *e);
	PtR2Readback_p readback_resolveControl_error(const PtR2Target_p &t, uint32_t control, NSError_p *e)
		{ return readback_y_height_resolveControl_error(t, 0, t->height, control, e); }
	PtR2Readback_p readback_y_height_resolveControl_error(const PtR2Target_p &, uint32_t y, uint32_t h, uint32_t control, NSError_p *e);
	NSData_p copyReadback_error(const PtR2Readback_p &, NSError_p *e);
	PtR2Ticket commit(NSError_p *e);
	BOOL poll(PtR2Completion *);
	BOOL setCompletionWake_error(dispatch_block_t, NSError_p *e);
	BOOL reset(NSError_p *e);
	NSDictionary_p diagnostics();
	uint64_t queryCount(uint32_t query);
	void close();

  private:
	struct Own;
	std::shared_ptr<Own> own;
	friend struct Own;
};
PtR2Limits pt_r2_default_limits(MTLDevice_p);
void optics_status_renderer(OpticsStatus *, const PtR2Renderer_p &);
