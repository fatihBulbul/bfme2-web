// OpenBFME. GPL-3.0.

#include "GameLogic/Module/OilSpillUpdate.h"

#include "Common/AsciiString.h"
#include "Common/INI.h"
#include "Common/INIException.h"
#include "Common/Player.h"
#include "Common/StateHash.h"
#include "Common/Thing/ModuleFactory.h"
#include "Common/Thing/ThingFactory.h"
#include "Common/Xfer.h"
#include "GameClient/FXList.h"
#include "GameLogic/Construction.h"
#include "GameLogic/FXEvents.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/SimMath.h"
#include "GameLogic/SnapshotXfer.h"

#include <cstddef>
#include <memory>
#include <stdexcept>

namespace
{
// INI::parseFXList: "None" stores none; any other name must be an FXList of TheFXListStore
void parseFX(INI *ini, void *, void *store, const void *)
{
	std::string name = ini->getNextToken();
	if (AsciiStringUtil::compareNoCase(name, "None") == 0)
	{
		name.clear();
	}
	else
	{
		if (!TheFXListStore)
		{
			throw INIException(3, "TheFXListStore==NULL");
		}
		TheFXListStore->parseFXListRef(name);
	}
	*static_cast<std::string *>(store) = name;
}

const FieldParse kOilSpillUpdateFields[] = {
	{ "BreadcrumbName", INI::parseAsciiString, nullptr, (int)offsetof(OilSpillUpdateModuleData, m_breadcrumbName) },
	{ "IgnitionWeaponName", INI::parseAsciiString, nullptr, (int)offsetof(OilSpillUpdateModuleData, m_ignitionWeaponName) },
	{ "IgnitionWeaponSpacing", INI::parseReal, nullptr, (int)offsetof(OilSpillUpdateModuleData, m_ignitionWeaponSpacing) },
	{ "OilSpillFX", parseFX, nullptr, (int)offsetof(OilSpillUpdateModuleData, m_oilSpillFX) },
	{ nullptr, nullptr, nullptr, 0 }
};
} // namespace

// 0x48C151
void OilSpillUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	FireWeaponUpdateModuleData::buildFieldParse(p);
	p.add(kOilSpillUpdateFields);
}

// 0x48C1F7
OilSpillUpdate::OilSpillUpdate(Thing *thing, const OilSpillUpdateModuleData *data)
	: FireWeaponUpdate(thing, data)
	, m_data(data)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

OilSpillUpdate::~OilSpillUpdate() = default;

// 0x48C30E
UpdateSleepTime OilSpillUpdate::update()
{
	FireWeaponUpdate::update(); // 0x48BEE8; its sleep is not used
	Object *obj = getObject();
	GameLogic &logic = obj->logic();
	const Coord3D pos = *obj->getPosition();
	if (!m_points.empty())
	{
		const Coord3D &last = m_points.back();
		const float dx = SimMath::subf32(pos.x, last.x);
		const float dy = SimMath::subf32(pos.y, last.y);
		const double moved = SimMath::sqrtPC24(SimMath::pc24AddW(SimMath::pc24MulW(dx, dx), SimMath::pc24MulW(dy, dy))); // 0x599F
		if (moved < (double)m_data->m_ignitionWeaponSpacing) // 0x48C39C .. 0x48C3A5
		{
			return UPDATE_SLEEP_NONE;
		}
	}
	const ThingTemplate *crumb = logic.things().findTemplate(m_data->m_breadcrumbName); // 0x2D06CA
	Player *owner = obj->getControllingPlayer();
	if (crumb && owner)
	{
		Construction::buildObjectNow(logic, obj, *crumb, pos, 0.0f, *owner); // 0x48C3E6
		FXEvent e = FXEventLog::objectEvent(FXEvent::POSITION_FX, "OilSpillUpdate OilSpillFX", logic.getFrame(), m_data->m_oilSpillFX, *obj); // 0x94C29
		e.hasTransform = false;
		logic.fxEvents().emit(e);
	}
	m_points.push_back(pos); // 0x48C408
	return UPDATE_SLEEP_NONE;
}

void OilSpillUpdate::crc(StateHasher &hasher) const
{
	FireWeaponUpdate::crc(hasher);
	for (const Coord3D &p : m_points)
	{
		hasher.addFloat(p.x);
		hasher.addFloat(p.y);
		hasher.addFloat(p.z);
	}
}

// 0x48C415. Version 1 is the block a save made before the class was ported holds (UpdateModule and a call counter): the drum goes on from its data.
void OilSpillUpdate::xfer(Xfer &x)
{
	XferVersion v{ 1, 2 };
	x.xferVersion(v);
	if (v.current < 2)
	{
		xferUpdateModule(x);
		std::uint32_t calls = 0;
		x.xferUnsignedInt(&calls);
		m_points.clear();
		return;
	}
	FireWeaponUpdate::xfer(x);
	SnapshotXfer::coords(x, m_points);
}

void OilSpillUpdate::registerClass(ModuleFactory &modules)
{
	modules.bindTypedData<OilSpillUpdateModuleData>("OilSpillUpdate", MODULETYPE_BEHAVIOR);
	modules.bindModuleProc(
		"OilSpillUpdate",
		MODULETYPE_BEHAVIOR,
		[](Thing *thing, const ModuleData *data, const ModuleFactory::ModuleTemplate &) -> std::unique_ptr<Module> {
			const auto *typed = dynamic_cast<const OilSpillUpdateModuleData *>(data);
			if (!typed)
			{
				throw std::logic_error("OilSpillUpdate: the module data is not typed");
			}
			return std::make_unique<OilSpillUpdate>(thing, typed);
		});
}
