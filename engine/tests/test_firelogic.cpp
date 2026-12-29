// OpenBFME. GPL-3.0.
// The burning ground (Map/FireLogicSystem.h) on BFME2 1.06 data: data\ini\firelogicsystem.ini, the weapons' FireLogicNugget, the damage, the spread, the
// burning out, the path search around it, the castle's bare ground, and a save made in the middle of a fire.

#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/StateHash.h"
#include "Common/Team.h"
#include "GameClient/FireSetting.h"
#include "GameClient/LiveGame.h"
#include "GameClient/LogicSnapshot.h"
#include "GameClient/MapCreationHooks.h"
#include "GameClient/MapObjectDrawables.h"
#include "GameEngineDevice/W3DDevice/GameClient/W3DTaintMask.h"
#include "GameEngineDevice/Win32Device/Common/Win32BIGFileSystem.h"
#include "GameLogic/AI/AIPathfind.h"
#include "GameLogic/AI/AIWorld.h"
#include "GameLogic/Combat/CombatNames.h"
#include "GameLogic/Combat/ObjectWeapons.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Map/FireLogicSystem.h"
#include "GameLogic/Map/TerrainLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Module/AttachUpdate.h"
#include "GameLogic/Module/OilSpillUpdate.h"
#include "GameLogic/Module/SpecialPowerModules.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/Object/RetailObjectWorld.h"
#include "Libraries/WWVegas/WW3D2/assetmgr.h"
#include "RetailTestMount.h"
#include "doctest.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace
{
struct FireWorld
{
	retailtest::Mount *mount = nullptr;
	std::unique_ptr<RetailObjectWorld> world;
	std::string error;
};

FireWorld &fireWorld()
{
	static FireWorld s;
	static bool built = false;
	if (!built)
	{
		built = true;
		s.mount = retailtest::pureMount();
		if (s.mount && s.mount->fs)
		{
			s.world = std::make_unique<RetailObjectWorld>(*s.mount->fs);
			if (!s.world->load(&s.error))
			{
				s.world.reset();
			}
		}
	}
	return s;
}

struct FireGame
{
	FireWorld &sh;
	MapObjectOptions options;
	std::unique_ptr<ArchiveW3DFileSource> source;
	std::unique_ptr<WW3DAssetManager> assets;
	std::unique_ptr<LiveGame> game;
	std::vector<Player *> sides;
	explicit FireGame(FireWorld &w) : sh(w)
	{
		std::string err;
		REQUIRE_MESSAGE(MapObjectGameData::load(*sh.mount->fs, options, &err), err);
		REQUIRE_MESSAGE(MapObjectGameData::loadPlayerTemplates(*sh.mount->fs, options, &err), err);
		REQUIRE_MESSAGE(MapCreationHooks::load(*sh.mount->fs, options.creationScripts, &err), err);
		source = std::make_unique<ArchiveW3DFileSource>(*sh.mount->fs);
		assets = std::make_unique<WW3DAssetManager>(*source);
		game = std::make_unique<LiveGame>(*sh.world, *sh.mount->fs, *assets, options);
		LiveGame::Options o;
		o.mapName = "map mp fords of isen ii";
		o.seed = 7;
		REQUIRE_MESSAGE(game->load(o, &err), err);
		for (int i = 0; i < logic().players().getPlayerCount(); ++i)
		{
			Player *p = logic().players().getNthPlayer(i);
			if (p && p->getDefaultTeam() && p != logic().players().getNeutralPlayer())
			{
				sides.push_back(p);
			}
		}
		REQUIRE(sides.size() > 0);
	}
	GameLogic &logic() { return game->logic(); }
	Object *place(const char *name, float x, float y)
	{
		const ThingTemplate *t = sh.world->things().findTemplate(name);
		REQUIRE_MESSAGE(t, name);
		Object *o = logic().newObject(t, sides[0]->getDefaultTeam(), ObjectStatusMaskType{});
		REQUIRE(o);
		Coord3D at{ x, y, logic().getGroundHeight(x, y) };
		o->setPosition(&at);
		return o;
	}
};

// the middle of a free square of grass, `half` cells to each side: full of fuel, nothing standing on it
bool findGrass(FireLogicSystem &fire, int half, int &ox, int &oy)
{
	for (int x = 40 + half; x + half + 40 < fire.rows(); x += 4)
	{
		for (int y = 40 + half; y + half + 40 < fire.cols(); y += 4)
		{
			bool ok = true;
			for (int i = -half; i <= half && ok; ++i)
			{
				for (int j = -half; j <= half && ok; ++j)
				{
					const FireLogicSystem::Cell *c = fire.cellAt(x + i, y + j);
					ok = c && c->fuel == 100 && c->maxRate == 20 && c->objects < 0 && c->trees < 0;
				}
			}
			if (ok)
			{
				ox = x;
				oy = y;
				return true;
			}
		}
	}
	return false;
}

const WeaponTemplate *weapon(const char *name)
{
	const WeaponTemplate *t = TheWeaponStore->findWeaponTemplate(name);
	REQUIRE_MESSAGE(t, name);
	return t;
}

#define REQUIRE_FIRE_WORLD(sh)                                      \
	FireWorld &sh = fireWorld();                                    \
	if (!sh.mount || !sh.mount->fs)                                 \
	{                                                               \
		MESSAGE("SKIP: BFME2_INSTALL not set (retail fire test)"); \
		return;                                                     \
	}                                                               \
	REQUIRE_MESSAGE(sh.world, sh.error);                            \
	auto contextScope = sh.world->enterContext()
} // namespace

TEST_CASE("FIRELOGIC-106 retail: firelogicsystem.ini and the grid of a map")
{
	REQUIRE_FIRE_WORLD(sh);
	FireGame g(sh);
	FireLogicSystem &fire = g.logic().fire();
	const FireLogicSystem::Settings &s = fire.settings();
	CHECK(s.maxCellsBurning == 1000);
	const std::uint32_t want[4][4] = { { 0, 0, 0, 0 }, { 100, 20, 4, 10 }, { 500, 100, 1, 2 }, { 500, 500, 5, 0 } }; // fuel, max rate, decay, resistance
	for (int t = 0; t < 4; ++t)
	{
		CAPTURE(t);
		CHECK(s.types[t].fuel == want[t][0]);
		CHECK(s.types[t].maxBurnRate == want[t][1]);
		CHECK(s.types[t].decay == want[t][2]);
		CHECK(s.types[t].resistance == want[t][3]);
	}
	REQUIRE(fire.hasGrid());
	CHECK_FALSE(fire.anyBurning());
	CHECK_FALSE(fire.everIgnited());
	int x = 0, y = 0;
	CHECK(findGrass(fire, 6, x, y));
	for (int f = 0; f < 5; ++f)
	{
		g.logic().runLogicFrame();
	}
	CHECK_FALSE(fire.everIgnited());
}

// S-5261: the colour the ground is multiplied by at the 40-unit cell around (x, y) of the fire grid
std::uint32_t groundTexel(FireGame &g, int x, int y)
{
	const auto view = Build_Taint_View(g.logic().taint(), g.logic().fire(), nullptr);
	std::vector<std::uint32_t> texels;
	int w = 0, h = 0;
	W3DTaintMask::build(*view, g.sh.world->fireSetting().active(), 0, texels, w, h);
	return texels[(size_t)(y / 4 + 1) * (size_t)w + (size_t)(x / 4 + 1)];
}

TEST_CASE("FIRELOGIC-106 retail: a flaming shot sets the grass on fire, the fire hurts who stands in it and goes out")
{
	REQUIRE_FIRE_WORLD(sh);
	// the catapult's and the trebuchet's burn rate is 3: below the grass's own decay of 4, so the grass only flares up for the rest of the grid's round; the
	// dwarven oil casks and the dragon strike add fuel and a rate of 20
	const std::pair<const char *, bool> shots[] = { { "DwarvenCatapultFlamingShotWarhead", false }, { "GondorTrebuchetRockWarheadFlaming", false }, { "DwarvenFortressOilCasksWeapon", true },
		{ "DragonStrikeStrafeWeapon", true } };
	for (const std::pair<const char *, bool> &row : shots)
	{
		const char *const shot = row.first;
		const bool hurts = row.second;
		CAPTURE(std::string(shot));
		FireGame g(sh);
		FireLogicSystem &fire = g.logic().fire();
		int x = 0, y = 0;
		REQUIRE(findGrass(fire, 8, x, y));
		const float wx = (float)x * 10.0f + 5.0f, wy = (float)y * 10.0f + 5.0f;
		const Coord3D at{ wx, wy, g.logic().getGroundHeight(wx, wy) };
		Object *shooter = g.place("GondorFighter", wx - 300.0f, wy);
		g.logic().runLogicFrame();
		ObjectWeapons::createAndFireTempWeapon(weapon(shot), shooter, at);
		int lit = 0;
		std::set<std::pair<int, int>> cells;
		for (int f = 0; f < 4 && !fire.anyBurning(); ++f)
		{
			g.logic().runLogicFrame();
		}
		lit = fire.burningCells();
		CHECK(lit > 0);
		CHECK(fire.isBurning(x, y));
		// one who walks in afterwards burns
		Object *victim = g.place("GondorFighter", wx, wy);
		const float full = victim->getBodyModule()->getHealth();
		const ObjectID vid = victim->getID();
		float least = full;
		std::uint32_t burning = 0;
		int most = lit, f = 0;
		for (; f < 2000 && fire.anyBurning(); ++f)
		{
			g.logic().runLogicFrame();
			most = std::max(most, fire.burningCells());
			if (f == 20)
			{
				burning = groundTexel(g, x, y);
			}
			if (Object *v = g.logic().findObjectByID(vid))
			{
				least = std::min(least, v->getBodyModule()->getHealth());
			}
		}
		MESSAGE(std::string(shot) << ": lit " << lit << ", most " << most << " cells, out after " << f << " frames, health " << full << " -> " << least);
		CHECK(f < 2000);
		CHECK((least < full) == hurts);
		CHECK((f <= 10) == !hurts);
		CHECK(fire.everIgnited());
		CHECK(burning == (hurts ? 0x80CCB299u : 0u)); // FuelIndicatorColor (0.8, 0.7, 0.6) while it burns; the flare is out by then
		CHECK(groundTexel(g, x, y) == 0x80333333u);           // BurntTerrainColor
	}
}

TEST_CASE("FIRELOGIC-106 retail: units go around the fire")
{
	REQUIRE_FIRE_WORLD(sh);
	FireGame g(sh);
	FireLogicSystem &fire = g.logic().fire();
	int x = 0, y = 0;
	REQUIRE(findGrass(fire, 12, x, y));
	const float wx = (float)x * 10.0f + 5.0f, wy = (float)y * 10.0f + 5.0f;
	Object *unit = g.place("GondorFighter", wx - 110.0f, wy);
	g.logic().runLogicFrame();
	AIUpdateInterface *ai = unit->getAIUpdateInterface();
	REQUIRE(ai);
	Pathfinder &pf = g.logic().aiWorld()->pathfinder();
	const Coord3D a = *unit->getPosition(), b{ wx + 110.0f, wy, g.logic().getGroundHeight(wx + 110.0f, wy) };
	const unsigned surfaces = ai->locomotorInfo().validSurfaces;
	CHECK(pf.isLinePassable(&ai->adapter(), surfaces, LAYER_GROUND, a, b, false, false));
	fire.changeBurnRateInArea(Coord3D{ wx, wy, 0.0f }, 40.0f, 15, false);
	REQUIRE(fire.isBurning(x, y));
	CHECK_FALSE(pf.isLinePassable(&ai->adapter(), surfaces, LAYER_GROUND, a, b, false, false));
	bool partial = false;
	std::unique_ptr<Path> path(pf.findPath(&ai->adapter(), ai->locomotorInfo(), &a, &b, &partial));
	REQUIRE(path);
	float widest = 0.0f;
	for (const PathNode *n = path->getFirstNode(); n; n = n->getNext())
	{
		widest = std::max(widest, std::fabs(n->getPosition()->y - wy));
		CHECK_FALSE(fire.isBurningAt(n->getPosition()->x, n->getPosition()->y));
	}
	CHECK(widest > 30.0f);
}

TEST_CASE("FIRELOGIC-106 retail: a castle's ground has no fuel")
{
	REQUIRE_FIRE_WORLD(sh);
	FireGame g(sh);
	FireLogicSystem &fire = g.logic().fire();
	int x = 0, y = 0;
	REQUIRE(findGrass(fire, 12, x, y));
	fire.changeFuelInArea(Coord3D{ (float)x * 10.0f, (float)y * 10.0f, 0.0f }, 60.0f, INT_MIN, 0, 0, 0, false);
	CHECK(fire.cellAt(x, y)->fuel == 0);
	CHECK(fire.cellAt(x + 5, y)->fuel == 0);
	CHECK(fire.cellAt(x + 8, y)->fuel == 100);
	fire.changeBurnRateInArea(Coord3D{ (float)x * 10.0f, (float)y * 10.0f, 0.0f }, 30.0f, 15, false);
	for (int f = 0; f < 12; ++f)
	{
		g.logic().runLogicFrame();
	}
	CHECK_FALSE(fire.isBurning(x, y));
}

TEST_CASE("FIRELOGIC-106 retail: a save made in the fire goes on as the unsaved game does")
{
	REQUIRE_FIRE_WORLD(sh);
	FireGame g(sh);
	FireLogicSystem &fire = g.logic().fire();
	int x = 0, y = 0;
	REQUIRE(findGrass(fire, 10, x, y));
	const float wx = (float)x * 10.0f + 5.0f, wy = (float)y * 10.0f + 5.0f;
	const ObjectID vid = g.place("GondorFighter", wx + 20.0f, wy)->getID();
	g.logic().runLogicFrame();
	const std::uint64_t cold = g.logic().computeStateHash();
	fire.changeBurnRateInArea(Coord3D{ wx, wy, 0.0f }, 40.0f, 18, false);
	CHECK(g.logic().computeStateHash() != cold);
	for (int f = 0; f < 6; ++f)
	{
		g.logic().runLogicFrame();
	}
	REQUIRE(fire.anyBurning());
	std::string err;
	std::vector<std::uint8_t> snapshot, again;
	REQUIRE_MESSAGE(g.logic().saveSnapshot(snapshot, &err), err);
	std::uint64_t hashes[2][3] = {};
	int burning[2][3] = {};
	float health[2] = {};
	for (int pass = 0; pass < 2; ++pass)
	{
		CAPTURE(pass);
		if (pass)
		{
			REQUIRE_MESSAGE(g.game->loadSnapshot(snapshot, &err), err);
			REQUIRE_MESSAGE(g.logic().saveSnapshot(again, &err), err);
			CHECK(again == snapshot);
		}
		for (int k = 0; k < 3; ++k)
		{
			hashes[pass][k] = g.logic().computeStateHash();
			burning[pass][k] = g.logic().fire().burningCells();
			for (int f = 0; f < 15; ++f)
			{
				g.logic().runLogicFrame();
			}
		}
		const Object *v = g.logic().findObjectByID(vid);
		health[pass] = v ? v->getBodyModule()->getHealth() : -1.0f;
	}
	for (int k = 0; k < 3; ++k)
	{
		CAPTURE(k);
		CHECK(hashes[0][k] == hashes[1][k]);
		CHECK(burning[0][k] == burning[1][k]);
	}
	CHECK(burning[0][0] > 0);
	CHECK(health[0] == health[1]);
}

TEST_CASE("OILSPILL-106 retail: Spill Oil lays a trail behind the hero, Ignite sets it on fire")
{
	REQUIRE_FIRE_WORLD(sh);
	FireGame g(sh);
	FireLogicSystem &fire = g.logic().fire();
	int x = 0, y = 0;
	REQUIRE(findGrass(fire, 10, x, y));
	const float wx = (float)x * 10.0f + 5.0f, wy = (float)y * 10.0f + 5.0f;
	Object *hero = g.place("CreateAHero", wx - 80.0f, wy);
	const ObjectID heroId = hero->getID();
	g.logic().runLogicFrame();
	hero->giveUpgrade("Upgrade_CreateAHeroOilFire_Level1");
	const auto power = [&](const char *name) {
		const SpecialPowerTemplate *t = TheSpecialPowerStore->findSpecialPowerTemplate(name);
		REQUIRE_MESSAGE(t, name);
		SpecialPowerModuleInterface *m = SpecialPowerModules::findModule(*g.logic().findObjectByID(heroId), t);
		REQUIRE_MESSAGE(m, name);
		return m;
	};
	const auto find = [&](const char *name, std::vector<Object *> &out) {
		out.clear();
		for (Object *o = g.logic().getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getTemplate()->getName() == name && !o->isEffectivelyDead())
			{
				out.push_back(o);
			}
		}
	};
	g.logic().runLogicFrame();
	power("SpecialAbilityCreateAHeroOilFire_Level1")->doSpecialPower(0);
	for (int f = 0; f < 4; ++f)
	{
		g.logic().runLogicFrame();
	}
	std::vector<Object *> found;
	find("CreateAHeroOilDrum_Level1", found);
	REQUIRE(found.size() == 1);
	const ObjectID drumId = found[0]->getID();
	const auto spill = [&]() { return dynamic_cast<OilSpillUpdate *>(g.logic().findObjectByID(drumId)->findModule("OilSpillUpdate")); };
	REQUIRE(spill());
	CHECK(spill()->points().size() == 1); // the first one at once, none while the hero stands
	const auto carry = [&](float to) {
		const Coord3D at{ to, wy, g.logic().getGroundHeight(to, wy) };
		g.logic().findObjectByID(heroId)->setPosition(&at);
		g.logic().runLogicFrame();
		g.logic().runLogicFrame();
	};
	// IgnitionWeaponSpacing 20: 15 is too near, 30 lays one, and each 30 one more
	carry(wx - 65.0f);
	CHECK(spill()->points().size() == 1);
	carry(wx - 50.0f);
	CHECK(spill()->points().size() == 2);
	CHECK(spill()->points().back().x == wx - 50.0f);
	CHECK_FALSE(fire.anyBurning());

	// a save made with the trail half laid goes on as the unsaved game does
	std::string err;
	std::vector<std::uint8_t> snapshot, again;
	REQUIRE_MESSAGE(g.logic().saveSnapshot(snapshot, &err), err);
	std::uint64_t hashes[2] = {};
	for (int pass = 0; pass < 2; ++pass)
	{
		CAPTURE(pass);
		if (pass)
		{
			REQUIRE_MESSAGE(g.game->loadSnapshot(snapshot, &err), err);
			REQUIRE_MESSAGE(g.logic().saveSnapshot(again, &err), err);
			CHECK(again == snapshot);
		}
		REQUIRE(spill());
		for (float to = wx - 20.0f; to < wx + 50.0f; to += 30.0f)
		{
			carry(to);
		}
		CHECK(spill()->points().size() == 5);
		find("CreateAHeroBreadCrumb_Level1", found);
		CHECK(found.size() == 5);
		for (const Object *crumb : found)
		{
			CHECK(crumb->getControllingPlayer() == g.logic().findObjectByID(heroId)->getControllingPlayer());
		}
		// "Ignite" (UnpackTime 2000 ms) kills every breadcrumb of the map, and their death weapon raises the burn rate
		power("SpecialAbilityCreateAHeroIgniteOil_Level1")->doSpecialPower(0);
		int most = 0;
		for (int f = 0; f < 40; ++f)
		{
			g.logic().runLogicFrame();
			most = std::max(most, fire.burningCells());
		}
		find("CreateAHeroBreadCrumb_Level1", found);
		CHECK(found.empty());
		CHECK(most == 165);
		hashes[pass] = g.logic().computeStateHash();
	}
	CHECK(hashes[0] == hashes[1]);
}
