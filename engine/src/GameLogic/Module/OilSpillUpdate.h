// OpenBFME. GPL-3.0.
// OilSpillUpdate: the leaking oil drum of the Create-a-Hero power "Spill Oil" (BFME2 1.06 game.dat; BFME2-Rebuild src/unk/O0048C258.cpp, O0048C191.cpp).
//   Data (0x48C16C, table of 0x48C151): FireWeaponUpdateModuleData + BreadcrumbName (+0x10), IgnitionWeaponName (+0x14), IgnitionWeaponSpacing (+0x18, 0.0),
//   OilSpillFX (+0x1C). IgnitionWeaponName has no reader: the only code over this data is the constructor, the destructor and the update.
//   Constructor 0x48C1F7: wakes every frame. Update 0x48C30E: the base update first (its weapons lay the fuel); then, when the drum has moved at least
//   IgnitionWeaponSpacing on the ground (Coord3D::GetLength2D 0x599F) from the last breadcrumb, or has laid none, a breadcrumb is built at its position for
//   its controlling player (BuildAssistant slot 0x38, angle 0) with OilSpillFX, and the position is kept. An unknown breadcrumb template keeps the position
//   only. Always wakes on the next frame. Xfer 0x48C415: version (1, 1), the base, the positions (not in a light CRC).
//   The breadcrumbs burst into flame when "Ignite" kills them (their FireWeaponWhenDeadBehavior's CreateAHeroIgniteOil weapon).
#pragma once

#include "GameLogic/Module/SpellEffectModules.h"

#include <string>
#include <vector>

class ModuleFactory;

class OilSpillUpdateModuleData : public FireWeaponUpdateModuleData
{
public:
	std::string m_breadcrumbName;
	std::string m_ignitionWeaponName;
	float m_ignitionWeaponSpacing = 0.0f;
	std::string m_oilSpillFX; ///< an FXList's name; empty = none
	static void buildFieldParse(MultiIniFieldParse &p);
};

class OilSpillUpdate : public FireWeaponUpdate
{
public:
	OBFME_MODULE_XFER(OilSpillUpdate) // version 2: the base and the positions; version 1 is the block of the class before its port
	OilSpillUpdate(Thing *thing, const OilSpillUpdateModuleData *data);
	~OilSpillUpdate() override;

	UpdateSleepTime update() override;
	void crc(StateHasher &hasher) const override;

	const std::vector<Coord3D> &points() const { return m_points; }

	static void registerClass(ModuleFactory &modules);

private:
	const OilSpillUpdateModuleData *m_data;
	std::vector<Coord3D> m_points; ///< +0x2C: where the breadcrumbs were laid
};
