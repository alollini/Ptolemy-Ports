/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Ptolemy-Ports: the card's programs in GLSL. The arithmetic is upstream's text (src/optics/foundation/shader_msl.c), for GLSL reads
 * nearly all of it: glsl() changes the names of what goes in and out, and select(). Around it, the same stages as vertexSource() and
 * fragmentSource() of src/optics/renderer.mm: tests.sh says when upstream changes those. */
#include "shader.h"
extern "C" {
#include "raw_vertex.h"
}

// ---- what upstream's text needs of MSL. Small numbers are not flushed: no picture shows them.
static const char prelude[] =
	"#define float2 vec2\n#define float3 vec3\n#define float4 vec4\n#define int4 ivec4\n#define uint4 uvec4\n"
	"#define as_float4 uintBitsToFloat\n#define as_uint4 floatBitsToUint\n#define saturate(x) clamp(x, 0.0, 1.0)\n"
	"#define pt_in(x) (x)\n#define pt_out(x) (x)\n#define pt_add(a, b) ((a) + (b))\n#define pt_sub(a, b) ((a) - (b))\n"
	"#define pt_mul(a, b) ((a) * (b))\n#define pt_div(a, b) ((a) / (b))\n#define pt_floor floor\n#define pt_sqrt sqrt\n"
	"#define pt_exp2 exp2\n"
	"float pt_sign(float x, uint ab, uint neg) { if (ab != 0u) x = abs(x); return neg != 0u ? -x : x; }\n"
	"float pt_sat(float x) { return x < 0.0 ? 0.0 : x > 1.0 ? 1.0 : x; }\n"
	"float pt_log2(float x) { return x == 0.0 ? -3.40282347e38 : log2(x); }\n" // GLSL promises nothing for 0
	"float pt_pow(float x, float y) { return x > 0.0 ? pow(x, y) : y > 0.0 ? 0.0 : y == 0.0 ? 1.0 : 3.40282347e38; }\n"
	"float pt_dx(float r) { return isinf(r) ? sign(r) * 3.40282347e38 : r; }\n"
	"vec4 pt_log_dx(float a) {\n"
	"	uint u = floatBitsToUint(a) & 0x7fffffffu;\n"
	"	if (u < 0x800000u) return vec4(-3.40282347e38, 1.0, -3.40282347e38, 1.0);\n"
	"	return vec4(float(int(u >> 23) - 127), uintBitsToFloat((u & 0x7fffffu) | 0x3f800000u), log2(abs(a)), 1.0);\n"
	"}\n"
	"bool pt_lt(float a, float b) { return a < b; }\nbool pt_gt(float a, float b) { return a > b; }\nbool pt_ge(float a, float b) { return a >= b; }\n"
	"bvec3 pt_lt(vec3 a, vec3 b) { return lessThan(a, b); }\nbvec4 pt_lt(vec4 a, vec4 b) { return lessThan(a, b); }\n"
	"bvec3 pt_gt(vec3 a, vec3 b) { return greaterThan(a, b); }\nbvec4 pt_gt(vec4 a, vec4 b) { return greaterThan(a, b); }\n"
	"bvec3 pt_ge(vec3 a, vec3 b) { return greaterThanEqual(a, b); }\nbvec4 pt_ge(vec4 a, vec4 b) { return greaterThanEqual(a, b); }\n"
	"bvec3 pt_gt(vec3 a, float b) { return greaterThan(a, vec3(b)); }\nbvec4 pt_gt(vec4 a, float b) { return greaterThan(a, vec4(b)); }\n"
	"bvec3 pt_ge(vec3 a, float b) { return greaterThanEqual(a, vec3(b)); }\nbvec4 pt_ge(vec4 a, float b) { return greaterThanEqual(a, vec4(b)); }\n";

static void add(std::string &s, const char *f, ...) __attribute__((format(printf, 2, 3)));
static void add(std::string &s, const char *f, ...)
{
	char b[1024];
	va_list l;
	va_start(l, f);
	vsnprintf(b, sizeof b, f, l);
	va_end(l);
	s += b;
}
static void all(std::string &s, const std::string &from, const std::string &to)
{
	for (size_t i = 0; (i = s.find(from, i)) != s.npos; i += to.size())
		s.replace(i, from.size(), to);
}
/* A comparison "A <B" of vectors is a function in GLSL: pt_lt(A,B). at: where A begins; returns where B ends. */
static size_t compare(std::string &s, size_t at)
{
	size_t i = at, depth = 0;
	for (; depth || (s[i] != '<' && s[i] != '>'); i++)
		depth += (s[i] == '(') - (s[i] == ')');
	const char *f = s[i] == '<' ? "pt_lt(" : s[i + 1] == '=' ? "pt_ge(" : "pt_gt(";
	s.replace(i, s[i + 1] == '=' ? 2 : 1, ",");
	s.insert(at, f);
	for (i += 6, depth = 0; depth || s[i] != ')'; i++)
		depth += (s[i] == '(') - (s[i] == ')');
	s.insert(i, ")");
	return i;
}
/* "io.input[3]" to "i_3" */
static uint32_t flat(std::string &s, const char *from, const char *to)
{
	uint32_t seen = 0;
	const size_t n = strlen(from);
	for (size_t i = 0; (i = s.find(from, i)) != s.npos;) {
		const size_t end = s.find(']', i);
		seen |= 1u << (atoi(&s[i + n]) & 31);
		s.erase(end, 1);
		s.replace(i, n, to);
	}
	return seen;
}
/* name: of the constants, "pt_k" as upstream says for the pixels, "pt_v" for the vertices: the two stages share one list of names */
static bool body(const PtR2ShaderIR *ir, const PtR2ShaderInterface *face, const char *name, std::string &out, unsigned &constants, std::string &why)
{
	PtR2ShaderError error = {};
	size_t need = 0;
	if (pt_r2_shader_msl_body(ir, face, NULL, 0, &need, &error) != PT_R2_SHADER_BUFFER || !need) {
		why = error.reason;
		return false;
	}
	std::string s(need, 0);
	if (pt_r2_shader_msl_body(ir, face, &s[0], need, NULL, &error) != PT_R2_SHADER_OK) {
		why = error.reason;
		return false;
	}
	s.resize(need - 1);
	s.erase(0, s.find("{\n", s.find("void pt_shader_body(")));
	all(s, "as_type<", "as_");
	all(s, "as_float4>", "as_float4");
	all(s, "as_uint4>", "as_uint4");
	all(s, "precise::pow", "pt_pow");
	all(s, "precise::", "");
	all(s, "io.killed = 0", "pt_killed = 0u");
	all(s, "io.killed = 1", "pt_killed = 1u");
	all(s, "io.depth", "pt_depth");
	const uint32_t in = flat(s, "io.input[", "i_"), o = flat(s, "io.output[", "o_") | ((1ull << face->output_count) - 1);
	for (size_t i = 0; (i = s.find("select(", i)) != s.npos; i += 4) {
		size_t third = i + 7, depth = 0;
		for (int commas = 2; commas; third++)
			if (s[third] == ',' && !depth)
				commas--;
			else
				depth += (s[third] == '(') - (s[third] == ')');
		compare(s, third);
		s.replace(i, 6, "mix");
	}
	for (size_t i = 0; (i = s.find("any(", i)) != s.npos; i += 4)
		compare(s, i + 4);
	constants = 0;
	for (size_t i = 0; (i = s.find("pt_k[", i)) != s.npos; i += 5)
		constants = std::max(constants, s[i + 5] == 'm' ? 256u : (unsigned)atoi(&s[i + 5]) + 1);
	all(s, "pt_k[", std::string(name) + "[");
	if (constants)
		add(out, "uniform vec4 %s[%u];\n", name, constants);
	for (unsigned j = 0; j < 32; j++) {
		if (in >> j & 1)
			add(out, "vec4 i_%u = vec4(0.0);\n", j);
		if (o >> j & 1)
			add(out, "vec4 o_%u;\n", j);
	}
	out += "uint pt_killed;\nfloat pt_depth;\nvoid pt_shader_body() " + s;
	return true;
}
static void varyings(std::string &s, const PtR2Route &r, const char *way)
{
	for (unsigned j = 0; j < r.varyingCount; j++)
		add(s, "%s%s vec4 v%u;\n", r.flat >> j & 1 ? "flat " : "", way, j);
	if (r.fog)
		add(s, "%s float pt_fog;\n", way);
}

// ---- vertices: the guest's own bytes, read as whole words (raw_vertex.h) and put in order here
static void raw_input(std::string &s, std::string &head, unsigned j, PtR2Attribute a, uint16_t select)
{
	if (a.format == OPTICS_RAW_DEFAULT) {
		add(s, "	i_%u = vec4(0.0, 0.0, 0.0, 1.0);\n", j);
		return;
	}
	unsigned bits = a.format - OPTICS_RAW_INT, kind = bits & 3, mode = bits >> 5;
	const bool no_zero = a.format >= OPTICS_RAW_NORM2, floating = a.format >= OPTICS_RAW_FLOAT && a.format < OPTICS_RAW_DEFAULT;
	if (no_zero) {
		kind = (a.format - OPTICS_RAW_NORM2) & 3;
		mode = (a.format - OPTICS_RAW_NORM2) >> 2;
		bits = kind | 4 | 8;
	}
	if (floating) {
		kind = (a.format - OPTICS_RAW_FLOAT) & 3;
		mode = (a.format - OPTICS_RAW_FLOAT) >> 2;
	}
	add(head, "in uvec4 in_%u;\n", j);
	add(s, "	uvec4 w%u = pt_word(in_%u, %uu);\n	vec4 r%u = vec4(0.0, 0.0, 0.0, 1.0);\n", j, j, mode, j);
	for (unsigned c = 0; c < a.components; c++) {
		if (floating) {
			add(s, "	r%u.%c = uintBitsToFloat(w%u.%c);\n", j, "xyzw"[c], j, "xyzw"[c]);
			continue;
		}
		const unsigned k = kind == 1 ? (c < 3 ? 2 - c : 3) : c, n = kind >= 2 ? 16 : 8, word = kind >= 2 ? k / 2 : 0, shift = n * (kind >= 2 ? k & 1 : k);
		const unsigned full = (1u << n) - 1, signs = bits & 4, over = (1u << (n - (signs ? 1 : 0))) - 1;
		add(s, "	{ int u = int((w%u.%c >> %uu) & %uu);", j, "xyzw"[word], shift, full);
		if (signs)
			add(s, " if (u >= %u) u -= %u;", 1u << (n - 1), 1u << n);
		add(s, " r%u.%c = ", j, "xyzw"[c]);
		if (no_zero)
			add(s, "(2.0 * float(u) + 1.0) / %u.0; }\n", full);
		else if (bits & 8)
			add(s, bits & 16 ? "max(float(u) / %u.0, -1.0); }\n" : "float(u) / %u.0; }\n", over);
		else
			s += "float(u); }\n";
	}
	add(s, "	i_%u = vec4(", j);
	for (unsigned c = 0; c < 4; c++) {
		const unsigned k = select >> (3 * c) & 7;
		if (!(select >> (12 + c) & 1))
			s += c == 3 ? "1.0" : "0.0";
		else if (k < 4)
			add(s, "r%u.%c", j, "xyzw"[k]);
		else
			s += k == 5 ? "1.0" : "0.0";
		s += c < 3 ? ", " : ");\n";
	}
}
bool pp_glsl_vertex(const PtR2ShaderIR *pvs, const PtR2ShaderInterface *vi, const PtR2Route &r, pp_glsl &out, std::string &why)
{
	std::string code;
	if (!body(pvs, vi, "pt_v", code, out.constants, why))
		return false;
	std::string &s = out.text, load;
	s = prelude;
	s += "uvec4 pt_word(uvec4 x, uint mode) {\n"
		"	if (mode == 1u) return ((x >> 8) & 0x00ff00ffu) | ((x << 8) & 0xff00ff00u);\n"
		"	if (mode == 2u) return x >> 24 | ((x >> 8) & 0xff00u) | ((x << 8) & 0xff0000u) | x << 24;\n"
		"	if (mode == 3u) return x >> 16 | x << 16;\n"
		"	return x;\n"
		"}\n"
		"uniform vec4 pt_vte[3];\n";
	if (r.clipPlanes)
		s += "uniform vec4 pt_ucp[6];\nout float gl_ClipDistance[6];\n";
	varyings(s, r, "out");
	for (unsigned j = 0; j < vi->input_count; j++) {
		const PtR2Attribute a = r.attribute[j];
		if (code.find("i_" + std::to_string(j) + " = vec4(0.0);") == code.npos)
			continue;
		if (a.format >= OPTICS_RAW_INT)
			raw_input(load, s, j, a, r.vapSelect[j]);
		else if (a.format == 1) { // floats of the guest's order
			add(s, "in uvec4 in_%u;\n", j);
			add(load, "	i_%u = uintBitsToFloat(pt_word(in_%u, 2u));\n", j, j);
			for (unsigned c = a.components; c < 4; c++)
				add(load, "	i_%u.%c = %s;\n", j, "xyzw"[c], c == 3 ? "1.0" : "0.0");
		} else {
			add(s, "in vec4 in_%u;\n", j);
			add(load, "	i_%u = in_%u;\n", j, j);
		}
	}
	s += code + "void main() {\n" + load + "	pt_shader_body();\n";
	add(s, "	vec4 p = o_%u;\n", r.positionOutput);
	if (r.vte == 2)
		s += "	uint f = uint(pt_vte[2].x);\n"
			"	vec3 w = p.xyz;\n"
			"	if ((f & 256u) == 0u) w.xy /= p.w;\n"
			"	if ((f & 512u) == 0u) w.z /= p.w;\n"
			"	if ((f & 1u) != 0u) w.x *= pt_vte[0].x;\n"
			"	if ((f & 2u) != 0u) w.x += pt_vte[0].y;\n"
			"	if ((f & 4u) != 0u) w.y *= pt_vte[0].z;\n"
			"	if ((f & 8u) != 0u) w.y += pt_vte[0].w;\n"
			"	if ((f & 16u) != 0u) w.z *= pt_vte[1].x;\n"
			"	if ((f & 32u) != 0u) w.z += pt_vte[1].y;\n"
			"	float cw = (f & 256u) == 0u || (f & 2048u) != 0u ? p.w : p.w > 0.0 ? 1.0 / p.w : 1.0;\n"
			// Upstream puts a drawing without a depth test (no 1024) in the middle of the depths. But the card cuts what is before
			// the eye all the same, when it divides by w itself: without that, half of RSS Visualizer's sphere was seen from outside.
			"	bool deep = (f & 1024u) != 0u || (f & 304u) == 48u;\n"
			"	p = vec4((2.0 * w.x / pt_vte[1].z - 1.0) * cw, (1.0 - 2.0 * w.y / pt_vte[1].w) * cw, (deep ? w.z : 0.5) * cw, cw);\n";
	else if (r.vte)
		s += "	p = vec4(p.x * pt_vte[0].x + p.w * pt_vte[0].y, p.y * pt_vte[0].z + p.w * pt_vte[0].w, p.z * pt_vte[1].x + p.w * pt_vte[1].y, p.w);\n";
	else
		s += "	p.z = (p.z + p.w) * 0.5;\n";
	// p is Metal's: y up and z from 0. Here the first row of a surface is the guest's first: y down; z from -w
	s += "	gl_Position = vec4(p.x, -p.y, 2.0 * p.z - p.w, p.w);\n";
	for (unsigned j = 0; j < r.varyingCount; j++) {
		if (!r.selectVaryings) {
			add(s, "	v%u = o_%u;\n", j, r.pvsOutput[j]);
			continue;
		}
		add(s, "	v%u = vec4(", j);
		for (unsigned c = 0; c < 4; c++) {
			const uint8_t x = r.select[j][c];
			if (x < 4)
				add(s, "o_%u.%c", r.pvsOutput[j], "xyzw"[x]);
			else
				s += x == 5 ? "1.0" : "0.0";
			s += c < 3 ? ", " : ");\n";
		}
	}
	for (unsigned j = 0; r.clipPlanes && j < 6; j++)
		if (r.clipPlanes >> j & 1)
			add(s, "	gl_ClipDistance[%u] = dot(o_%u, pt_ucp[%u]);\n", j, r.positionOutput, j);
		else
			add(s, "	gl_ClipDistance[%u] = 1.0;\n", j);
	if (r.fog && r.fogSelect < 5)
		add(s, "	pt_fog = o_%u.w;\n", r.fogSelect < 4 ? r.fogOutput : r.positionOutput);
	else if (r.fog)
		add(s, "	pt_fog = o_%u.z / o_%u.w;\n", r.positionOutput, r.positionOutput);
	s += "}\n";
	return true;
}

// ---- pixels
bool pp_glsl_fragment(const PtR2ShaderIR *us, const PtR2ShaderInterface *fi, const PtR2Route &r, bool alpha_test, pp_glsl &out, std::string &why)
{
	std::string code;
	if (!body(us, fi, "pt_k", code, out.constants, why))
		return false;
	std::string &s = out.text;
	const bool fixed = r.textureFixed;
	bool dim[3] = {};
	s = prelude;
	varyings(s, r, "in");
	s += "out vec4 pt_color;\n";
	if (alpha_test)
		s += "uniform vec4 pt_alpha;\n"; // how it is compared, and to what
	if (r.fog)
		s += "uniform vec4 pt_fog_color, pt_fog_term;\n";
	if (r.stipple)
		s += "uniform uint pt_stipple[32];\n";
	if (fixed)
		s += "uniform vec4 pt_border[16], pt_key[16];\nuniform float pt_lod[16];\nuniform uint pt_mode[16];\n";
	for (unsigned j = 0; j < 16; j++)
		if (us->textures >> j & 1) {
			static const char *const types[] = {"2D", "3D", "Cube"};
			const unsigned d = fi->texture_dimension[j] < 3 ? fi->texture_dimension[j] : 0;
			dim[d] = true;
			add(s, "uniform sampler%s tx%u;\n", types[d], j);
		}
	if (fixed) {
		/* The bias on every sample; and the borders: the sampler holds on to the edge there (draw), and the colour gets the
		 * border's share of what the filter covers: exact for one level. */
		s += "#define PT_TEX(unit, tx, sp, c, op) pt_sample(tx, c, op, unit)\n"
			"uint pt_gone = 0u;\n"
			"vec4 pt_chroma(vec4 x, uint u) {\n"
			"	uint m = (pt_mode[u] >> 5) & 3u;\n"
			"	if (m != 0u && all(lessThan(abs(x - pt_key[u]), vec4(0.5 / 255.0)))) {\n"
			"		if (m == 1u) pt_gone = 1u;\n"
			"		else x = vec4(0.0);\n"
			"	}\n"
			"	return x;\n"
			"}\n";
		if (dim[0])
			s += "vec4 pt_sample(sampler2D t, vec4 c, uint op, uint u) {\n"
				"	if (op == 3u) c.xyz /= c.w;\n"
				"	uint m = pt_mode[u];\n"
				"	vec2 p = c.xy;\n"
				"	if ((m & 3u) == 2u) p.x = saturate(p.x);\n"
				"	if (((m >> 2) & 3u) == 2u) p.y = saturate(p.y);\n"
				"	vec4 x = texture(t, p, pt_lod[u] + (op == 4u ? c.w : 0.0));\n"
				"	if ((m & 15u) != 0u) {\n"
				"		vec2 n = vec2(textureSize(t, 0)), cov;\n"
				"		if ((m & 16u) != 0u) {\n"
				"			vec2 q = p * n - 0.5, i = floor(q), f = q - i;\n"
				"			cov = (1.0 - f) * step(0.0, i) * step(i, n - 1.0) + f * step(0.0, i + 1.0) * step(i + 1.0, n - 1.0);\n"
				"		} else cov = step(0.0, p) * (1.0 - step(1.0, p));\n"
				"		if ((m & 3u) == 0u) cov.x = 1.0;\n"
				"		if (((m >> 2) & 3u) == 0u) cov.y = 1.0;\n"
				"		x = mix(pt_border[u], x, cov.x * cov.y);\n"
				"	}\n"
				"	return pt_chroma(x, u);\n"
				"}\n";
		for (unsigned d = 1; d < 3; d++)
			if (dim[d])
				add(s, "vec4 pt_sample(sampler%s t, vec4 c, uint op, uint u) {\n"
					"	if (op == 3u) c.xyz /= c.w;\n"
					"	return pt_chroma(texture(t, c.xyz, pt_lod[u] + (op == 4u ? c.w : 0.0)), u);\n"
					"}\n", d == 1 ? "3D" : "Cube");
	} else {
		s += "#define PT_TEX(unit, tx, sp, c, op) pt_sample(tx, c, op)\n";
		for (unsigned d = 0; d < 3; d++)
			if (dim[d])
				add(s, "vec4 pt_sample(sampler%s t, vec4 c, uint op) {\n"
					"	if (op == 3u) c.xyz /= c.w;\n"
					"	return op == 4u ? texture(t, c.%s, c.w) : texture(t, c.%s);\n"
					"}\n", d == 0 ? "2D" : d == 1 ? "3D" : "Cube", d ? "xyz" : "xy", d ? "xyz" : "xy");
	}
	s += code + "void main() {\n";
	const double scale = r.generatedScale ? 2.0 / r.generatedScale : 1.0;
	if (r.stipple == 1)
		add(s, "	{ uvec2 p = uvec2(gl_FragCoord.xy * %.9g);\n"
			"	if (((pt_stipple[31u - (p.y & 31u)] >> (31u - (p.x & 31u))) & 1u) == 0u) discard; }\n", scale + 0.0);
	if (r.stipple == 2)
		add(s, "	if (((pt_stipple[0] >> (uint(floor(v%u.y)) & 15u)) & 1u) == 0u) discard;\n", r.varyingCount - 1);
	for (unsigned j = 0; j + (r.stipple == 2) < r.varyingCount; j++) {
		if (code.find("i_" + std::to_string(r.usInput[j]) + " = vec4(0.0);") == code.npos)
			continue;
		if (!(r.generated >> j & 1)) {
			add(s, "	i_%u = v%u;\n", r.usInput[j], j);
			continue;
		}
		add(s, "	i_%u = vec4(", r.usInput[j]); // the place in the window, negated and shifted
		for (unsigned q = 0; q < 4; q++) {
			const unsigned sel = r.select[j][q];
			if (sel < 2)
				add(s, "gl_FragCoord.%c * %.9g", sel ? 'y' : 'x', -ldexp(1.0, -(int)(sel ? r.generatedShift >> 4 : r.generatedShift & 15)) * scale);
			else
				s += sel == 5 ? "1.0" : "0.0";
			s += q < 3 ? ", " : ");\n";
		}
	}
	s += "	pt_shader_body();\n	if (pt_killed != 0u) discard;\n";
	if (fixed)
		s += "	if (pt_gone != 0u) discard;\n";
	add(s, "	vec4 c = o_%u;\n", r.colorOutput);
	if (r.fog)
		s += "	c.rgb = mix(c.rgb, pt_fog_color.rgb, clamp(pt_fog * pt_fog_term.x + pt_fog_term.y, 0.0, 1.0));\n";
	if (alpha_test)
		s += "	{ float a = saturate(c.a), b = pt_alpha.y; int f = int(pt_alpha.x);\n"
			"	if (!(a < b ? (f & 1) != 0 : a == b ? (f & 2) != 0 : (f & 4) != 0)) discard; }\n"; // less 1, equal 2, greater 4: Metal's 0..7
	static const char *const test[] = {"", "q.a == 0.0", "q.rgb == vec3(0.0)", "q == vec4(0.0)", "q.a == 255.0", "q.rgb == vec3(255.0)", "q == vec4(255.0)"};
	if (r.discard)
		add(s, "	{ vec4 q = floor(saturate(c) * 255.0 + 0.5);\n	if (%s) discard; }\n", test[r.discard]);
	s += "	pt_color = c;\n";
	if (us->writes_depth)
		s += "	gl_FragDepth = pt_depth;\n";
	s += "}\n";
	return true;
}
