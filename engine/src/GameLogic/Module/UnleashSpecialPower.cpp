// OpenBFME. GPL-3.0.
// See GameLogic/Module/UnleashSpecialPower.h for the target facts and the addresses.

#include "GameLogic/Module/UnleashSpecialPower.h"

#include "Common/Thing/ModuleFactory.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/SlaveWatcherBehavior.h"
#include "GameLogic/Module/SlavedUpdate.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/SnapshotXfer.h"

#include <stdexcept>

Object *UnleashSpecialPower::slave() const
{
	const SlaveWatcherBehavior *watcher = SlaveWatcherBehavior::of(*getObject());
	return watcher ? getObject()->logic().findObjectByID(watcher->getSlaveID()) : nullptr;
}

bool UnleashSpecialPower::allowsSpecialPowerUse() const
{
	const Object *obj = slave();
	if (!obj || obj->isEffectivelyDead())
	{
		return false;
	}
	for (const std::unique_ptr<BehaviorModule> &m : obj->modules())
	{
		const SlavedUpdateInterface *slaved = dynamic_cast<const SlavedUpdateInterface *>(m.get());
		if (slaved && slaved->isUnleashed())
		{
			return false;
		}
	}
	return true;
}

void UnleashSpecialPower::triggerAbilityEffect()
{
	SpecialAbilityUpdate::triggerAbilityEffect();
	Object *obj = slave();
	if (!obj)
	{
		return;
	}
	for (const std::unique_ptr<BehaviorModule> &m : obj->modules())
	{
		SlavedUpdateInterface *slaved = dynamic_cast<SlavedUpdateInterface *>(m.get());
		if (!slaved)
		{
			continue;
		}
		slaved->unleash();
		if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
		{
			ai->aiHunt(CMD_FROM_AI);
		}
	}
}

// Version 1 is the block an OpenBFME build wrote while the class was an unported shell (UnportedUpdateModule: its call count); version 2 is the port's.
void UnleashSpecialPower::xfer(Xfer &x)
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

void UnleashSpecialPower::registerClass(ModuleFactory &modules)
{
	const std::string name = "UnleashSpecialPower";
	modules.bindTypedData<SpecialAbilityUpdateModuleData>(name, MODULETYPE_BEHAVIOR);
	modules.bindModuleProc(name, MODULETYPE_BEHAVIOR, [](Thing *thing, const ModuleData *data, const ModuleFactory::ModuleTemplate &) -> std::unique_ptr<Module> {
		const SpecialAbilityUpdateModuleData *typed = dynamic_cast<const SpecialAbilityUpdateModuleData *>(data);
		if (!typed)
		{
			throw std::logic_error("UnleashSpecialPower: the module data is not typed");
		}
		return std::make_unique<UnleashSpecialPower>(thing, typed);
	});
}
