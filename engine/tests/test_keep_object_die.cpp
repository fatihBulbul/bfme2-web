// KeepObjectDie (BFME2 1.06 0x486CF6): a structure that stays in the world after its death shows COLLAPSING for CollapsingTime (25 frames when the ini
// block leaves it out); a defeated player's is destroyed instead.
#include "doctest.h"

#include "ProdTestUtil.h"

#include "GameLogic/Combat/CombatNames.h"
#include "GameLogic/Damage.h"

using namespace prodtest;

namespace
{
const char kKeepObjects[] =
	"Object KWall\n  KindOf = STRUCTURE IMMOBILE\n"
	"  Body = ActiveBody ModuleTag_Body\n    MaxHealth = 100\n    MaxHealthDamaged = 50\n    MaxHealthReallyDamaged = 25\n  End\n"
	"  Behavior = KeepObjectDie ModuleTag_Keep\n  End\nEnd\n"
	"Object KGate\n  KindOf = STRUCTURE IMMOBILE\n"
	"  Body = ActiveBody ModuleTag_Body\n    MaxHealth = 100\n    MaxHealthDamaged = 50\n    MaxHealthReallyDamaged = 25\n  End\n"
	"  Behavior = KeepObjectDie ModuleTag_Keep\n    CollapsingTime = 2000\n  End\nEnd\n";

struct KeepFx : ProdWorld
{
	KeepFx() { load(kKeepObjects); }
	static void kill(Object *o)
	{
		DamageInfo d;
		d.m_input.m_amount = 1.0e9f;
		d.m_input.m_damageType = DAMAGE_UNRESISTABLE;
		o->attemptDamage(d);
	}
	// the frames COLLAPSING stays set after the death
	int collapsingFrames(Object *o)
	{
		int n = 0;
		while (o->testModelCondition(CombatNames::modelCondition("COLLAPSING")) && n < 200)
		{
			frames(1);
			++n;
		}
		return n;
	}
};
}

TEST_CASE("KeepObjectDie: the dead structure stays and shows COLLAPSING for CollapsingTime, 25 frames by default")
{
	KeepFx f;
	Object *wall = f.make("KWall", f.teamOf("Alice")), *gate = f.make("KGate", f.teamOf("Alice"));
	f.frames(2);
	CHECK_FALSE(wall->testModelCondition(CombatNames::modelCondition("COLLAPSING")));
	KeepFx::kill(wall);
	CHECK(f.collapsingFrames(wall) == 25);
	KeepFx::kill(gate);
	CHECK(f.collapsingFrames(gate) == 10);
	CHECK(wall->isEffectivelyDead());
	CHECK_FALSE(wall->isDestroyed());
}

TEST_CASE("KeepObjectDie: a defeated player's structure is destroyed")
{
	KeepFx f;
	Object *wall = f.make("KWall", f.teamOf("Alice"));
	const ObjectID id = wall->getID();
	f.frames(2);
	f.alice()->setDefeated(true);
	KeepFx::kill(wall);
	CHECK(wall->isDestroyed());
	f.frames(1);
	CHECK(f.logic->findObjectByID(id) == nullptr);
}
