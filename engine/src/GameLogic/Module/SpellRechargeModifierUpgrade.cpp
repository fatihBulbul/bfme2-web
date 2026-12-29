// OpenBFME. GPL-3.0.
// See GameLogic/Module/SpellRechargeModifierUpgrade.h for the target facts and the addresses.

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif

#include "GameLogic/Module/SpellRechargeModifierUpgrade.h"

#include "Common/INI.h"
#include "Common/Player.h"
#include "Common/StateHash.h"
#include "Common/Thing/ModuleFactory.h"
#include "GameLogic/SnapshotXfer.h"
#include "GameLogic/Object/Object.h"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <stdexcept>

namespace
{
// 0x4B60D5: parsePercentToReal, appended to the vector
void parsePercentageAppend(INI *ini, void *, void *store, const void *)
{
	float value = 0.0f;
	INI::parsePercentToReal(ini, nullptr, &value, nullptr);
	static_cast<std::vector<float> *>(store)->push_back(value);
}

#define SR_OFF(member) (int)offsetof(SpellRechargeModifierUpgradeModuleData, member)
const FieldParse kFieldParse[] = {
	{ "Percentage", parsePercentageAppend, nullptr, SR_OFF(m_percentage) },
	{ "StartsActive", INI::parseBool, nullptr, SR_OFF(m_startsActive) },
	{ "LabelForPalantirString", INI::parseAsciiString, nullptr, SR_OFF(m_labelForPalantirString) },
	{ nullptr, nullptr, nullptr, 0 }
};
#undef SR_OFF
} // namespace

void SpellRechargeModifierUpgradeModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	buildBaseFieldParse(p);
	p.add(kFieldParse);
}

SpellRechargeModifierUpgrade::SpellRechargeModifierUpgrade(Thing *thing, const SpellRechargeModifierUpgradeModuleData *data)
	: UpgradeModule(thing, data)
	, m_data(data)
{
}

// The count, then the modifier: percentage[min(size - 1, max(0, count - 1))]
void SpellRechargeModifierUpgrade::changeCount(Player &player, int by)
{
	PlayerScience &science = player.science();
	science.setRechargeModifierCount(science.rechargeModifierCount() + by);
	if (m_data->m_percentage.empty()) // the original reads before the empty list; no shipped data has one
	{
		return;
	}
	const int last = (int)m_data->m_percentage.size() - 1;
	const int index = std::min(last, std::max(0, science.rechargeModifierCount() - 1));
	science.setRechargeDiscount(m_data->m_percentage[(std::size_t)index]);
}

void SpellRechargeModifierUpgrade::upgradeImplementation()
{
	if (Player *owner = getObject()->getControllingPlayer())
	{
		changeCount(*owner, 1);
	}
}

// 0x4B5E46: the executed flag is left as it is
void SpellRechargeModifierUpgrade::processUpgradeRemoval()
{
	if (!isAlreadyUpgraded())
	{
		return;
	}
	if (Player *owner = getObject()->getControllingPlayer())
	{
		changeCount(*owner, -1);
	}
}

void SpellRechargeModifierUpgrade::onBuildComplete()
{
	if (m_data->m_startsActive)
	{
		upgradeImplementation();
		setUpgradeExecuted(true);
	}
	m_buildComplete = true;
}

// 0x4B5EC4: without an isAlreadyUpgraded test, unlike CostModifierUpgrade
void SpellRechargeModifierUpgrade::onCapture(Player *oldOwner, Player *newOwner)
{
	if (oldOwner)
	{
		changeCount(*oldOwner, -1);
	}
	if (newOwner)
	{
		changeCount(*newOwner, 1);
	}
	setUpgradeExecuted(true);
}

void SpellRechargeModifierUpgrade::crc(StateHasher &h) const
{
	UpgradeModule::crc(h);
	h.addBool(m_buildComplete);
}

// Version 1 is the block an OpenBFME build wrote while the class was an unported shell (UnportedBehaviorModule: the BehaviorModule block alone);
// version 2 is 0x4B5E06's: the build-complete flag, then UpgradeModule's.
void SpellRechargeModifierUpgrade::xfer(Xfer &x)
{
	XferVersion v{ 1, 2 };
	x.xferVersion(v);
	if (v.current < 2)
	{
		xferBehaviorModule(x);
		return;
	}
	x.xferBool(&m_buildComplete);
	UpgradeModule::xfer(x);
}

void SpellRechargeModifierUpgrade::registerClass(ModuleFactory &modules)
{
	const std::string name = "SpellRechargeModifierUpgrade";
	modules.bindTypedData<SpellRechargeModifierUpgradeModuleData>(name, MODULETYPE_BEHAVIOR);
	modules.bindModuleProc(name, MODULETYPE_BEHAVIOR, [](Thing *thing, const ModuleData *data, const ModuleFactory::ModuleTemplate &) -> std::unique_ptr<Module> {
		const auto *typed = dynamic_cast<const SpellRechargeModifierUpgradeModuleData *>(data);
		if (!typed)
		{
			throw std::logic_error("SpellRechargeModifierUpgrade: the module data is not typed");
		}
		return std::make_unique<SpellRechargeModifierUpgrade>(thing, typed);
	});
}
