// OpenBFME. GPL-3.0.
//
// OathbreakersFadeAwayBehavior: a soldier of the Army of the Dead whose oath is fulfilled (model condition OATH_FULLFILLED) fades out and is gone.
//
// TARGET FACTS (BFME2 1.06 game.dat 0x4B8AE1 / 0x4B89C4, BFME2-Rebuild src/unk/O004B8AE1.cpp and O004B89C4.cpp):
//   * FadeOutTime (duration, frames). State: started (false), opacity (1.0).
//   * update: asleep for good once dead, every 5 frames until the condition is set, then every frame: the first time an object that is no HORDE_MEMBER gets the
//     busy command; opacity -= 1 / max(FadeOutTime, 1); below 0 the horde that produced it is told (notifyOfMemberDeath) and the object is destroyed; else the
//     drawable takes the opacity.
// NOT PORTED (stop S-7773): Drawable::setSelectable(false) of a non-member (the engine has no such flag; only map scripts set the condition on one). No setter of
// OATH_FULLFILLED besides the scripts was found: in skirmish the soldiers end through their LifetimeUpdate.

#pragma once

#include "Common/INI.h"
#include "GameLogic/Module/UpdateModule.h"

class ModuleFactory;

class OathbreakersFadeAwayBehaviorModuleData : public ModuleData
{
public:
	unsigned m_fadeOutTime = 1; ///< logic frames
	static void buildFieldParse(MultiIniFieldParse &p);
};

class OathbreakersFadeAwayBehavior : public UpdateModule
{
public:
	OBFME_MODULE_XFER(OathbreakersFadeAwayBehavior)
	OathbreakersFadeAwayBehavior(Thing *thing, const OathbreakersFadeAwayBehaviorModuleData *data);

	static void registerClass(ModuleFactory &modules);

	UpdateSleepTime update() override;
	void crc(StateHasher &hasher) const override;

private:
	const OathbreakersFadeAwayBehaviorModuleData *m_data;
	bool m_started = false;
	float m_opacity = 1.0f;
};
