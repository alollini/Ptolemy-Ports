/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the card's programs in GLSL (shader.cpp) */
#pragma once
#include "foundation.h"
extern "C" {
#include "foundation/shader_ir.h"
#include "foundation/msaa.h"
#include "pixel.h"
}
#include "structs.h"
struct pp_glsl {
	std::string text;
	unsigned constants = 0; // how many of the guest's it reads: pt_k
};
bool pp_glsl_vertex(const PtR2ShaderIR *, const PtR2ShaderInterface *, const PtR2Route &, pp_glsl &, std::string &why);
bool pp_glsl_fragment(const PtR2ShaderIR *, const PtR2ShaderInterface *, const PtR2Route &, bool alpha_test, pp_glsl &, std::string &why);
