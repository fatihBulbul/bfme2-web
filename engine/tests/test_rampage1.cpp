// OpenBFME. GPL-3.0.
// The trolls' rampage and the run off the map on BFME2 1.06 data (AI/AIRampageStates.h, Module/RunOffMapBehavior.h, LiveScripting::enterRampageState).

#include "Common/BuildAssistant.h"
#include "Common/PlayerList.h"
#include "Common/StateHash.h"
#include "Common/Team.h"
#include "GameClient/ClientEvents.h"
#include "GameClient/DrawableManager.h"
#include "GameClient/LiveGame.h"
#include "GameClient/MapCreationHooks.h"
#include "GameClient/MapObjectDrawables.h"
#include "GameEngineDevice/Win32Device/Common/Win32BIGFileSystem.h"
#include "GameLogic/BitFlags.h"
#include "GameLogic/Combat/ObjectWeapons.h"
#include "GameLogic/Economy.h"
#include "GameLogic/EconomySettings.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/GameLogicDispatch.h"
#include "GameLogic/GameMessage.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/UpgradeModuleClasses.h"
#include "GameLogic/Module/UpgradeModules.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/Object/RetailObjectWorld.h"
#include "GameLogic/SimMath.h"
#include "GameLogic/UpgradeCommands.h"
#include "HordeCompleteTestUtil.h"
#include "Libraries/WWVegas/WW3D2/assetmgr.h"
#include "RetailTestMount.h"
#include "doctest.h"
#include <cmath>
#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "GameLogic/AI/AIRampageStates.h"
#include "GameLogic/Combat/CombatNames.h"
#include "GameLogic/Combat/ObjectWeapons.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/AI/AIPathfind.h"
#include "GameLogic/AI/AIWorld.h"
#include "GameLogic/Map/TerrainLogic.h"
#include "GameLogic/Module/ActiveBody.h"

namespace
{
struct RampageWorld
{
	retailtest::Mount *mount = nullptr;
	std::unique_ptr<RetailObjectWorld> world;
	std::string error;
};

RampageWorld &rampageWorld()
{
	static RampageWorld s;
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

struct RampageGame
{
	RampageWorld &sh;
	MapObjectOptions options;
	std::unique_ptr<ArchiveW3DFileSource> source;
	std::unique_ptr<WW3DAssetManager> assets;
	std::unique_ptr<LiveGame> game;
	std::vector<Player *> sides;
	explicit RampageGame(RampageWorld &w) : sh(w)
	{
		std::string err;
		REQUIRE_MESSAGE(MapObjectGameData::load(*sh.mount->fs, options, &err), err);
		REQUIRE_MESSAGE(MapObjectGameData::loadPlayerTemplates(*sh.mount->fs, options, &err), err);
		REQUIRE_MESSAGE(MapCreationHooks::load(*sh.mount->fs, options.creationScripts, &err), err);
		source = std::make_unique<ArchiveW3DFileSource>(*sh.mount->fs);
		assets = std::make_unique<WW3DAssetManager>(*source);
		game = std::make_unique<LiveGame>(*sh.world, *sh.mount->fs, *assets, options);
		LiveGame::Options o;
		o.mapName = "map good celduin";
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

int condition(const char *name) { return CombatNames::modelCondition(name); }
bool status(const Object &o, const char *name) { return o.testStatus((unsigned)CombatNames::status(name)); }

#define REQUIRE_RAMPAGE_WORLD(sh)                                      \
	RampageWorld &sh = rampageWorld();                                 \
	if (!sh.mount || !sh.mount->fs)                                    \
	{                                                                  \
		MESSAGE("SKIP: BFME2_INSTALL not set (retail rampage test)"); \
		return;                                                        \
	}                                                                  \
	REQUIRE_MESSAGE(sh.world, sh.error);                               \
	auto contextScope = sh.world->enterContext()
} // namespace

TEST_CASE("RAMPAGE-106 retail: a really damaged troll goes into a rampage: it takes no orders, swings its rampage weapon and dies when the time is up")
{
	REQUIRE_RAMPAGE_WORLD(sh);
	for (const char *name : { "GoblinCaveTroll", "MordorMountainTroll" })
	{
		CAPTURE(std::string(name));
		RampageGame g(sh);
		Object *troll = g.place(name, 900.0f, 900.0f);
		g.logic().runLogicFrame();
		AIUpdateInterface *ai = troll->getAIUpdateInterface();
		REQUIRE(ai);
		CHECK(ai->combatSettings().rampageTime == 23u); // 4470 ms
		const ObjectID id = troll->getID();
		DamageInfo hit;
		hit.m_input.m_damageType = DAMAGE_UNRESISTABLE;
		hit.m_input.m_amount = troll->getBodyModule()->getMaxHealth() - 5.0f; // ReallyDamaged from 10 of 1500 (gamedata.ini 3164, mountaintroll.ini 1171)
		troll->attemptDamage(hit);
		REQUIRE_FALSE(troll->isEffectivelyDead());
		int wait = 0;
		while (ai->currentStateId() != (unsigned)AI_RAMPAGE && wait++ < 10)
		{
			g.logic().runLogicFrame();
		}
		REQUIRE(ai->currentStateId() == (unsigned)AI_RAMPAGE);
		const unsigned start = g.logic().getFrame();
		CHECK(status(*troll, "RAMPAGING"));
		CHECK(status(*troll, "UNSELECTABLE"));
		CHECK(troll->testModelCondition(condition("WEAPONSET_RAMPAGE")));
		REQUIRE(troll->getWeapons()->currentWeapon());
		const std::string weapon = troll->getWeapons()->currentWeapon()->getTemplate()->m_name;
		// OnTrollCreated's upgrade switches the mountain troll to rock throwing (mountaintroll.ini 1225). It has no set for RAMPAGE with WEAPONSET_TOGGLE_1 (the cave
		// troll has one, cavetroll.ini 1019), so the first of its two equally good sets stays: it drops rocks at its own feet, and each stuns it for a while
		const bool rocks = troll->testModelCondition(condition("WEAPONSET_TOGGLE_1"));
		CHECK(weapon == (rocks && std::string(name) == "MordorMountainTroll" ? "MountainTrollRockThrow" : "MordorCaveTrollRampage"));
		CHECK_FALSE(ai->allowedToRespondToCommand(CMD_FROM_PLAYER, 0));
		CHECK_FALSE(ai->allowedToRespondToCommand(CMD_FROM_SCRIPT, 0));

		// a save made in the rampage continues as the unsaved game does
		std::string err;
		std::vector<std::uint8_t> snapshot, again;
		REQUIRE_MESSAGE(g.logic().saveSnapshot(snapshot, &err), err);
		std::uint64_t hashes[2] = {};
		unsigned died[2] = {};
		int firing[2] = {};
		for (int pass = 0; pass < 2; ++pass)
		{
			CAPTURE(pass);
			if (pass)
			{
				REQUIRE_MESSAGE(g.game->loadSnapshot(snapshot, &err), err);
				REQUIRE_MESSAGE(g.logic().saveSnapshot(again, &err), err);
				CHECK(again == snapshot);
			}
			for (int f = 0; f < 40 && !died[pass]; ++f)
			{
				g.logic().runLogicFrame();
				Object *t = g.logic().findObjectByID(id);
				REQUIRE(t);
				firing[pass] += status(*t, "IS_FIRING_WEAPON");
				if (t->isEffectivelyDead())
				{
					died[pass] = g.logic().getFrame() - start;
					CHECK(t->testModelCondition(condition("CHARGING"))); // 0x34BDF8 sets it
				}
			}
			hashes[pass] = g.logic().computeStateHash();
		}
		CHECK(hashes[0] == hashes[1]);
		CHECK(died[0] >= 23u);
		CHECK(died[0] <= (weapon == "MountainTrollRockThrow" ? 45u : 25u));
		CHECK(firing[0] > 0);
	}
}

// 1.06's only reachable RunOffMapBehavior is the Mumakil's (mumakil.ini 1662: RequiresSpecificTrigger, DieOnMap, waypoint MumakilExit; a map without
// the waypoint takes the point 500 ahead). The two riderless horses that delete themselves are made by no object of a skirmish.
TEST_CASE("RAMPAGE-106 retail: a fleeing Mumakil runs 500 ahead and dies there; the deleting variant removes the object")
{
	REQUIRE_RAMPAGE_WORLD(sh);
	for (const bool die : { true, false })
	{
		CAPTURE(die);
		RampageGame g(sh);
		Object *beast = g.place("MordorMumakil", 1500.0f, 1500.0f);
		g.logic().runLogicFrame();
		const ObjectID id = beast->getID();
		AIUpdateInterface *ai = beast->getAIUpdateInterface();
		REQUIRE(ai);
		REQUIRE(g.logic().terrain()->findWaypointByName("MumakilExit") == nullptr);
		// a spot with a way 500 ahead (it faces + x): without one it dies where it stands
		bool found = false;
		for (float y = 600.0f; y < 3000.0f && !found; y += 200.0f)
		{
			for (float x = 600.0f; x < 3000.0f && !found; x += 200.0f)
			{
				const Coord3D a{ x, y, g.logic().getGroundHeight(x, y) }, b{ x + 500.0f, y, g.logic().getGroundHeight(x + 500.0f, y) };
				if (g.logic().aiWorld()->pathfinder().quickDoesPathExist(ai->adapter(), &a, &b, nullptr))
				{
					found = true;
					beast->setPosition(&a);
				}
			}
		}
		REQUIRE(found);
		const Coord3D from = *beast->getPosition();
		if (die)
		{
			REQUIRE(beast->runOffMapOrDie());
			CHECK(status(*beast, "FLEE_OFF_MAP"));
			CHECK(beast->testModelCondition(condition("RUNNING_OFF_MAP")));
		}
		else
		{
			Coord3D to = from;
			to.x += 200.0f;
			to.z = g.logic().getGroundHeight(to.x, to.y);
			ai->aiMoveToAndDelete(to, CMD_FROM_AI);
		}
		g.logic().runLogicFrame();
		REQUIRE(ai->currentStateId() == (unsigned)(die ? AI_MOVE_TO_POSITION_AND_DIE : AI_MOVE_AND_DELETE));
		Coord3D last = from;
		int f = 0;
		bool dead = false, gone = false;
		for (; f < 300 && !dead && !gone; ++f)
		{
			g.logic().runLogicFrame();
			Object *b = g.logic().findObjectByID(id);
			gone = !b;
			dead = b && b->isEffectivelyDead();
			if (b)
			{
				last = *b->getPosition();
			}
		}
		CHECK(dead == die);
		CHECK(gone == !die);
		const float dx = last.x - from.x, dy = last.y - from.y, d = std::sqrt(dx * dx + dy * dy);
		MESSAGE(std::string(die ? "died" : "deleted") << " after " << f << " frames, " << d << " away");
		CHECK(d > (die ? 440.0f : 140.0f));
		CHECK(d < (die ? 560.0f : 260.0f));
	}
}
