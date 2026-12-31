// OpenBFME unit tests: every particle and FX shader FXPlayer can build (Libraries/WWVegas/WW3D2/fxshadergen.h)
// fits Intel's 29 varying locations, and its text is byte-identical to the pre-move builders in GodotFXPlayer.cpp
// (engine/tests/data/fxshadergen_v1.txt holds SHA-256 + length recorded from that implementation).

#include "doctest.h"

#include "Common/ShaderVaryings.h"
#include "Common/Sha256.h"
#include "GameClient/FXParticleSystem.h"
#include "Libraries/WWVegas/WW3D2/fxshadergen.h"

#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>

namespace
{

// The builders' text as recorded: the two forms the OpenGL renderer needs, each checked to be there exactly once, are put back to the recorded ones.
// Forward+ computes the same with either: CLIP_SPACE_FAR is 0 and OUTPUT_IS_SRGB false there.
std::string withoutOpenGlForms(std::string code, bool soft, bool alphaTest)
{
	const auto putBack = [&code](const std::string &form, const std::string &recorded, bool expected) {
		const size_t at = code.find(form);
		CHECK((at != std::string::npos) == expected);
		if (at != std::string::npos)
		{
			code.replace(at, form.size(), recorded);
			CHECK(code.find(form) == std::string::npos);
		}
	};
	putBack("vec4(suv * 2.0 - 1.0, mix(CLIP_SPACE_FAR, 1.0, d), 1.0)", "vec4(suv * 2.0 - 1.0, d, 1.0)", soft);
	putBack("ALBEDO = OUTPUT_IS_SRGB ? g : mix(", "ALBEDO = mix(", alphaTest);
	return code;
}

} // namespace

TEST_CASE("fx shader budget: every sprite, mesh and GPU particle variant fits and is byte-identical")
{
	std::map<std::string, std::pair<std::string, size_t>> golden;
	{
		std::ifstream file(std::string(OPENBFME_TESTDATA_DIR) + "/fxshadergen_v1.txt");
		REQUIRE(file.good());
		std::string line;
		while (std::getline(file, line))
		{
			if (line.empty() || line[0] == '#')
			{
				continue;
			}
			std::istringstream in(line);
			std::string kind, hash;
			int shader = 0, ground = 0, soft = 0;
			size_t length = 0;
			REQUIRE((in >> kind >> shader >> ground >> soft >> hash >> length));
			golden[kind + " " + std::to_string(shader) + " " + std::to_string(ground) + " " + std::to_string(soft)] = { hash, length };
		}
	}
	REQUIRE(golden.size() == 88);

	int checked = 0;
	int worst = -1;
	std::string worstName;
	for (int shader = FXParticleSystem::PARTICLE_SHADER_NONE; shader <= FXParticleSystem::PARTICLE_SHADER_W3D_EMISSIVE; ++shader)
	{
		for (int ground = 0; ground < 2; ++ground)
		{
			for (int soft = 0; soft < 2; ++soft)
			{
				const std::string key = "sprite " + std::to_string(shader) + " " + std::to_string(ground) + " " + std::to_string(soft);
				CAPTURE(key);
				const std::string code = FXShaderGen::SpriteShader(shader, ground != 0, soft != 0);
				const std::string pinned = withoutOpenGlForms(code, soft != 0 && !(shader == FXParticleSystem::PARTICLE_SHADER_ALPHA_TEST), shader == FXParticleSystem::PARTICLE_SHADER_ALPHA_TEST);
				const auto hash = Sha256::hash(pinned.data(), pinned.size());
				const auto it = golden.find(key);
				REQUIRE(it != golden.end());
				CHECK(HexBytes(hash.data(), hash.size()) == it->second.first);
				CHECK(pinned.size() == it->second.second);
				const ShaderVaryings::Result count = ShaderVaryings::Count(code, key, [](const std::string &, std::string &) { return false; });
				REQUIRE(count.ok);
				const bool effectiveSoft = soft != 0 && shader != FXParticleSystem::PARTICLE_SHADER_ALPHA_TEST;
				CHECK(count.used == 15 + 2 + (effectiveSoft ? 1 : 0)); // vcol, fog_range, soft_dist
				if (count.used > worst)
				{
					worst = count.used;
					worstName = key;
				}
				++checked;
			}
		}
		for (int soft = 0; soft < 2; ++soft)
		{
			const std::string key = "mesh " + std::to_string(shader) + " 0 " + std::to_string(soft);
			CAPTURE(key);
			const std::string code = FXShaderGen::MeshShader(shader, soft != 0);
			const std::string pinned = withoutOpenGlForms(code, soft != 0 && !(shader == FXParticleSystem::PARTICLE_SHADER_ALPHA_TEST), shader == FXParticleSystem::PARTICLE_SHADER_ALPHA_TEST);
			const auto hash = Sha256::hash(pinned.data(), pinned.size());
			const auto it = golden.find(key);
			REQUIRE(it != golden.end());
			CHECK(HexBytes(hash.data(), hash.size()) == it->second.first);
			CHECK(pinned.size() == it->second.second);
			const ShaderVaryings::Result count = ShaderVaryings::Count(code, key, [](const std::string &, std::string &) { return false; });
			REQUIRE(count.ok);
			const bool effectiveSoft = soft != 0 && shader != FXParticleSystem::PARTICLE_SHADER_ALPHA_TEST;
			CHECK(count.used == 15 + 2 + (effectiveSoft ? 1 : 0)); // vcol, fog_range, soft_dist
			if (count.used > worst)
			{
				worst = count.used;
				worstName = key;
			}
			++checked;
		}
		for (int soft = 0; soft < 2; ++soft)
		{
			const std::string key = "gpu " + std::to_string(shader) + " 0 " + std::to_string(soft);
			CAPTURE(key);
			const std::string code = FXShaderGen::GpuShader(shader, soft != 0);
			const std::string pinned = withoutOpenGlForms(code, soft != 0, false);
			const auto hash = Sha256::hash(pinned.data(), pinned.size());
			const auto it = golden.find(key);
			REQUIRE(it != golden.end());
			CHECK(HexBytes(hash.data(), hash.size()) == it->second.first);
			CHECK(pinned.size() == it->second.second);
			const ShaderVaryings::Result count = ShaderVaryings::Count(code, key, [](const std::string &, std::string &) { return false; });
			REQUIRE(count.ok);
			CHECK(count.used == 15 + 4 + (shader == FXParticleSystem::PARTICLE_SHADER_ALPHA ? 1 : 0) + (soft ? 1 : 0)); // vcol, uv0, uv1, lerp_t (+ fog_range, soft_dist)
			if (count.used > worst)
			{
				worst = count.used;
				worstName = key;
			}
			++checked;
		}
	}
	CHECK(checked == 88);
	std::fprintf(stderr, "fx shader budget: %d variants, the most is %d/%d (%s)\n", checked, worst, ShaderVaryings::kMaxVaryings, worstName.c_str());
}
