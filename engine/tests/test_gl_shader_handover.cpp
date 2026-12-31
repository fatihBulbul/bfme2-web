// OpenBFME unit tests: what the shaders hand over to the OpenGL renderer (the browser's WebGL2). Two of its conventions differ from Forward+
// (Godot 4.7.2, drivers/gles3/shaders/scene.glsl):
//   - ALBEDO and EMISSION are decoded from sRGB, DIFFUSE_LIGHT is not, and the sum is encoded before the blend;
//   - the clip space z runs from -1 (far) to 1, while the depth texture holds 0 (far) .. 1.
// A headless run cannot draw, so the text is pinned; docs/evidence/faz17-kasirga holds the pictures and the measured values.

#include "doctest.h"

#include "Libraries/WWVegas/WW3D2/w3dshadergen.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>

namespace
{

std::string shaderText(const std::string &name)
{
	std::ifstream file(std::string(OPENBFME_DOCS_DIR) + "/../godot/shaders/" + name, std::ios::binary);
	REQUIRE_MESSAGE(file.good(), name);
	std::string text{ std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>() };
	text.erase(std::remove(text.begin(), text.end(), '\r'), text.end()); // a Windows checkout has CRLF line ends
	return text;
}

int countOf(const std::string &text, const std::string &part)
{
	int n = 0;
	for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size()))
	{
		++n;
	}
	return n;
}

} // namespace

TEST_CASE("OpenGL hand-over: a depth texel becomes a clip space z through CLIP_SPACE_FAR in every shader that reads the scene depth")
{
	for (const char *name : { "weather_mist.gdshader", "weather_rain.gdshader" })
	{
		CAPTURE(name);
		const std::string code = shaderText(name);
		CHECK(countOf(code, "INV_PROJECTION_MATRIX") == 1);
		CHECK(countOf(code, "INV_PROJECTION_MATRIX * vec4(SCREEN_UV * 2.0 - 1.0, mix(CLIP_SPACE_FAR, 1.0, scene), 1.0)") == 1);
	}
}

TEST_CASE("OpenGL hand-over: the linear shares of ALBEDO and EMISSION are encoded once, a road's light is decoded")
{
	const std::string shared = shaderText("object_shadow.gdshaderinc");
	CHECK(countOf(shared, "#define OBJECT_SHADOW_HAND_OVER if (OUTPUT_IS_SRGB && (ALBEDO.r < 1.0 || any(greaterThan(EMISSION, vec3(0.0))))) "
						  "{ ALBEDO = shadow_to_gamma(ALBEDO); EMISSION = shadow_to_gamma(EMISSION); }") == 1);
	for (const char *name : { "terrain.gdshader", "terrain_low.gdshader" })
	{
		CAPTURE(name);
		CHECK(countOf(shaderText(name), "\tALBEDO = vec3(ground_weight * enabled);\n\tOBJECT_SHADOW_HAND_OVER\n}") == 1);
	}
	CHECK(countOf(shaderText("road.gdshader"), "DIFFUSE_LIGHT += OUTPUT_IS_SRGB ? shadow_to_linear(lit) : retail_output(lit);") == 1);
	CHECK(countOf(shaderText("road.gdshader"), "DIFFUSE_LIGHT +=") == 1);
}

TEST_CASE("OpenGL hand-over: an opaque model surface encodes its shares, a blended one hands over the gamma value as it is")
{
	W3DShaderKey opaque;
	opaque.Blend = W3D_GODOT_BLEND_OPAQUE;
	CHECK(countOf(Generate_W3D_Shader_Code(opaque), "\tALBEDO = vec3(sel_keep * shadow_enabled);\n\tOBJECT_SHADOW_HAND_OVER\n}") == 1);
	W3DShaderKey blended = opaque;
	blended.Blend = W3D_GODOT_BLEND_MIX;
	const std::string code = Generate_W3D_Shader_Code(blended);
	CHECK(countOf(code, "\tALBEDO = clamp(cur.rgb, 0.0, 1.0);\n") == 1);
	CHECK(countOf(code, "OBJECT_SHADOW_HAND_OVER") + countOf(code, "OUTPUT_IS_SRGB") == 0);
}
