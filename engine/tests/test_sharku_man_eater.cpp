// OpenBFME. GPL-3.0.
// Sharku's Man Eater on BFME2 1.06 data: the grab (WeaponFireSpecialAbilityUpdate, GrabNugget), its ChainedButton (0x451E15) and the release that kills the
// victim and heals the hero (FlingPassengerSpecialAbilityUpdate 0x494FCC, PlayerHealSpecialPower).

#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/Team.h"
#include "GameClient/LiveGame.h"
#include "GameClient/LogicSnapshot.h"
#include "GameClient/MapCreationHooks.h"
#include "GameClient/MapObjectDrawables.h"
#include "GameEngineDevice/Win32Device/Common/Win32BIGFileSystem.h"
#include "GameLogic/Combat/CombatNames.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Map/FireLogicSystem.h"
#include "GameLogic/Map/TerrainLogic.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Module/FlingPassengerSpecialAbilityUpdate.h"
#include "GameLogic/Module/SpecialPowerModules.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/Object/RetailObjectWorld.h"
#include "Libraries/WWVegas/WW3D2/assetmgr.h"
#include "RetailTestMount.h"
#include "doctest.h"

#include <memory>
#include <string>
#include <vector>

namespace
{
struct EaterWorld
{
	retailtest::Mount *mount = nullptr;
	std::unique_ptr<RetailObjectWorld> world;
	std::string error;
};

EaterWorld &eaterWorld()
{
	static EaterWorld s;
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

struct EaterGame
{
	EaterWorld &sh;
	MapObjectOptions options;
	std::unique_ptr<ArchiveW3DFileSource> source;
	std::unique_ptr<WW3DAssetManager> assets;
	std::unique_ptr<LiveGame> game;
	std::vector<Player *> sides;
	explicit EaterGame(EaterWorld &w) : sh(w)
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
	Object *place(const char *name, Player *owner, float x, float y)
	{
		const ThingTemplate *t = sh.world->things().findTemplate(name);
		REQUIRE_MESSAGE(t, name);
		Object *o = logic().newObject(t, owner->getDefaultTeam(), ObjectStatusMaskType{});
		REQUIRE(o);
		Coord3D at{ x, y, logic().getGroundHeight(x, y) };
		o->setPosition(&at);
		return o;
	}
};

} // namespace

TEST_CASE("MANEATER-106 retail: Sharku grabs a soldier, eats them and is healed; a save in the middle goes on the same")
{
	EaterWorld &sh = eaterWorld();
	if (!sh.mount || !sh.mount->fs)
	{
		MESSAGE("SKIP: BFME2_INSTALL not set (retail Man Eater test)");
		return;
	}
	REQUIRE_MESSAGE(sh.world, sh.error);
	auto contextScope = sh.world->enterContext();
	EaterGame g(sh);
	Player *mine = nullptr, *theirs = nullptr;
	for (Player *a : g.sides)
	{
		for (Player *b : g.sides)
		{
			if (!mine && a != b && a->getRelationship(b->getDefaultTeam()) == ENEMIES)
			{
				mine = a;
				theirs = b;
			}
		}
	}
	REQUIRE(mine);
	const float x = 1500.0f, y = 1500.0f;
	Object *hero = g.place("IsengardSharku", mine, x, y);
	const ObjectID heroId = hero->getID();
	Object *victim = g.place("GondorFighter", theirs, x + 15.0f, y);
	const ObjectID victimId = victim->getID();
	g.logic().runLogicFrame();
	hero->giveUpgrade("Upgrade_SharkuManEater");
	g.logic().runLogicFrame();
	const float full = hero->getBodyModule()->getMaxHealth();
	DamageInfo hurt;
	hurt.m_input.m_amount = full * 0.5f;
	hurt.m_input.m_damageType = DAMAGE_UNRESISTABLE;
	hero->attemptDamage(hurt);
	REQUIRE(hero->getBodyModule()->getHealth() < full);
	const SpecialPowerTemplate *grab = TheSpecialPowerStore->findSpecialPowerTemplate("SpecialAbilityIsengardSharkuManEaterGrab");
	REQUIRE(grab);
	REQUIRE(SpecialPowerModules::doSpecialPowerAtObject(*hero, grab, victim, 0, false));
	const auto held = [&]() { return g.logic().findObjectByID(heroId)->getContain()->getContainCount(); };
	const auto health = [&]() { return g.logic().findObjectByID(heroId)->getBodyModule()->getHealth(); };
	const auto frames = [&](int n) {
		for (int f = 0; f < n; ++f)
		{
			g.logic().runLogicFrame();
		}
	};
	frames(7);
	CHECK(held() == 0);
	CHECK(health() < full);
	frames(1); // UnpackTime 933 ms after the approach: the grab, and in the same frame the chained power's initiate, which heals the hero to 100%
	CHECK(held() == 1);
	CHECK(health() == full);
	frames(2);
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
		frames(6);
		CHECK(held() == 1);
		CHECK_FALSE(g.logic().findObjectByID(victimId)->isEffectivelyDead());
		frames(1); // the release: the warhead's ForceKillObjectFilter kills the soldier at once
		CHECK(held() == 0);
		const Object *dead = g.logic().findObjectByID(victimId);
		REQUIRE(dead);
		CHECK(dead->isEffectivelyDead());
		CHECK(dead->testModelCondition(CombatNames::modelCondition("DYING")));
		CHECK(dead->testModelCondition(CombatNames::modelCondition("SPLATTED")));
		frames(5);
		hashes[pass] = g.logic().computeStateHash();
	}
	CHECK(hashes[0] == hashes[1]);
}
