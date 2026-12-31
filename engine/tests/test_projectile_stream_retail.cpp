// OpenBFME. GPL-3.0.
// The real WildFireDrake of the 1.06 data with its FlamethrowerProjectileStream object (firedrake.ini, weapon.ini FireDrakeFlame): the client lives through the
// stream object, whose only draw module (W3DProjectileStreamDraw) the port does not draw, and the stream goes with the drake (1.06 0x2CC4DD, 0x2CC39E).
#include "doctest.h"

#include "HudTestUtil.h"

#include "GameClient/LiveGame.h"
#include "GameLogic/Combat/ObjectWeapons.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ProjectileStreamUpdate.h"
#include "GameLogic/Object/Object.h"

#include <cstdlib>
#include <string>

TEST_CASE("ProjectileStream 1.06 data: WildFireDrake's flame makes one FlamethrowerProjectileStream, which ends with the drake")
{
	if (!hudtest::haveWorld("ProjectileStream 1.06 data") || !std::getenv("OPENBFME_TESTS_BFME2"))
	{
		return;
	}
	hudtest::Rig game(hudtest::shared());
	std::string error;
	const int enemy = game.game->players().findPlayerWithName("Player_2")->getPlayerIndex();
	Object *drake = game.game->createObject("WildFireDrake", game.index(), Coord3D{ 1200.0f, 1200.0f, 0.0f }, 0.0f, &error);
	REQUIRE_MESSAGE(drake != nullptr, error);
	Object *victim = game.game->createObject("BaradDur1", enemy, Coord3D{ 1290.0f, 1200.0f, 0.0f }, 0.0f, &error);
	REQUIRE_MESSAGE(victim != nullptr, error);
	const ObjectID drakeID = drake->getID();
	auto streams = [&](ObjectID &id) {
		int n = 0;
		for (Object *o = game.logic().getFirstObject(); o; o = o->getNextObject())
		{
			if (dynamic_cast<ProjectileStreamUpdate *>(o->findModule("ProjectileStreamUpdate")))
			{
				++n;
				id = o->getID();
			}
		}
		return n;
	};
	auto frame = [&] {
		game.logic().runLogicFrame();
		game.game->refreshClient(200.0, 0.0);
	};
	for (int i = 0; i < 3; ++i)
	{
		frame();
	}
	ObjectID id = INVALID_ID;
	CHECK(streams(id) == 0);
	REQUIRE(drake->getAIUpdateInterface()->aiAttackObject(victim, CMD_FROM_PLAYER));
	for (int i = 0; i < 200 && streams(id) == 0; ++i)
	{
		frame();
	}
	REQUIRE(streams(id) == 1);
	const ObjectID first = id;
	Object *stream = game.logic().findObjectByID(first);
	const ProjectileStreamUpdate *s = dynamic_cast<ProjectileStreamUpdate *>(stream->findModule("ProjectileStreamUpdate"));
	CHECK(s->owningObject() == drakeID);
	CHECK(stream->getControllingPlayer() == drake->getControllingPlayer());
	for (int i = 0; i < 60; ++i)
	{
		frame();
	}
	CHECK(streams(id) == 1);
	CHECK(id == first);
	game.logic().destroyObject(drake);
	frame();
	frame();
	CHECK(game.logic().findObjectByID(drakeID) == nullptr);
	CHECK(streams(id) == 0);
}
