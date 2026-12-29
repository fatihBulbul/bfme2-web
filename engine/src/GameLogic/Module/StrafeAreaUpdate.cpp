// OpenBFME. GPL-3.0.
// See GameLogic/Module/StrafeAreaUpdate.h for the target facts and the addresses.

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif

#include "GameLogic/Module/StrafeAreaUpdate.h"

#include "Common/StateHash.h"
#include "Common/Thing/ModuleFactory.h"
#include "Common/Thing/ThingTemplate.h"
#include "GameLogic/Combat/ObjectWeapons.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Map/MapEdge.h"
#include "GameLogic/Module/GiantBirdAIUpdate.h"
#include "GameLogic/Module/PhysicsBehavior.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/SimMath.h"
#include "GameLogic/SnapshotXfer.h"
#include "GameLogic/Weapon.h"

#include <cstddef>
#include <stdexcept>

namespace
{
constexpr unsigned kFireDelay = 12;              // 0x3A5380: the frame + 12
constexpr float kPassedPart = 0.083333336f;      // 0x7C291C (1 / 12)
constexpr float kExitDistance = 500.0f;          // 0x7C7A54

#define SA_OFF(member) (int)offsetof(StrafeAreaUpdateModuleData, member)
const FieldParse kStrafeAreaUpdateFieldParse[] = {
	{ "WeaponName", INI::parseAsciiString, nullptr, SA_OFF(m_weaponName) },
	{ "StrafeAreaRadius", INI::parseReal, nullptr, SA_OFF(m_strafeAreaRadius) },
	{ "Sweepfrequency", INI::parseReal, nullptr, SA_OFF(m_sweepFrequency) },
	{ "SweepAmplitude", INI::parseReal, nullptr, SA_OFF(m_sweepAmplitude) },
	{ "Slope", INI::parseReal, nullptr, SA_OFF(m_slope) },
	{ "InitialSweepPhase", INI::parseReal, nullptr, SA_OFF(m_initialSweepPhase) },
	{ nullptr, nullptr, nullptr, 0 }
};
#undef SA_OFF

// AIUpdateInterface vslot 0x188: the giant bird is the only AI that answers itself
GiantBirdAIUpdate *aircraftOf(Object &obj)
{
	return dynamic_cast<GiantBirdAIUpdate *>(obj.getAIUpdateInterface());
}

// model condition word Object + 0x110 bit 0x20 (bit 37: ATTACKING), changed only when it differs
void setAttacking(Object &obj, bool on)
{
	static const int bit = AIUpdateInterface::modelConditionBit("ATTACKING");
	if (bit >= 0 && obj.testModelCondition(bit) != on)
	{
		obj.setModelConditionState(bit, on);
	}
}
} // namespace

void StrafeAreaUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	p.add(kStrafeAreaUpdateFieldParse);
}

StrafeAreaUpdate::StrafeAreaUpdate(Thing *thing, const StrafeAreaUpdateModuleData *data)
	: UpdateModule(thing, data)
	, m_data(data)
{
}

bool StrafeAreaUpdate::beginStrafe(const Coord3D &from, const Coord3D &to)
{
	Object *obj = getObject();
	GiantBirdAIUpdate *aircraft = aircraftOf(*obj);
	if (!aircraft)
	{
		return false;
	}
	m_target = to;
	m_start = from;
	m_sweepPhase = m_data->m_initialSweepPhase;
	m_mode = 0;
	m_exitOrdered = false;
	obj->setOrientation(SimMath::fstpDword(SimMath::atan2d(SimMath::subf32(to.y, from.y), SimMath::subf32(to.x, from.x))));
	aircraft->aiMoveToPosition(m_target, CMD_FROM_AI);
	return true;
}

UpdateSleepTime StrafeAreaUpdate::update()
{
	using namespace SimMath;
	Object *obj = getObject();
	GiantBirdAIUpdate *aircraft = aircraftOf(*obj);
	if (!aircraft)
	{
		return UPDATE_SLEEP_FOREVER;
	}
	GameLogic &logic = obj->logic();
	const Coord3D pos = *obj->getPosition();
	const float radius = m_data->m_strafeAreaRadius, slope = m_data->m_slope;
	const float dist = length2d(subf32(m_target.x, pos.x), subf32(m_target.y, pos.y)); // 0x3A500E .. 0x3A503C
	switch (m_mode)
	{
	case 0: // 0x3A5318: the approach
		aircraft->chooseLocomotorSet(LOCOMOTORSET_SUPERSONIC);
		if (addf32(mulf32(slope, 2.0f), radius) >= dist)
		{
			setAttacking(*obj, true);
		}
		if (addf32(slope, radius) >= dist)
		{
			aircraft->chooseLocomotorSet(LOCOMOTORSET_NORMAL);
			m_mode = 1;
			m_fireFrame = logic.getFrame() + kFireDelay;
		}
		break;
	case 1: // 0x3A5094: over the area
	{
		const WeaponTemplate *weapon = TheWeaponStore ? TheWeaponStore->findWeaponTemplate(m_data->m_weaponName) : nullptr;
		if (weapon && logic.getFrame() >= m_fireFrame)
		{
			const float *b = obj->getBasis(); // Thing::getUnitDirectionVector2D 0x30A25F: (cos, sin, 0) of the angle
			Coord3D dir{ b[0], b[3], 0.0f };
			ObjectKnockback::normalize(dir);
			m_sweepPhase = addf32(m_data->m_sweepFrequency, m_sweepPhase);
			const float sweep = fstpDword(pc24MulW(sind(m_sweepPhase), (double)m_data->m_sweepAmplitude)); // 0x3A5132 .. 0x3A5151
			Coord3D point;
			point.x = addf32(mulf32(sweep, dir.y), addf32(pos.x, mulf32(slope, dir.x)));
			point.y = addf32(mulf32(subf32(0.0f, dir.x), sweep), addf32(pos.y, mulf32(slope, dir.y)));
			point.z = logic.getGroundHeight(point.x, point.y);
			ObjectWeapons::createAndFireTempWeapon(weapon, obj, point);
		}
		setAttacking(*obj, true);
		if (m_exitOrdered && dist > subf32(radius, slope))
		{
			m_mode = 2;
			aircraft->chooseLocomotorSet(LOCOMOTORSET_SUPERSONIC);
			setAttacking(*obj, false);
		}
		else if (mulf32(radius, kPassedPart) > dist && aircraft->isIdle())
		{
			Coord3D away{ subf32(m_target.x, m_start.x), subf32(m_target.y, m_start.y), subf32(m_target.z, m_start.z) };
			ObjectKnockback::normalize(away);
			const Coord3D past{ addf32(m_target.x, mulf32(away.x, kExitDistance)), addf32(m_target.y, mulf32(away.y, kExitDistance)),
				addf32(m_target.z, mulf32(away.z, kExitDistance)) };
			Coord3D edge;
			if (!MapEdge::findClosestEdgePoint(logic, past, edge))
			{
				logic.reportError("StrafeAreaUpdate on a map without boundaries (no extent): the exit edge point is taken as (0, 0)");
			}
			aircraft->aiMoveToPosition(edge, CMD_FROM_AI);
			m_exitOrdered = true;
		}
		break;
	}
	case 2: // 0x3A5055: away
		if (dist > radius && aircraft->isIdle() && !obj->isEffectivelyDead())
		{
			obj->kill(DAMAGE_UNRESISTABLE, DEATH_FADED);
		}
		break;
	default:
		break;
	}
	return UPDATE_SLEEP_NONE;
}

void StrafeAreaUpdate::crc(StateHasher &h) const
{
	UpdateModule::crc(h);
	h.addFloat(m_target.x);
	h.addFloat(m_target.y);
	h.addFloat(m_target.z);
	h.addFloat(m_start.x);
	h.addFloat(m_start.y);
	h.addFloat(m_start.z);
	h.addFloat(m_sweepPhase);
	h.addI32(m_mode);
	h.addBool(m_exitOrdered);
	h.addU32(m_fireFrame);
}

void StrafeAreaUpdate::registerClass(ModuleFactory &modules)
{
	const char *name = "StrafeAreaUpdate";
	modules.bindTypedData<StrafeAreaUpdateModuleData>(name, MODULETYPE_BEHAVIOR);
	modules.bindModuleProc(name, MODULETYPE_BEHAVIOR, [name](Thing *thing, const ModuleData *data, const ModuleFactory::ModuleTemplate &) -> std::unique_ptr<Module> {
		const StrafeAreaUpdateModuleData *typed = dynamic_cast<const StrafeAreaUpdateModuleData *>(data);
		if (!typed)
		{
			throw std::logic_error(std::string(name) + ": the module data is not typed");
		}
		return std::make_unique<StrafeAreaUpdate>(thing, typed);
	});
}

// 0x3A4DC0: version 1
void StrafeAreaUpdate::xfer(Xfer &x)
{
	XferVersion v{ 1, 1 };
	x.xferVersion(v);
	xferUpdateModule(x);
	SnapshotXfer::coord3D(x, m_target);
	SnapshotXfer::coord3D(x, m_start);
	x.xferReal(&m_sweepPhase);
	x.xferInt(&m_mode);
	x.xferBool(&m_exitOrdered);
	x.xferUnsignedInt(&m_fireFrame);
	SnapshotXfer::checkRange(m_mode, 0, 2, "StrafeAreaUpdate m_mode");
}
