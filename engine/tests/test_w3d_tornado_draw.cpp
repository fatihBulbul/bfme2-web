// W3DTornadoDraw, the ground decals of the whirlwinds (BFME2 1.06). The expected sizes, angles and colours are what the original code itself leaves in the
// shadows: W3DTornadoDraw 0xD18F8 and RadiusDecal::update 0x330F98 of game.dat 1.06, run in an x86 emulator with these templates.

#include "GameClient/RadiusCursor.h"
#include "GameEngineDevice/W3DDevice/GameClient/Drawable/Draw/W3DDrawModules.h"
#include "GameEngineDevice/W3DDevice/GameClient/Drawable/Draw/W3DTornadoDraw.h"
#include "GameLogic/Object/RetailObjectWorld.h"
#include "ObjectTestUtil.h"
#include "RetailTestMount.h"
#include "doctest.h"

#include <memory>
#include <string>
#include <vector>

namespace
{
W3DTornadoDrawModuleData whirlwind(float maxRadius, float opacityMax, std::uint32_t color)
{
	W3DTornadoDrawModuleData d;
	RadiusDecalTemplate &t = d.m_decalTemplate;
	t.texture = "EXWhirlwindGround";
	t.opacityMin = 0.05f;
	t.opacityMax = opacityMax;
	t.maxRadius = maxRadius;
	t.color = color;
	t.rotationsPerMinute = 0.4f;
	t.spiralAcceleration = 1.0f;
	d.m_decalCount = 7;
	return d;
}

const TornadoOwner kLocal{ true, true, 0xFF102030u };

struct Row
{
	unsigned frame;
	int decal;
	float size, angle;
	std::uint32_t color;
};

void check(const W3DTornadoDrawModuleData &data, const std::vector<Row> &rows)
{
	W3DTornadoDraw draw(data, kLocal);
	unsigned frame = 0;
	for (const Row &r : rows)
	{
		while (frame < r.frame)
		{
			draw.step(++frame);
		}
		std::vector<SelectionDecal> out;
		draw.append(Coord3D{ 10.0f, 20.0f, 30.0f }, out);
		REQUIRE(out.size() == 6);
		const SelectionDecal &s = out[(size_t)(5 - r.decal)]; // the last made first
		CAPTURE(r.frame);
		CAPTURE(r.decal);
		CHECK(s.size == r.size);
		CHECK(s.angle == r.angle);
		CHECK(s.color == r.color);
		CHECK(s.position.x == 10.0f);
		CHECK(s.position.y == 20.0f);
		CHECK(s.position.z == 30.0f);
	}
}
} // namespace

TEST_CASE("tornado draw: six rings of the seven, each a seventh of MaxRadius wider; DecalMaxRadius is not used (BFME2 1.06 0xD19F9, 0xD18F8)")
{
	const W3DTornadoDrawModuleData small = whirlwind(100.0f, 0.4f, 0xFFFFFFFFu);
	const W3DTornadoDraw a(small, kLocal);
	const std::vector<float> sizes = { 28.5714283f, 57.1428566f, 85.7142868f, 114.285713f, 142.857147f, 171.428574f };
	REQUIRE(a.decals().size() == 6);
	for (size_t i = 0; i < 6; ++i)
	{
		CHECK(a.decals()[i].size == sizes[i]);
		CHECK(a.decals()[i].rgb == 0xFFFFFFu);
		CHECK_FALSE(a.decals()[i].terrainOnly);
	}
	// a ring wider than 110 lies on the terrain only (Shadow + 0x64)
	const W3DTornadoDrawModuleData large = whirlwind(300.0f, 0.2f, 0xFFC8C8C8u);
	const W3DTornadoDraw b(large, kLocal);
	REQUIRE(b.decals().size() == 6);
	const std::vector<bool> terrainOnly = { false, false, true, true, true, true };
	for (size_t i = 0; i < 6; ++i)
	{
		CHECK(b.decals()[i].terrainOnly == terrainOnly[i]);
		CHECK(b.decals()[i].rgb == 0xC8C8C8u);
	}
}

TEST_CASE("tornado draw: the rings shrink, turn and brighten as the original's do (BFME2 1.06 0x330F98)")
{
	check(whirlwind(100.0f, 0.4f, 0xFFFFFFFFu), {
		{ 1, 0, 27.5714283f, 0.297316134f, 0xBDBDBDBDu },
		{ 1, 1, 56.1428566f, 0.206948787f, 0x83838383u },
		{ 1, 2, 84.7142868f, 0.132907942f, 0x54545454u },
		{ 1, 3, 113.285713f, 0.0751936883f, 0x2F2F2F2Fu },
		{ 1, 4, 141.857147f, 0.0338059142f, 0x15151515u },
		{ 1, 5, 170.428574f, 0.00874469243f, 0x05050505u },
		{ 29, 0, 199.571426f, -2.86865735f, 0x00000000u }, // through zero: the full size again
		{ 29, 1, 28.1428566f, 0.963588715f, 0xBCBCBCBCu },
		{ 29, 2, 56.7142868f, -1.41559494f, 0x82828282u },
		{ 29, 3, 85.2857132f, 2.96187687f, 0x53535353u },
		{ 29, 4, 113.857147f, 1.5296315f, 0x2F2F2F2Fu },
		{ 29, 5, 142.428574f, 0.570856094f, 0x15151515u },
		{ 400, 0, 28.5714264f, 3.0103972f, 0xBBBBBBBBu },
		{ 400, 1, 57.1428528f, -2.92944169f, 0x82828282u },
		{ 400, 2, 85.7142944f, 2.89626598f, 0x53535353u },
		{ 400, 3, 114.285706f, -3.04405117f, 0x2E2E2E2Eu },
		{ 400, 4, 142.857147f, 2.78231001f, 0x14141414u },
		{ 400, 5, 171.428574f, 3.12467885f, 0x05050505u },
	});
	check(whirlwind(300.0f, 0.2f, 0xFFC8C8C8u), {
		{ 1, 0, 84.7142868f, 0.295021534f, 0xBCBCBCBCu },
		{ 1, 5, 513.285706f, 0.00835485198f, 0x05050505u },
		{ 87, 0, 598.714294f, -2.02770638f, 0x00000000u },
		{ 87, 1, 84.4285736f, 2.79937077f, 0xBCBCBCBCu },
		{ 87, 3, 255.857147f, 2.54419136f, 0x53535353u },
		{ 87, 5, 427.285706f, 1.6874584f, 0x15151515u },
	});
}

TEST_CASE("tornado draw: only the owner sees the rings, and none are made without a player or a texture (BFME2 1.06 0x331459)")
{
	W3DTornadoDrawModuleData d = whirlwind(100.0f, 0.4f, 0u);
	CHECK(W3DTornadoDraw(d, TornadoOwner{ true, false, 0u }).decals().empty());
	CHECK(W3DTornadoDraw(d, TornadoOwner{}).decals().empty());
	const W3DTornadoDraw own(d, kLocal);
	REQUIRE(own.decals().size() == 6);
	CHECK(own.decals()[0].rgb == 0x102030u); // Color 0: the player's
	d.m_decalTemplate.onlyVisibleToOwningPlayer = false;
	CHECK(W3DTornadoDraw(d, TornadoOwner{ true, false, 0u }).decals().size() == 6);
	d.m_decalTemplate.texture.clear();
	CHECK(W3DTornadoDraw(d, kLocal).decals().empty());
	d = whirlwind(100.0f, 0.4f, 0u);
	d.m_decalCount = 0; // the constructor's value
	CHECK(W3DTornadoDraw(d, kLocal).decals().empty());
}

TEST_CASE("tornado draw: one step a client frame, the newest whirlwind first, gone with its drawable (BFME2 1.06 0xD17BA, 0xD18AB)")
{
	const W3DTornadoDrawModuleData d = whirlwind(100.0f, 0.4f, 0xFFFFFFFFu);
	int asked = 0;
	const auto owner = [&asked]() { ++asked; return kLocal; };
	W3DTornadoDraws draws;
	std::vector<SelectionDecal> out;
	draws.begin(500);
	draws.visit(3, d, Coord3D{ 1.0f, 2.0f, 3.0f }, owner);
	draws.end(out);
	REQUIRE(out.size() == 6);
	CHECK(out[5].size == 27.5714283f); // the first frame's step is done with the making
	// a second picture of the same client frame steps nothing but follows the drawable
	out.clear();
	draws.begin(500);
	draws.visit(3, d, Coord3D{ 4.0f, 5.0f, 6.0f }, owner);
	draws.end(out);
	CHECK(out[5].size == 27.5714283f);
	CHECK(out[5].position.x == 4.0f);
	// a picture 28 frames later has made every step between
	out.clear();
	draws.begin(528);
	draws.visit(3, d, Coord3D{ 4.0f, 5.0f, 6.0f }, owner);
	draws.visit(9, d, Coord3D{ 7.0f, 8.0f, 9.0f }, owner);
	draws.end(out);
	REQUIRE(out.size() == 12);
	CHECK(asked == 2);
	CHECK(out[0].drawable == 9);
	CHECK(out[5].size == 27.5714283f);
	CHECK(out[6].drawable == 3);
	CHECK(out[11].size == 199.571426f);
	CHECK(out[11].angle == -2.86865735f);
	out.clear();
	draws.begin(529);
	draws.visit(9, d, Coord3D{ 7.0f, 8.0f, 9.0f }, owner);
	draws.end(out);
	CHECK(out.size() == 6);
}

TEST_CASE("tornado draw: the module data's defaults (BFME2 1.06 0xD16B4) and the retail whirlwinds")
{
	const W3DTornadoDrawModuleData def;
	CHECK(def.m_decalCount == 0);
	CHECK(def.m_decalMaxRadius == 200.0f);
	CHECK(def.m_decalTemplate.style == 0x20u);

	retailtest::Mount *mount = retailtest::pureMount();
	if (!mount || !mount->fs)
	{
		retailtest::printSkip("tornado draw: the retail whirlwinds");
		return;
	}
	RetailObjectWorld world(*mount->fs);
	std::string error;
	REQUIRE_MESSAGE(world.load(&error), error);
	std::string iniErrors;
	for (const auto &e : world.report().errors)
	{
		iniErrors += e.file + ": " + e.message + "\n";
	}
	INFO(iniErrors);
	struct Expected
	{
		const char *object, *texture;
		float radius, opacityMaxPercent;
		std::uint32_t rgb;
	};
	const Expected list[] = {
		{ "GaladrielTornado", "EXTornadoGround", 300.0f, 20.0f, 0xC8C8C8u },
		{ "GaladrielTornado02", "EXTornadoGround", 300.0f, 20.0f, 0xC8C8C8u },
		{ "ElrondWhirlwind", "EXWhirlwindGround", 100.0f, 40.0f, 0xFFFFFFu },
		{ "CreateAHeroTornado_Level1", "EXWhirlwindGround", 100.0f, 40.0f, 0xFFFFFFu },
		{ "CreateAHeroTornado_Level2", "EXWhirlwindGround", 100.0f, 40.0f, 0xFFFFFFu },
		{ "CreateAHeroTornado_Level3", "EXWhirlwindGround", 100.0f, 40.0f, 0xFFFFFFu },
	};
	for (const Expected &e : list)
	{
		CAPTURE(std::string(e.object));
		const ThingTemplate *t = world.things().findTemplate(e.object);
		REQUIRE(t != nullptr);
		const W3DTornadoDrawModuleData *d = nullptr;
		for (const auto &n : t->drawModules().nuggets())
		{
			if (const auto *found = dynamic_cast<const W3DTornadoDrawModuleData *>(n.data.get()))
			{
				d = found;
			}
		}
		REQUIRE(d != nullptr);
		CHECK(d->m_decalTemplate.texture == e.texture);
		CHECK(d->m_decalTemplate.style == 0x20u);
		CHECK(d->m_decalTemplate.maxRadius == e.radius);
		CHECK(d->m_decalTemplate.opacityMin == 5.0f * 0.01f); // a percent is the number * 0.01f (0x2F1BA, 0x2EE10)
		CHECK(d->m_decalTemplate.opacityMax == e.opacityMaxPercent * 0.01f);
		CHECK((d->m_decalTemplate.color & 0xFFFFFFu) == e.rgb);
		CHECK(d->m_decalTemplate.onlyVisibleToOwningPlayer);
		CHECK(d->m_decalTemplate.rotationsPerMinute == 0.4f);
		CHECK(d->m_decalTemplate.spiralAcceleration == 1.0f);
		CHECK(d->m_decalCount == 7);
		CHECK(d->m_decalMaxRadius == 300.0f);
	}
}
