// OpenBFME. GPL-3.0.
// SpellRechargeModifierUpgrade: the Signal Fire's shorter recharge of the spell book (BFME2 1.06 game.dat; BFME2-Rebuild src/unk/O004B5D0B.cpp).
//   Data (0x4B60FA): UpgradeModuleData + Percentage (+0x118, a list), StartsActive (+0x124), LabelForPalantirString (+0x128).
//   The player holds a count (+0x6FC) and the modifier (+0x6F8). Every change of the count sets the modifier to this module's
//   Percentage[clamp(count - 1, 0, size - 1)]: the building that changed the count last supplies the list, and with the last fire gone the modifier
//   stays at Percentage[0] (the original's max(0, ...)).
//   Read by the recharge of the powers with RESPECT_RECHARGE_TIME_DISCOUNT (0x493733; 0x5894A6 without that test: 1.0 + the modifier) and by the shared
//   timers' product (0x2AC73F). LabelForPalantirString has no reader: the class name occurs once in the executable, in the module factory.
#pragma once

#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/UpgradeModule.h"

#include <string>
#include <vector>

class ModuleFactory;
class Player;
class StateHasher;

class SpellRechargeModifierUpgradeModuleData : public UpgradeModuleData
{
public:
	std::vector<float> m_percentage;       // +0x118
	bool m_startsActive = false;           // +0x124
	std::string m_labelForPalantirString = ">UNSPECIFIED<"; // +0x128
	static void buildFieldParse(MultiIniFieldParse &p);
};

class SpellRechargeModifierUpgrade : public UpgradeModule, public CreateModuleInterface
{
public:
	OBFME_MODULE_XFER(SpellRechargeModifierUpgrade)
	SpellRechargeModifierUpgrade(Thing *thing, const SpellRechargeModifierUpgradeModuleData *data);
	static void registerClass(ModuleFactory &modules);

	CreateModuleInterface *getCreate() override { return this; }
	void onDelete() override { processUpgradeRemoval(); }              // 0x4B59AF
	// CreateModuleInterface
	void onCreate() override {}
	void onBuildComplete() override;                                   // 0x4B5DDC
	void onCapture(Player *oldOwner, Player *newOwner) override;       // 0x4B5EC4
	void crc(StateHasher &h) const override;
	const SpellRechargeModifierUpgradeModuleData *data() const { return m_data; }

protected:
	void upgradeImplementation() override;                             // 0x4B5F9F
	void processUpgradeRemoval() override;                             // 0x4B5E46

private:
	void changeCount(Player &player, int by);
	const SpellRechargeModifierUpgradeModuleData *m_data;
	bool m_buildComplete = false;                                      // +0x20
};
