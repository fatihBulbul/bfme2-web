// OpenBFME unit tests: the primary gradient MODULATE2X of a fixed-function W3D surface in the generated shader (BFME2 1.06 ShaderClass::Apply 0x537590, jump table
// 0x5380B8 case 5: D3DTOP_MODULATE2X(TEXTURE, DIFFUSE)). The D3D vertex colour is min(1, light + emissive); only the light takes the effects' 0.5 of the doubled
// SAS lights, so a full emissive gives 2 * texel. Expected strings are the GLSL the spec fixes.

#include "doctest.h"

#include "Libraries/WWVegas/WW3D2/w3dshadergen.h"

#include <string>

namespace
{
std::string code(int gradient, bool converted)
{
	W3DShaderKey k;
	k.Texturing = true;
	k.Tex[0] = true;
	k.PriGradient = gradient;
	k.ConvertedFx = converted;
	return Generate_W3D_Shader_Code(k);
}

const char *const kDoubled = "v_lit0 = clamp(vec4((dsum * w3d_diffuse.rgb + amb * w3d_ambient_mat + w3d_emissive * 2.0) * vc.rgb * 0.5, vc.a * w3d_diffuse.a), 0.0, 1.0);";
const char *const kSingle = "v_lit0 = clamp(vec4((dsum * w3d_diffuse.rgb + amb * w3d_ambient_mat + w3d_emissive) * vc.rgb * 0.5, vc.a * w3d_diffuse.a), 0.0, 1.0);";
} // namespace

TEST_CASE("primary gradient MODULATE2X: the emissive keeps its full value in the vertex colour, the pixel stage doubles texel * colour")
{
	const std::string c = code(W3D_GRADIENT_MODULATE2X, false);
	CHECK(c.find(kDoubled) != std::string::npos);
	CHECK(c.find("\tcur = vec4(t0.rgb * diff.rgb * 2.0, t0.a * diff.a);") != std::string::npos);
}

TEST_CASE("primary gradient MODULATE2X: the other gradients and a converted surface keep defaultw3d.fxo's vertex colour")
{
	CHECK(code(W3D_GRADIENT_MODULATE, false).find(kSingle) != std::string::npos);
	CHECK(code(W3D_GRADIENT_ADD, false).find(kSingle) != std::string::npos);
	CHECK(code(W3D_GRADIENT_MODULATE, true).find(kSingle) != std::string::npos);
	CHECK(code(W3D_GRADIENT_MODULATE2X, true).find(kSingle) != std::string::npos);
}
