// OpenBFME. GPL-3.0.
//
// AODCrushCollide: a soldier of the Army of the Dead damages every enemy it touches (RohanOathbreaker1, AragornOathbreaker1, RohanOathbreakersCavalry).
//
// TARGET FACTS (BFME2 1.06 game.dat 0x4BC0B8, BFME2-Rebuild src/unk/G004BC0B8.cpp):
//   * onCollide(other): nothing for null, a stunned `other`, a dead / OATH_FULLFILLED / stunned owner, an ally (other -> owner relationship); the owner's horde hears
//     of the unit first (horde interface slot 76, trackLargeUnit); then nothing for a dead `other` or one without physics. The first hit sets FIRING_A, every
//     hit keeps it for 10 more frames. SpecialObject (filter against the owner's player) selects the special or the normal damage; a special unit also
//     hurts the owner (SelfDamage, source: the unit). The FX and the object creation list follow the unit's DeadCollideSize.
//   * update: FIRING_A goes once the last hit is 10 frames old. The other collide queries answer false.
// INFERENCE: the contacts come from the port's own contact pass (AIWorld::processCollisions, S-581 / S-780).

#pragma once

#include "Common/INI.h"
#include "GameLogic/Module/CollideModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/ObjectFilter.h"

#include <string>

class ModuleFactory;

class AODCrushCollideModuleData : public ModuleData
{
public:
	AODCrushCollideModuleData();
	std::string m_fx[3];  ///< SmallFXList, MediumFXList, LargeFXList
	std::string m_ocl[3]; ///< SmallObjectCreationList, MediumObjectCreationList, LargeObjectCreationList
	float m_damage = 0.0f;
	int m_damageType;
	int m_deathType;
	float m_specialDamage = 0.0f;
	int m_specialDamageType;
	int m_specialDeathType;
	float m_selfDamage = 0.0f;
	int m_selfDamageType;
	int m_selfDeathType;
	ObjectFilter m_specialObject;
	static void buildFieldParse(MultiIniFieldParse &p);
};

class AODCrushCollide : public UpdateModule, public CollideModuleInterface
{
public:
	OBFME_MODULE_XFER(AODCrushCollide)
	AODCrushCollide(Thing *thing, const AODCrushCollideModuleData *data);

	static void registerClass(ModuleFactory &modules);

	CollideModuleInterface *getCollide() override { return this; }
	void onCollide(Object *other, const Coord3D *loc, const Coord3D *normal) override;
	bool wouldLikeToCollideWith(const Object &other) const override { (void)other; return false; }
	UpdateSleepTime update() override;
	void crc(StateHasher &hasher) const override;

private:
	const AODCrushCollideModuleData *m_data;
	unsigned m_endFrame = 0;
	ObjectID m_lastHit = INVALID_ID;
	bool m_active = false;
};
