// OpenBFME. GPL-3.0.
// FlingPassengerSpecialAbilityUpdate (BFME2 1.06 game.dat): a special ability that lets go of the grabbed passenger. Users in the scope: Sharku's Man Eater
// (the grab's ChainedButton, sharku.ini) and the mountain troll (no command button reaches it, mordor's mountaintroll.ini).
//   Data (after SpecialAbilityUpdate's): FlingPassengerVelocity + 0xC8 (no reader in 1.06), FlingPassengerLandingWarhead + 0xD4.
//   triggerAbilityEffect 0x494FCC: the base's trigger; with a passenger, contain slot 0x13C(0) (0x463291: the first passenger, removed from the contain), the
//   warhead fired by the object at the passenger (0x2CE964), then a dead passenger gets the model conditions DYING (62) and SPLATTED (122), a living one with a
//   PhysicsBehavior the shock stun 0x3906BF.
//   No state of its own: the snapshot is SpecialAbilityUpdate's block.
#pragma once

#include "GameLogic/Module/SpecialAbilityModules.h"

#include <string>

class FlingPassengerSpecialAbilityUpdateModuleData : public SpecialAbilityUpdateModuleData
{
public:
	Coord3D m_flingPassengerVelocity{};           // + 0xC8
	std::string m_flingPassengerLandingWarhead;   // + 0xD4
	static void buildFieldParse(MultiIniFieldParse &p);
};

class FlingPassengerSpecialAbilityUpdate : public SpecialAbilityUpdate
{
public:
	OBFME_MODULE_XFER(FlingPassengerSpecialAbilityUpdate)
	FlingPassengerSpecialAbilityUpdate(Thing *thing, const FlingPassengerSpecialAbilityUpdateModuleData *data) : SpecialAbilityUpdate(thing, data), m_fling(data) {}
	static void registerClass(ModuleFactory &modules);

protected:
	void triggerAbilityEffect() override; // 0x494FCC

private:
	const FlingPassengerSpecialAbilityUpdateModuleData *m_fling;
};
