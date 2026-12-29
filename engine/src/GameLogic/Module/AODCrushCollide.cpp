// OpenBFME. GPL-3.0.
// See GameLogic/Module/AODCrushCollide.h for the target facts and the addresses.

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif

#include "GameLogic/Module/AODCrushCollide.h"

#include "Common/StateHash.h"
#include "Common/Thing/ModuleFactory.h"
#include "Common/Thing/ThingTemplate.h"
#include "GameLogic/Damage.h"
#include "GameLogic/FXEvents.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsBehavior.h"
#include "GameLogic/Module/SquishCollide.h"
#include "GameLogic/Object/Contain/HordeContainRuntime.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/ObjectFilterMatch.h"
#include "GameLogic/SnapshotXfer.h"
#include "GameLogic/SpellStores.h"

#include <cstddef>
#include <stdexcept>

namespace
{
constexpr unsigned kHitFrames = 10;

#define AC_OFF(member) (int)offsetof(AODCrushCollideModuleData, member)
const FieldParse kAODCrushCollideFieldParse[] = {
	{ "SmallFXList", INI::parseAsciiString, nullptr, AC_OFF(m_fx[0]) },
	{ "SmallObjectCreationList", INI::parseAsciiString, nullptr, AC_OFF(m_ocl[0]) },
	{ "MediumFXList", INI::parseAsciiString, nullptr, AC_OFF(m_fx[1]) },
	{ "MediumObjectCreationList", INI::parseAsciiString, nullptr, AC_OFF(m_ocl[1]) },
	{ "LargeFXList", INI::parseAsciiString, nullptr, AC_OFF(m_fx[2]) },
	{ "LargeObjectCreationList", INI::parseAsciiString, nullptr, AC_OFF(m_ocl[2]) },
	{ "Damage", INI::parseReal, nullptr, AC_OFF(m_damage) },
	{ "DamageType", INI::parseIndexList, TheDamageNames, AC_OFF(m_damageType) },
	{ "DeathType", INI::parseIndexList, TheWeaponDeathNames, AC_OFF(m_deathType) },
	{ "SpecialDamage", INI::parseReal, nullptr, AC_OFF(m_specialDamage) },
	{ "SpecialDamageType", INI::parseIndexList, TheDamageNames, AC_OFF(m_specialDamageType) },
	{ "SpecialDeathType", INI::parseIndexList, TheWeaponDeathNames, AC_OFF(m_specialDeathType) },
	{ "SelfDamage", INI::parseReal, nullptr, AC_OFF(m_selfDamage) },
	{ "SelfDamageType", INI::parseIndexList, TheDamageNames, AC_OFF(m_selfDamageType) },
	{ "SelfDeathType", INI::parseIndexList, TheWeaponDeathNames, AC_OFF(m_selfDeathType) },
	{ "SpecialObject", ParseObjectFilter, nullptr, AC_OFF(m_specialObject) },
	{ nullptr, nullptr, nullptr, 0 }
};
#undef AC_OFF

bool conditionSet(const Object &obj, int bit)
{
	return bit >= 0 && obj.testModelCondition(bit);
}

void setFiring(Object &obj, bool on)
{
	static const int bit = AIUpdateInterface::modelConditionBit("FIRING_A"); // 41
	if (bit >= 0 && obj.testModelCondition(bit) != on)
	{
		obj.setModelConditionState(bit, on);
	}
}

void hit(Object &victim, const Object &source, float amount, int damageType, int deathType)
{
	DamageInfo info;
	info.m_input.m_sourceID = source.getID();
	info.m_input.m_amount = amount;
	info.m_input.m_damageType = damageType;
	info.m_input.m_deathType = deathType;
	victim.attemptDamage(info);
}
} // namespace

AODCrushCollideModuleData::AODCrushCollideModuleData()
	: m_damageType(DAMAGE_CRUSH)
	, m_deathType(DEATH_NORMAL)
	, m_specialDamageType(DAMAGE_CRUSH)
	, m_specialDeathType(DEATH_NORMAL)
	, m_selfDamageType(DAMAGE_CRUSH)
	, m_selfDeathType(DEATH_NORMAL)
{
}

void AODCrushCollideModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	p.add(kAODCrushCollideFieldParse);
}

void AODCrushCollide::registerClass(ModuleFactory &modules)
{
	const std::string name = "AODCrushCollide";
	modules.bindTypedData<AODCrushCollideModuleData>(name, MODULETYPE_BEHAVIOR);
	modules.bindModuleProc(name, MODULETYPE_BEHAVIOR, [name](Thing *thing, const ModuleData *data, const ModuleFactory::ModuleTemplate &) -> std::unique_ptr<Module> {
		const auto *typed = dynamic_cast<const AODCrushCollideModuleData *>(data);
		if (!typed)
		{
			throw std::logic_error(name + " without its typed module data");
		}
		return std::make_unique<AODCrushCollide>(thing, typed);
	});
}

AODCrushCollide::AODCrushCollide(Thing *thing, const AODCrushCollideModuleData *data)
	: UpdateModule(thing, data)
	, m_data(data)
{
}

void AODCrushCollide::onCollide(Object *other, const Coord3D *loc, const Coord3D *normal)
{
	(void)loc;
	(void)normal;
	if (!other)
	{
		return;
	}
	Object *self = getObject();
	const PhysicsBehavior *otherPhysics = other->physicsModule();
	if (otherPhysics && otherPhysics->isStunned())
	{
		return;
	}
	static const int oathFulfilled = AIUpdateInterface::modelConditionBit("OATH_FULLFILLED"); // 215
	const PhysicsBehavior *selfPhysics = self->physicsModule();
	if (self->isEffectivelyDead() || conditionSet(*self, oathFulfilled) || (selfPhysics && selfPhysics->isStunned()))
	{
		return;
	}
	if (other->getRelationship(*self) == ALLIES)
	{
		return;
	}
	if (Object *container = self->getContainedBy())
	{
		ContainModuleInterface *contain = container->getContain();
		if (HordeContainInterface *horde = contain ? contain->getHordeContainInterface() : nullptr)
		{
			horde->trackLargeUnit(self, other);
		}
	}
	if (other->isEffectivelyDead() || !otherPhysics)
	{
		return;
	}
	GameLogic &logic = self->logic();
	const unsigned frame = logic.getFrame();
	if (!m_active)
	{
		m_active = true;
		setFiring(*self, true);
		setWakeFrame(self, UPDATE_SLEEP(kHitFrames));
	}
	m_endFrame = frame + kHitFrames;
	const bool special = ObjectFilterMatch::allows(logic, m_data->m_specialObject, *other, self->getControllingPlayer());
	const int size = CrushTemplateInfo::cached(*other).deadCollideSize;
	m_lastHit = other->getID();
	if (special)
	{
		hit(*other, *self, m_data->m_specialDamage, m_data->m_specialDamageType, m_data->m_specialDeathType);
		hit(*self, *other, m_data->m_selfDamage, m_data->m_selfDamageType, m_data->m_selfDeathType);
	}
	else
	{
		hit(*other, *self, m_data->m_damage, m_data->m_damageType, m_data->m_deathType);
	}
	const int kind = size == 0 ? 0 : (size == 1 ? 1 : 2);
	FXEvent fx = FXEventLog::objectEvent(FXEvent::OBJECT_FX, "AODCrushCollide", frame, m_data->m_fx[kind], *other);
	fx.secondary = self->getID();
	logic.fxEvents().emit(fx);
	if (!m_data->m_ocl[kind].empty() && TheObjectCreationListStore)
	{
		if (const ObjectCreationList *ocl = TheObjectCreationListStore->findObjectCreationList(m_data->m_ocl[kind]))
		{
			ocl->create(logic, other, *other->getPosition(), self->getPosition());
		}
	}
}

UpdateSleepTime AODCrushCollide::update()
{
	if (!m_active)
	{
		return UPDATE_SLEEP_FOREVER;
	}
	if (m_endFrame < getObject()->logic().getFrame())
	{
		setFiring(*getObject(), false);
		m_active = false;
	}
	return UPDATE_SLEEP_NONE;
}

void AODCrushCollide::crc(StateHasher &hasher) const
{
	UpdateModule::crc(hasher);
	hasher.addU32(m_endFrame);
	hasher.addU32(m_lastHit);
	hasher.addBool(m_active);
}

// Version 1 is the block an OpenBFME build wrote while the class was an unported shell (UnportedUpdateModule: its call count); version 2 is the port's.
void AODCrushCollide::xfer(Xfer &x)
{
	XferVersion v{ 1, 2 };
	x.xferVersion(v);
	xferUpdateModule(x);
	if (v.current < 2)
	{
		std::uint32_t shellCalls = 0;
		x.xferUnsignedInt(&shellCalls);
		return;
	}
	x.xferUnsignedInt(&m_endFrame);
	x.xferObjectID(&m_lastHit);
	x.xferBool(&m_active);
}
