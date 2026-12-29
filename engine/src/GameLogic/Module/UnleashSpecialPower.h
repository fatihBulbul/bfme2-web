// OpenBFME. GPL-3.0. UnleashSpecialPower, BFME2 1.06 (IsengardWargSentry: "unleash the warg").
// A SpecialAbilityUpdate without members or data fields of its own (constructor 0x4CE006, size 0x88, xfer 0x4CE0BE: the base's). Its two overrides:
//   * the special power update interface's slot 8, allowsSpecialPowerUse (0x4CE0D9): true only when the owner's SlaveWatcherBehavior names a slave that
//     exists, is not effectively dead (+ 0x438 bit 0) and none of whose modules with a slaved interface (module slot 26) is unleashed already (slaved slot 7).
//     It does not ask the base's test
//   * triggerAbilityEffect (0x4CE18A): the base's, then for the same slave every module with a slaved interface is unleashed (slaved slot 6: SlavedUpdate
//     sleeps from its next update on) and, when the slave has an AI (+ 0x258), it hunts (aiHunt, from the AI)
#pragma once
#include "GameLogic/Module/SpecialAbilityModules.h"

class UnleashSpecialPower : public SpecialAbilityUpdate
{
public:
	OBFME_MODULE_XFER(UnleashSpecialPower)
	UnleashSpecialPower(Thing *thing, const SpecialAbilityUpdateModuleData *data)
		: SpecialAbilityUpdate(thing, data)
	{
	}
	bool allowsSpecialPowerUse() const override;
	static void registerClass(ModuleFactory &modules);

protected:
	void triggerAbilityEffect() override;

private:
	Object *slave() const;
};
