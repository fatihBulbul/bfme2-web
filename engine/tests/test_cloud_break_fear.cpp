// OpenBFME. GPL-3.0.
// CloudBreakSpecialPower on BFME2 1.06 data: 0x4C482B runs 0x4C4582, which gives every object of AttributeModifierAffects (ANY +INFANTRY +CAVALRY +MONSTER -HERO
// ENEMIES) the emotion 5 (UNCONTROLLABLE_FEAR) from the caster for one frame: 0x28EC68(5, caster, 1) -> EmotionTrackerUpdate::PulseEmotion 0x4B0D70.

#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/Team.h"
#include "GameClient/LiveGame.h"
#include "GameClient/MapCreationHooks.h"
#include "GameClient/MapObjectDrawables.h"
#include "GameEngineDevice/Win32Device/Common/Win32BIGFileSystem.h"
#include "GameLogic/Combat/CombatNames.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/EmotionModules.h"
#include "GameLogic/Module/SpellBookPowers.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/Object/RetailObjectWorld.h"
#include "HordeCompleteTestUtil.h"
#include "Libraries/WWVegas/WW3D2/assetmgr.h"
#include "RetailTestMount.h"
#include "doctest.h"

#include <memory>
#include <string>
#include <vector>

TEST_CASE("CLOUDBREAK-106 retail: Cloud Break frightens the enemy's infantry, cavalry and monsters, not the heroes and not the caster's own")
{
	retailtest::Mount *mount = retailtest::pureMount();
	if (!mount || !mount->fs)
	{
		MESSAGE("SKIP: BFME2_INSTALL not set (retail Cloud Break test)");
		return;
	}
	std::string err;
	RetailObjectWorld world(*mount->fs);
	REQUIRE_MESSAGE(world.load(&err), err);
	auto contextScope = world.enterContext();
	MapObjectOptions options;
	REQUIRE_MESSAGE(MapObjectGameData::load(*mount->fs, options, &err), err);
	REQUIRE_MESSAGE(MapObjectGameData::loadPlayerTemplates(*mount->fs, options, &err), err);
	REQUIRE_MESSAGE(MapCreationHooks::load(*mount->fs, options.creationScripts, &err), err);
	ArchiveW3DFileSource source(*mount->fs);
	WW3DAssetManager assets(source);
	LiveGame game(world, *mount->fs, assets, options);
	LiveGame::Options o;
	o.mapName = "map mp fords of isen ii";
	o.seed = 7;
	REQUIRE_MESSAGE(game.load(o, &err), err);
	GameLogic &logic = game.logic();
	Player *mine = nullptr, *theirs = nullptr;
	for (int i = 0; i < logic.players().getPlayerCount(); ++i)
	{
		for (int j = 0; j < logic.players().getPlayerCount(); ++j)
		{
			Player *a = logic.players().getNthPlayer(i), *b = logic.players().getNthPlayer(j);
			if (!mine && a != b && a != logic.players().getNeutralPlayer() && b != logic.players().getNeutralPlayer() && a->getDefaultTeam() && b->getDefaultTeam()
				&& a->getRelationship(b->getDefaultTeam()) == ENEMIES)
			{
				mine = a;
				theirs = b;
			}
		}
	}
	REQUIRE(mine);
	auto place = [&](const char *name, Player *owner, float x, float y) {
		const ThingTemplate *t = world.things().findTemplate(name);
		REQUIRE_MESSAGE(t, name);
		Object *obj = logic.newObject(t, owner->getDefaultTeam(), ObjectStatusMaskType{});
		REQUIRE(obj);
		Coord3D at{ x, y, logic.getGroundHeight(x, y) };
		obj->setPosition(&at);
		testutil::completeHorde(obj);
		return obj;
	};
	Object *book = place("GoodSpellBook", mine, 500.0f, 500.0f);
	Object *enemyHorde = place("GondorFighterHorde", theirs, 1500.0f, 1500.0f);
	Object *enemyRiders = place("GondorKnightHorde", theirs, 1700.0f, 1500.0f);
	Object *enemyTroll = place("MordorMountainTroll", theirs, 1500.0f, 1800.0f);
	Object *enemyHero = place("GondorFaramir", theirs, 1700.0f, 1800.0f);
	Object *ownHorde = place("GondorFighterHorde", mine, 2600.0f, 2600.0f);
	logic.runLogicFrame();
	CloudBreakSpecialPower *power = dynamic_cast<CloudBreakSpecialPower *>(book->findModule("CloudBreakSpecialPower"));
	REQUIRE(power);
	auto asked = [](Object *obj) {
		EmotionTrackerUpdate *t = EmotionTrackerUpdate::of(*obj);
		REQUIRE(t);
		return t->requested(EMOTION_UNCONTROLLABLE_FEAR);
	};
	const int afraid = CombatNames::modelCondition("EMOTION_UNCONTROLLABLY_AFRAID");
	REQUIRE(afraid >= 0);
	CHECK_FALSE(asked(enemyHorde));
	power->doSpecialPowerAtLocation(*book->getPosition(), 0);
	CHECK(asked(enemyHorde));
	CHECK(asked(enemyRiders));
	CHECK(asked(enemyTroll));
	CHECK_FALSE(asked(enemyHero)); // -HERO
	CHECK_FALSE(asked(ownHorde));  // ENEMIES
	// data\ini\emotions.ini: UncontrollableFear_Base runs 15000 ms, 75 logic frames
	auto runs = [](Object *obj) {
		const EmotionNugget *n = EmotionTrackerUpdate::of(*obj)->current();
		return n && n->type() == EMOTION_UNCONTROLLABLE_FEAR;
	};
	int frames = 0;
	logic.runLogicFrame();
	CHECK(runs(enemyHorde));
	CHECK(runs(enemyRiders));
	CHECK(enemyHorde->testModelCondition(afraid));
	CHECK_FALSE(runs(enemyHero));
	CHECK_FALSE(runs(ownHorde));
	while (runs(enemyHorde) && frames < 200)
	{
		logic.runLogicFrame();
		++frames;
	}
	CHECK(frames == 75);
	CHECK_FALSE(enemyHorde->testModelCondition(afraid));
}
