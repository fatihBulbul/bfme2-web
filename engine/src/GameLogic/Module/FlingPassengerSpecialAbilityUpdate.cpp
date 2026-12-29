// OpenBFME. GPL-3.0.
// See GameLogic/Module/FlingPassengerSpecialAbilityUpdate.h for the target facts and the addresses.

#include "GameLogic/Module/FlingPassengerSpecialAbilityUpdate.h"

#include "Common/INI.h"
#include "Common/Thing/ModuleFactory.h"
#include "GameLogic/Combat/CombatNames.h"
#include "GameLogic/Combat/ObjectWeapons.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/PhysicsBehavior.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/SnapshotXfer.h"
#include "GameLogic/Weapon.h"

#include <cstddef>
#include <stdexcept>

void FlingPassengerSpecialAbilityUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	static const FieldParse kFields[] = {
		{ "FlingPassengerVelocity", INI::parseCoord3D, nullptr, (int)offsetof(FlingPassengerSpecialAbilityUpdateModuleData, m_flingPassengerVelocity) },
		{ "FlingPassengerLandingWarhead", INI::parseAsciiString, nullptr,
			(int)offsetof(FlingPassengerSpecialAbilityUpdateModuleData, m_flingPassengerLandingWarhead) },
		{ nullptr, nullptr, nullptr, 0 },
	};
	SpecialAbilityUpdateModuleData::buildFieldParse(p);
	p.add(kFields);
}

void FlingPassengerSpecialAbilityUpdate::triggerAbilityEffect()
{
	SpecialAbilityUpdate::triggerAbilityEffect();
	Object *obj = getObject();
	ContainModuleInterface *contain = obj->getContain();
	const ContainModuleInterface::ContainedItemsList *items = contain ? contain->getContainedItemsList() : nullptr;
	if (!items || items->empty())
	{
		return;
	}
	Object *passenger = items->front();
	contain->removeFromContain(passenger); // 0x4632D6
	if (!m_fling->m_flingPassengerLandingWarhead.empty())
	{
		const WeaponTemplate *warhead = TheWeaponStore ? TheWeaponStore->findWeaponTemplate(m_fling->m_flingPassengerLandingWarhead) : nullptr;
		if (warhead)
		{
			ObjectWeapons::createAndFireTempWeaponAt(warhead, obj, *passenger);
		}
		else
		{
			obj->logic().noteStop("[data] FlingPassengerLandingWarhead = " + m_fling->m_flingPassengerLandingWarhead + ": no such Weapon");
		}
	}
	if (passenger->isEffectivelyDead())
	{
		static const int kDying = CombatNames::modelCondition("DYING");       // 62
		static const int kSplatted = CombatNames::modelCondition("SPLATTED"); // 122
		passenger->setModelConditionState(kDying, true);
		passenger->setModelConditionState(kSplatted, true);
	}
	else if (PhysicsBehavior *physics = PhysicsBehavior::find(*passenger))
	{
		physics->standUp(); // 0x3906BF
	}
}

// Version 1 is the block an OpenBFME build wrote while the class was an unported shell (UnportedUpdateModule: its call count); version 2 is the port's.
void FlingPassengerSpecialAbilityUpdate::xfer(Xfer &x)
{
	XferVersion v{ 1, 2 };
	x.xferVersion(v);
	if (v.current < 2)
	{
		std::uint32_t shellCalls = 0;
		xferUpdateModule(x);
		x.xferUnsignedInt(&shellCalls);
		return;
	}
	SpecialAbilityUpdate::xfer(x);
}

void FlingPassengerSpecialAbilityUpdate::registerClass(ModuleFactory &modules)
{
	const std::string name = "FlingPassengerSpecialAbilityUpdate";
	modules.bindTypedData<FlingPassengerSpecialAbilityUpdateModuleData>(name, MODULETYPE_BEHAVIOR);
	modules.bindModuleProc(name, MODULETYPE_BEHAVIOR, [](Thing *thing, const ModuleData *data, const ModuleFactory::ModuleTemplate &) -> std::unique_ptr<Module> {
		const FlingPassengerSpecialAbilityUpdateModuleData *typed = dynamic_cast<const FlingPassengerSpecialAbilityUpdateModuleData *>(data);
		if (!typed)
		{
			throw std::logic_error("FlingPassengerSpecialAbilityUpdate: the module data is not typed");
		}
		return std::make_unique<FlingPassengerSpecialAbilityUpdate>(thing, typed);
	});
}
