// OpenBFME. GPL-3.0.
//
// StrafeAreaUpdate: the spell book's Dragon Strike run (SpellBookDragonStrikeDragon). The OCL that makes the dragon at the map edge starts it
// (CreateObject MoveUsesStrafeUpdate); the bird flies at the target, fires its weapon ahead of itself in a sine sweep while it crosses the area, leaves by the
// nearest edge behind the target and dies there.
//
// TARGET FACTS (BFME2 1.06 game.dat; the BFME2 decomp names beginStrafe's file G003A4F21.cpp and the class StrafeAreaUpdate):
//   * data (defaults 0x3A4E5A): WeaponName (+8, ""), StrafeAreaRadius (+0xC, 150), Sweepfrequency (+0x10, 0.4), SweepAmplitude (+0x14, 100), Slope (+0x18, 50),
//     InitialSweepPhase (+0x1C, 0);
//   * object: the target (+0x20), the start (+0x2C), the sweep phase (+0x38), the mode (+0x3C), "the exit was ordered" (+0x40), the first firing frame (+0x44);
//   * beginStrafe 0x3A4F21(from, to): only with an AI whose aircraft interface (AI vslot 0x188: GiantBirdAIUpdate answers itself, the others null) exists, else
//     false; the fields, setOrientation(atan2(to - from)), the AI's move to the target from CMD_FROM_AI, true;
//   * update 0x3A4FDA (no AI or no aircraft: sleep for ever; else every frame), d = the 2D distance to the target:
//       mode 0: locomotor set SUPERSONIC; Slope * 2 + radius >= d: ATTACKING on; Slope + radius >= d: locomotor set NORMAL, mode 1, firing from frame + 12;
//       mode 1: with the weapon and the firing frame reached: the phase += Sweepfrequency; the point = the position + facing * Slope + the facing's right
//               (y, -x) * sin(phase) * SweepAmplitude on the ground; WeaponStore::createAndFireTempWeapon there; ATTACKING on; then, the exit ordered and
//               d > radius - Slope: mode 2, SUPERSONIC, ATTACKING off; else radius / 12 > d and the AI idle: the AI's move (CMD_FROM_AI) to the edge point
//               (TerrainLogic vslot 0x34) nearest the target + normalize(target - start) * 500, the exit is ordered;
//       mode 2: d > radius, the AI idle and the object not effectively dead: kill(UNRESISTABLE, FADED);
//   * xfer 0x3A4DC0: version 1, UpdateModule, both coordinates, the phase, the mode, the flag, the frame.

#pragma once

#include "Common/INI.h"
#include "GameLogic/Module/UpdateModule.h"

#include <string>

class ModuleFactory;
class StateHasher;

class StrafeAreaUpdateModuleData : public ModuleData
{
public:
	std::string m_weaponName;          // +8
	float m_strafeAreaRadius = 150.0f; // +0xC
	float m_sweepFrequency = 0.4f;     // +0x10
	float m_sweepAmplitude = 100.0f;   // +0x14
	float m_slope = 50.0f;             // +0x18
	float m_initialSweepPhase = 0.0f;  // +0x1C
	static void buildFieldParse(MultiIniFieldParse &p);
};

class StrafeAreaUpdate : public UpdateModule
{
public:
	OBFME_MODULE_XFER(StrafeAreaUpdate)
	StrafeAreaUpdate(Thing *thing, const StrafeAreaUpdateModuleData *data);
	~StrafeAreaUpdate() override = default;
	UpdateSleepTime update() override;       // 0x3A4FDA
	void crc(StateHasher &h) const override;

	bool beginStrafe(const Coord3D &from, const Coord3D &to); // 0x3A4F21

	int mode() const { return m_mode; }
	bool exitOrdered() const { return m_exitOrdered; }
	static void registerClass(ModuleFactory &modules);

private:
	const StrafeAreaUpdateModuleData *m_data;
	Coord3D m_target{ 0.0f, 0.0f, 0.0f }; // + 0x20
	Coord3D m_start{ 0.0f, 0.0f, 0.0f };  // + 0x2C
	float m_sweepPhase = 0.0f;            // + 0x38
	int m_mode = 0;                       // + 0x3C
	bool m_exitOrdered = false;           // + 0x40
	unsigned m_fireFrame = 0;             // + 0x44
};
