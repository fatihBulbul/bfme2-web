// OpenBFME. GPL-3.0.
// ProjectileStreamUpdate and the weapon that owns the stream (BFME2 1.06 0x33EE25 .. 0x33F11F, 0x2CC4DD, 0x509946, 0x2CC39E). The weapon's numbers are
// FireDrakeFlame's in the 1.06 weapon.ini / gamedata.ini, the stream object is FlamethrowerProjectileStream's logic part (firedrake.ini).
#include "doctest.h"
#include "CombatTestUtil.h"
#include "Common/XferLoad.h"
#include "Common/XferSave.h"
#include "GameLogic/Module/ProjectileStreamUpdate.h"
#include "GameLogic/Object/Object.h"

namespace
{
const char kStreamIni[] =
	"Object TestFlameStream\n"
	"  KindOf = INERT\n"
	"  Behavior = ProjectileStreamUpdate ModuleTag_02\n"
	"  End\n"
	"End\n"
	"Weapon TestFlameWarhead\n"
	"  DamageNugget\n"
	"    Damage = 1\n"
	"    Radius = 0\n"
	"    DamageType = FLAME\n"
	"    DeathType = NORMAL\n"
	"  End\n"
	"End\n"
	"Weapon TestDrakeFlame\n"
	"  AttackRange = 100\n"
	"  WeaponSpeed = 100\n"
	"  MinWeaponSpeed = 85\n"
	"  MaxWeaponSpeed = 115\n"
	"  ScaleWeaponSpeed = No\n"
	"  DelayBetweenShots = 3000\n"
	"  FiringDuration = 1400\n"
	"  ClipSize = 1\n"
	"  AutoReloadsClip = Yes\n"
	"  AutoReloadWhenIdle = 1\n"
	"  ClipReloadTime = 2000\n"
	"  ProjectileStreamName = TestFlameStream\n"
	"  ProjectileNugget\n"
	"    ProjectileTemplateName = Arrow\n"
	"    WarheadTemplateName = TestFlameWarhead\n"
	"  End\n"
	"End\n"
	"Object TestDrake\n"
	"  KindOf = MONSTER SELECTABLE CAN_ATTACK\n"
	"  VisionRange = 250\n"
	"  Geometry = CYLINDER\n"
	"  GeometryMajorRadius = 8\n"
	"  GeometryMinorRadius = 8\n"
	"  GeometryHeight = 20\n"
	"  WeaponSet\n"
	"    Conditions = None\n"
	"    Weapon = PRIMARY TestDrakeFlame\n"
	"  End\n"
	"  Body = ActiveBody ModuleTag_Body\n"
	"    MaxHealth = 1000\n"
	"  End\n"
	"  Behavior = AIUpdateInterface ModuleTag_AI\n"
	"  End\n"
	"  Behavior = DestroyDie ModuleTag_Destroy\n"
	"  End\n"
	"  LocomotorSet\n"
	"    Locomotor = WalkerLoco\n"
	"    Condition = SET_NORMAL\n"
	"    Speed = 55\n"
	"  End\n"
	"End\n"
	"Object TestStreamVictim\n"
	"  KindOf = STRUCTURE SELECTABLE IMMOBILE\n"
	"  Geometry = CYLINDER\n"
	"  GeometryMajorRadius = 8\n"
	"  GeometryMinorRadius = 8\n"
	"  GeometryHeight = 20\n"
	"  Body = ActiveBody ModuleTag_Body\n"
	"    MaxHealth = 100000\n"
	"  End\n"
	"End\n";

bool logicPosition(const Object &o, Coord3D &p)
{
	p = *o.getPosition();
	return true;
}
ProjectileStreamUpdate *streamOf(Object *o) { return o ? dynamic_cast<ProjectileStreamUpdate *>(o->findModule("ProjectileStreamUpdate")) : nullptr; }
}

TEST_CASE("ProjectileStreamUpdate: the ring of projectiles, the empty entry between targets, the front cull and the end (1.06 0x33EEE2, 0x33F090, 0x33F11F)")
{
	combattest::CombatWorld world;
	const std::string err = world.w.load(kStreamIni, INI_LOAD_OVERWRITE, "stream.ini");
	REQUIRE_MESSAGE(err.empty(), err);
	Object *stream = world.unit("TestFlameStream", 'A', 100.0f, 100.0f);
	ProjectileStreamUpdate *s = streamOf(stream);
	REQUIRE(s != nullptr);
	const ObjectID streamID = stream->getID();
	Object *owner = world.unit("TestStreamVictim", 'A', 100.0f, 100.0f);
	Object *v1 = world.unit("TestStreamVictim", 'B', 150.0f, 100.0f);
	Object *v2 = world.unit("TestStreamVictim", 'B', 150.0f, 200.0f);
	Object *p[4] = {};
	for (int i = 0; i < 4; ++i)
	{
		p[i] = world.unit("TestStreamVictim", 'A', 300.0f + 20.0f * (float)i, 300.0f);
	}
	CHECK(s->nextFreeIndex() == 0);
	CHECK(s->owningObject() == INVALID_ID);
	s->addProjectile(owner->getID(), p[0]->getID(), v1->getID(), v1->getPosition());
	CHECK(s->nextFreeIndex() == 2); // the first victim is new too: one empty entry, then the projectile
	CHECK(s->owningObject() == owner->getID());
	s->addProjectile(owner->getID(), p[1]->getID(), v1->getID(), v1->getPosition());
	CHECK(s->nextFreeIndex() == 3);
	s->addProjectile(owner->getID(), p[2]->getID(), v2->getID(), v2->getPosition());
	CHECK(s->nextFreeIndex() == 5);
	CHECK(s->targetObject() == v2->getID());
	CHECK(s->update() == UPDATE_SLEEP_NONE);
	CHECK(s->firstValidIndex() == 1); // the leading empty entry left
	std::vector<Coord3D> pts = s->getAllPoints(logicPosition);
	REQUIRE(pts.size() == 4u);
	CHECK(pts[0].x == p[0]->getPosition()->x);
	CHECK(pts[1].x == p[1]->getPosition()->x);
	CHECK((pts[2].x == 0.0f && pts[2].y == 0.0f && pts[2].z == 0.0f));
	CHECK(pts[3].x == p[2]->getPosition()->x);

	// a position target: a new position is a new target, the same one is not
	const Coord3D at{ 10.0f, 20.0f, 0.0f };
	s->addProjectile(owner->getID(), p[3]->getID(), INVALID_ID, &at);
	CHECK(s->nextFreeIndex() == 7);
	CHECK(s->targetObject() == INVALID_ID);
	s->addProjectile(owner->getID(), p[3]->getID(), INVALID_ID, &at);
	CHECK(s->nextFreeIndex() == 8);
	for (int i = 0; i < 13; ++i)
	{
		s->addProjectile(owner->getID(), p[3]->getID(), INVALID_ID, &at);
	}
	CHECK(s->nextFreeIndex() == 1); // 21 % 20

	XferSave save;
	s->xfer(save);
	Object *other = world.unit("TestFlameStream", 'A', 100.0f, 100.0f);
	XferLoad load(save.data());
	streamOf(other)->xfer(load);
	CHECK(streamOf(other)->projectileIDs() == s->projectileIDs());
	CHECK(streamOf(other)->nextFreeIndex() == 1);
	CHECK(streamOf(other)->owningObject() == owner->getID());

	for (Object *o : p)
	{
		world.logic->destroyObject(o);
	}
	world.frames(2);
	CHECK(world.byId(streamID) != nullptr); // no projectile left, but the owner lives
	world.logic->destroyObject(owner);
	world.frames(3);
	CHECK(world.byId(streamID) == nullptr);
}

TEST_CASE("ProjectileStreamName: the weapon makes one stream, its shots at an object join it, and it goes with the weapon (1.06 0x2CC4DD, 0x509946, 0x2CC39E)")
{
	combattest::CombatWorld world;
	const std::string err = world.w.load(kStreamIni, INI_LOAD_OVERWRITE, "stream.ini");
	REQUIRE_MESSAGE(err.empty(), err);
	Object *drake = world.unit("TestDrake", 'A', 300.0f, 300.0f);
	Object *victim = world.unit("TestStreamVictim", 'B', 390.0f, 300.0f);
	const ObjectID drakeID = drake->getID();
	REQUIRE(drake->getWeapons() != nullptr);
	Weapon *weapon = drake->getWeapons()->currentWeapon();
	REQUIRE(weapon != nullptr);
	CHECK(weapon->projectileStreamID() == INVALID_ID);
	const int alice = world.playerOf('A')->getPlayerIndex();
	world.frames(2);
	world.select(alice, { drake });
	world.attackMessage(alice, victim);
	const int fired = world.runUntil([&] { return weapon->projectileStreamID() != INVALID_ID; }, 100);
	REQUIRE(fired < 100);
	const ObjectID streamID = weapon->projectileStreamID();
	Object *stream = world.byId(streamID);
	ProjectileStreamUpdate *s = streamOf(stream);
	REQUIRE(s != nullptr);
	CHECK(stream->getControllingPlayer() == drake->getControllingPlayer());
	CHECK(stream->getPosition()->x == drake->getPosition()->x);
	CHECK(stream->getPosition()->y == drake->getPosition()->y);
	CHECK(s->owningObject() == drakeID);
	CHECK(s->targetObject() == victim->getID());
	CHECK(s->nextFreeIndex() == 2);

	// FireDrakeFlame's own numbers: a shot has landed long before the next one leaves, so two projectiles are never in the air together and the draw
	// (0xD14F9: a line needs two neighbouring points) has no line to show
	int mostNeighbours = 0;
	const unsigned long long before = world.combat().counters().projectilesLaunched;
	for (int f = 0; f < 150; ++f)
	{
		world.frames(1);
		int run = 0;
		for (const Coord3D &pt : s->getAllPoints(logicPosition))
		{
			run = (pt.x != 0.0f || pt.y != 0.0f || pt.z != 0.0f) ? run + 1 : 0;
			mostNeighbours = run > mostNeighbours ? run : mostNeighbours;
		}
	}
	CHECK(world.combat().counters().projectilesLaunched - before >= 5u);
	CHECK(mostNeighbours == 1);
	CHECK(weapon->projectileStreamID() == streamID); // one stream for all the shots

	world.logic->destroyObject(drake);
	world.frames(2);
	CHECK(world.byId(drakeID) == nullptr);
	CHECK(world.byId(streamID) == nullptr);
}
