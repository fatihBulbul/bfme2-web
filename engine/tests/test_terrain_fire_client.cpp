// OpenBFME. GPL-3.0.
// The drawing of the burning ground (FIRELOGIC-106): the GPU_TERRAINFIRE storage (BFME2 1.06 0x3B04A8, 0x3B07B8, 0x3B0869) and W3DFire's two systems and
// scorches (GameClient/TerrainFireClient.h, 0x9873C / 0x98894). Expected values are derived by hand from those functions and the INI text.

#include "FxTestUtil.h"

#include "GameClient/FXPlayback.h"
#include "GameClient/ParticleDraw.h"
#include "GameClient/TerrainFireClient.h"
#include "GameLogic/Object/RetailObjectWorld.h"
#include "RetailTestMount.h"

using namespace FXParticleSystem;
using namespace fxtest;

namespace
{
std::string fireText(const char *chance, const char *burst, const char *life)
{
	return std::string("FXParticleSystem Fire\n  System\n    Type = GPU_TERRAINFIRE\n    Priority = ALWAYS_RENDER\n    ParticleName = Fire.tga\n    Size = 5 20\n    BurstCount = ") + burst +
		"\n    BurstDelay = 2 2\n    Lifetime = " + life + "\n  End\n  EmissionVolume = TerrainFireEmission\n    CellEmissionChance = " + chance +
		"\n    Xoffset = 1 1\n    Yoffset = -2 -2\n    Zoffset = 4 4\n  End\n  EmissionVelocity = OrthoEmissionVelocity\n    Z = 0.5 0.5\n  End\n  Draw = GpuDraw\n  End\nEnd\n";
}

struct FireWorldStub : FXPlaybackWorld
{
	std::vector<std::pair<int, int>> burning;
	std::uint32_t logicFrame() const override { return 1; }
	float groundHeight(float, float) override { return 50.0f; }
	bool isWater(float, float) override { return false; }
	int shroudStatusAt(const Coord3D &) override { return 0; }
	bool objectShroudedForLocalPlayer(const FXObject &) override { return false; }
	ParticleAttachInfo attachedDrawable(std::uint32_t, const std::string &) override { return ParticleAttachInfo(); }
	ParticleAttachInfo attachedObject(std::uint32_t, const std::string &, int) override { return ParticleAttachInfo(); }
	bool boneWorldMatrix(const FXObject &, const std::string &, Matrix3D &) override { return false; }
	std::vector<FXBoneTransform> boneWorldTransforms(const FXObject &, const std::string &, int, int) override { return {}; }
	bool playSound(const std::string &, const Coord3D *, int) override { return false; }
	int mapWeather() const override { return 0; }
	const std::vector<std::pair<int, int>> &burningPoints() const override { return burning; }
};
} // namespace

TEST_CASE("FIRELOGIC-106: a terrain fire system emits over the burning points in order, on the ground, and draws them")
{
	Sim sim(fireText("1", "1 1", "3 3"));
	sim.env.ground = 7.0f;
	sim.env.burning = { { 105, 205 }, { 115, 205 }, { 125, 215 } };
	sim.env.shroudedFromX = 120.0f;
	const ParticleSystemID id = sim.spawn("Fire");
	sim.step();
	const ParticleSystem *s = sim.mgr->findParticleSystemByID(id);
	REQUIRE(s);
	CHECK(s->terrainFireSlots() == 9u); // 3 per burning point
	REQUIRE(s->terrainFire().size() == 2u); // the third point is shrouded
	const ParticleSystem::TerrainFireParticle &p = s->terrainFire()[1];
	CHECK(p.pos.x == 116.0f);
	CHECK(p.pos.y == 203.0f);
	CHECK(p.pos.z == 11.0f);
	CHECK(p.vel.z == 0.5f);
	CHECK(p.lifetime == 3.0f);
	CHECK(p.expiry == p.birth + 3.0f);
	CHECK(sim.mgr->particleCount() == 0u); // no particle objects
	CHECK(sim.mgr->unverified().empty());

	ParticleDrawBuilder builder(sim.env.rng);
	const std::vector<DrawBatch> batches = builder.build(*sim.mgr, DrawCamera());
	REQUIRE(batches.size() == 1u);
	CHECK(batches[0].kind == DrawBatch::GPU);
	CHECK(batches[0].texture == "Fire.tga");
	REQUIRE(batches[0].gpu.size() == 2u);
	CHECK(batches[0].gpu[1].x == 116.0f);
	CHECK(batches[0].gpu[1].z == 11.0f);
	CHECK(batches[0].gpu[1].life == 3.0f);

	// the fire is out: no new flames, and the old ones go when their time is over
	sim.env.burning.clear();
	for (int i = 0; i < 6; ++i)
	{
		sim.step();
	}
	CHECK(sim.mgr->findParticleSystemByID(id)->terrainFire().empty());
}

TEST_CASE("FIRELOGIC-106: CellEmissionChance and the slots limit the flames")
{
	{
		Sim sim(fireText("0", "2 2", "30 30"));
		sim.env.burning = { { 5, 5 }, { 15, 5 } };
		const ParticleSystemID id = sim.spawn("Fire");
		sim.step();
		CHECK(sim.mgr->findParticleSystemByID(id)->terrainFire().empty()); // a draw above the chance passes the point
	}
	{
		// made before anything burnt: 0x80 slots, however large the fire becomes
		Sim sim(fireText("1", "2 2", "30 30"));
		const ParticleSystemID id = sim.spawn("Fire");
		for (int i = 0; i < 100; ++i)
		{
			sim.env.burning.emplace_back(i * 10 + 5, 5);
		}
		sim.step();
		const ParticleSystem *s = sim.mgr->findParticleSystemByID(id);
		CHECK(s->terrainFireSlots() == 128u);
		REQUIRE(s->terrainFire().size() == 128u);
		CHECK(s->terrainFire()[99].pos.x == 996.0f);
		CHECK(s->terrainFire()[100].pos.x == 6.0f); // the second pass of the burst starts again
	}
	{
		Sim sim(fireText("1", "1 1", "30 30"));
		sim.env.burning.assign(1000, { 5, 5 });
		CHECK(sim.mgr->findParticleSystemByID(sim.spawn("Fire"))->terrainFireSlots() == 0x800u);
	}
}

TEST_CASE("FIRELOGIC-106 retail: Data\\INI\\Fire.ini's flames, its smoke above EffectsLOD 1, and its scorches")
{
	retailtest::Mount *m = retailtest::pureMount();
	if (!m || !m->fs || !retailtest::bfme2Only())
	{
		retailtest::printSkip("FIRELOGIC-106 retail: the flames");
		return;
	}
	RetailObjectWorld objects(*m->fs);
	std::string error;
	REQUIRE_MESSAGE(objects.load(&error), error);
	FireSetting setting = objects.fireSetting().active();
	CHECK(setting.terrainFireSystem == "GpuTerrainFire");
	CHECK(setting.terrainSmokeSystem == "GpuTerrainSmoke");
	CHECK(!setting.enableScorches);

	FireWorldStub world;
	world.burning = { { 105, 105 }, { 115, 105 } };
	for (int lod : { 1, 2 })
	{
		FXPlayback fx(*m->fs, RandomAlgorithm::RotWK_GameDat_LCG);
		REQUIRE(fx.loadRetailData().empty());
		fx.setWorld(&world);
		TerrainFireClient fire;
		fire.setSetting(setting);
		fire.setEffectsLOD(lod);
		bool flames = false, smoke = false;
		for (int i = 0; i < 200; ++i)
		{
			fire.update(fx, world.burning, false);
			fx.step();
			const ParticleSystem *f = fx.particles().findParticleSystemByID(fire.fireSystem());
			REQUIRE(f);
			flames = flames || !f->terrainFire().empty();
			const ParticleSystem *k = fx.particles().findParticleSystemByID(fire.smokeSystem());
			CHECK((k != nullptr) == (lod == 2));
			smoke = smoke || (k && !k->terrainFire().empty());
		}
		CHECK(flames);
		CHECK(smoke == (lod == 2));
		CHECK(fx.scorches().entries().empty()); // EnableScorches = No
		fire.destroyParticleSystems(fx);
		CHECK(fire.fireSystem() == INVALID_PARTICLE_SYSTEM_ID);
		fx.setWorld(nullptr);
	}
	// a map.ini may switch them on
	setting.enableScorches = true;
	setting.scorchIntensity = 2.0f; // every point
	FXPlayback fx(*m->fs, RandomAlgorithm::RotWK_GameDat_LCG);
	REQUIRE(fx.loadRetailData().empty());
	fx.setWorld(&world);
	TerrainFireClient fire;
	fire.setSetting(setting);
	fx.step();
	fire.update(fx, world.burning, true);
	REQUIRE(fx.scorches().entries().size() == 2u);
	fire.update(fx, world.burning, true); // not before ScorchFrequency has passed
	CHECK(fx.scorches().entries().size() == 2u);
	fx.setWorld(nullptr);
}
