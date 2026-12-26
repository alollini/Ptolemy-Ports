/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: OpenGL as SSS's rave_gl.h does it: no library linked, one list of names, found when the program runs (so a computer
 * without OpenGL starts all the same). The types and the numbers are SDL's headers'. gl.BindTexture(...) */
#pragma once
#define GL_GLEXT_PROTOTYPES
#include <SDL_opengl.h>
#define PP_GL_NAMES(F) \
	F(ActiveTexture) F(AttachShader) F(BeginQuery) F(BindAttribLocation) F(BindBuffer) F(BindFramebuffer) F(BindRenderbuffer) \
	F(BindSampler) F(BindTexture) F(BindVertexArray) F(BlendColor) F(BlendEquationSeparate) F(BlendFuncSeparate) F(BlitFramebuffer) \
	F(BufferData) F(CheckFramebufferStatus) F(Clear) F(ClearColor) F(ClearDepth) F(ClearStencil) F(ClientWaitSync) F(ColorMask) F(CompileShader) \
	F(CompressedTexImage2D) F(CopyTexSubImage2D) F(CreateProgram) F(CreateShader) F(CullFace) F(DeleteFramebuffers) F(DeleteProgram) \
	F(DeleteQueries) F(DeleteRenderbuffers) F(DeleteShader) F(DeleteSync) F(DeleteTextures) F(DepthFunc) F(DepthMask) F(Disable) \
	F(DisableVertexAttribArray) F(DrawArrays) F(DrawBuffer) F(DrawElementsBaseVertex) F(Enable) F(EnableVertexAttribArray) F(EndQuery) \
	F(FenceSync) F(Finish) F(Flush) F(FramebufferRenderbuffer) F(FramebufferTexture2D) F(FrontFace) F(GenBuffers) F(GenFramebuffers) F(GenQueries) \
	F(GenRenderbuffers) F(GenSamplers) F(GenTextures) F(GenVertexArrays) F(GetError) F(GetIntegerv) F(GetProgramInfoLog) \
	F(GetProgramiv) F(GetQueryObjectuiv) F(GetShaderInfoLog) F(GetShaderiv) F(GetString) F(GetUniformLocation) F(LinkProgram) \
	F(LogicOp) F(MapBufferRange) F(PixelStorei) F(PolygonMode) F(PolygonOffset) F(ProvokingVertex) F(ReadPixels) \
	F(RenderbufferStorageMultisample) F(SamplerParameterf) F(SamplerParameteri) F(Scissor) F(ShaderSource) F(StencilFuncSeparate) \
	F(StencilMask) F(StencilOpSeparate) F(TexImage2D) F(TexImage3D) F(TexParameteri) F(TexSubImage2D) F(Uniform1i) F(Uniform1fv) \
	F(Uniform1uiv) F(Uniform4fv) F(UnmapBuffer) F(UseProgram) F(VertexAttribIPointer) F(VertexAttribPointer) F(Viewport) F(WaitSync)
#define PP_GL_MAYBE(F) F(BufferStorage) F(DeleteBuffers) /* NULL without GL_ARB_buffer_storage: macOS */
struct pp_gl {
#define F(name) decltype(&::gl##name) name;
	PP_GL_NAMES(F) PP_GL_MAYBE(F)
#undef F
};
extern pp_gl gl; // context.cpp
#include <string>
void pp_gl_pulse(void); // context.cpp: a batch goes to the card, somebody should ask after it
/* A program of the context that is current, 0 and why it is refused; its attributes in_0, in_1..., its textures tx0, tx1... in place */
GLuint pp_gl_program(const std::string &vertex, const std::string &fragment, unsigned inputs, std::string &why);
