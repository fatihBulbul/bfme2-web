// OpenBFME (bfme2-web, S-7783): combat numbers of BFME2 1.06's own archives, for the places where the RotWK 2.01 tests of this folder expect other values.
// Every expected number is the 1.06 weapon.ini / gamedata.inc damage times the 1.06 armor.ini percentage of the victim's armor. Run on 1.06 data only.

#include "doctest.h"
#include "HudTestUtil.h"
#include "RetailTestMount.h"
#include "StealthArena.h"

#include "GameLogic/Combat/CombatNames.h"
#include "GameLogic/Combat/ObjectWeapons.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/Weapon.h"

#include <algorithm>
#include <string>
#include <vector>

namespace
{
using stealthtest::Arena;

bool haveWorld()
{
	return retailtest::bfme2Only() && hudtest::haveWorld("combat 1.06");
}

const WeaponTemplate *weaponNamed(const char *name)
{
	const WeaponTemplate *t = TheWeaponStore->findWeaponTemplate(name);
	REQUIRE_MESSAGE(t != nullptr, name);
	return t;
}

float healthOf(const Object &o)
{
	return o.getBodyModule()->getHealth();
}

// what one shot of `weapon` takes from `victim` within `frames` logic frames
float shotDamage(Arena &a, const char *weapon, Object &source, Object &victim, int frames)
{
	const float before = healthOf(victim);
	ObjectWeapons::createAndFireTempWeaponAt(weaponNamed(weapon), &source, victim);
	a.run(frames);
	return before - healthOf(victim);
}
} // namespace

TEST_CASE("combat 1.06: the Mountain Giant's stomp does 1000 FORCE damage in radius 50")
{
	if (!haveWorld())
	{
		return;
	}
	Arena a(hudtest::shared());
	Object *giant = a.place("WildMountainGiant", 1, 600.0f, 600.0f);
	Object *hero = a.place("GondorBoromir", 0, 630.0f, 600.0f);
	Object *far = a.place("GondorBoromir", 0, 800.0f, 600.0f);
	a.run(1);
	const float farBefore = healthOf(*far);
	// WILD_MOUNTAIN_GIANT_STOMP_DAMAGE 1000 x HeroArmor DEFAULT 25 % (armor.ini lists no FORCE for it)
	CHECK(shotDamage(a, "WildMountainGiantStomp", *giant, *hero, 3) == 250.0f);
	CHECK(healthOf(*far) == farBefore); // 200 away, outside WILD_MOUNTAIN_GIANT_STOMP_RADIUS
}

TEST_CASE("combat 1.06: a Mordor catapult stone that lands on a hero hurts it by the SIEGE 50 % and FLAME 25 % of HeroArmor")
{
	if (!haveWorld())
	{
		return;
	}
	Arena a(hudtest::shared());
	Object *catapult = a.place("MordorCatapult", 1, 600.0f, 600.0f);
	Object *hero = a.place("GondorBoromir", 0, 900.0f, 600.0f);
	a.run(1);
	const float before = healthOf(*hero);
	ObjectWeapons::createAndFireTempWeaponAt(weaponNamed("MordorCatapultRockWarhead"), catapult, *hero);
	MESSAGE("catapult warhead on Boromir: " << before - healthOf(*hero));
	CHECK(before - healthOf(*hero) == 146.5f);
}

TEST_CASE("combat 1.06: Helm's Deep's gate armor lets no orc axe through (URUK is DefaultWallArmor's DEFAULT 0 %)")
{
	if (!haveWorld())
	{
		return;
	}
	Arena a(hudtest::shared());
	Object *orc = a.place("MordorFighter", 1, 600.0f, 600.0f);
	Object *gate = a.place("HelmsDeepGate", 0, 640.0f, 600.0f);
	a.run(1);
	CHECK(shotDamage(a, "MordorWarriorAxe", *orc, *gate, 3) == 0.0f);
	Object *barracks = a.place("GondorBarracks", 0, 1200.0f, 600.0f);
	a.run(1);
	const float dealt = shotDamage(a, "MordorWarriorAxe", *orc, *barracks, 3);
	MESSAGE("orc axe on the barracks: " << dealt);
	// MORDOR_FIGHTER_DAMAGE 12 x 180 % STRUCTURE x UnitProductionStructureArmor URUK 30 %
	CHECK(dealt == doctest::Approx(6.48f).epsilon(0.00001)); // tolerance: the difference of two four-digit float healths
}

TEST_CASE("combat 1.06: a BECOME_UNDEAD kill leaves a BarrowWight_Summoned (objectcreationlist.ini OCL_BecomeUndead)")
{
	if (!haveWorld())
	{
		return;
	}
	Arena a(hudtest::shared());
	Object *rider = a.place("EvilMenBlackRider", 1, 600.0f, 600.0f);
	Object *hero = a.place("RohanEowyn", 0, 620.0f, 600.0f);
	a.run(1);
	const ObjectID heroId = hero->getID();
	DamageInfo info;
	info.m_input.m_damageType = DAMAGE_UNRESISTABLE;
	info.m_input.m_damageSubType = 1; // BECOME_UNDEAD
	info.m_input.m_sourceID = rider->getID();
	info.m_input.m_amount = 100000.0f;
	info.m_input.m_kill = true;
	hero->attemptDamage(info);
	a.run(2);
	int wights = 0;
	for (Object *o = a.logic.getFirstObject(); o; o = o->getNextObject())
	{
		wights += o->getTemplate()->getName() == "BarrowWight_Summoned" && o->getControllingPlayer() == a.player(1) ? 1 : 0;
	}
	CHECK(wights == 1);
	CHECK(a.logic.findObjectByID(heroId) == nullptr);
}
