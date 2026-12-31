// BFME2 v1.06 pins for the economy and control bar rows whose RotWK 2.01 twins the older tests hold (OPENBFME_TESTS_BFME2=1 only: 1.06's own data).
#include "doctest.h"

#include "FactATestUtil.h"
#include "HudTestUtil.h"
#include "RetailTestMount.h"

#include "Common/BuildAssistant.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/Economy.h"
#include "GameLogic/Object/Object.h"

#include <string>
#include <vector>

using namespace hudtest;

// 1.06's wargsentry.ini: GrantUpgradeCreate (GiveOnBuildComplete) gives Upgrade_HasWargSentry, whose ObjectCreationUpgrade makes the warg and removes
// Upgrade_WargSentryPurchaseButtonEnable; the warg's death (SlaveWatcherBehavior) swaps the two back. Command_PurchaseNewWargSentry needs the second one.
TEST_CASE("economy106 retail: the Warg Sentry's button is off while its warg lives and buys a new one for 100 after its death")
{
	if (!retailtest::bfme2Only() || !haveWorld("economy106 wargsentry"))
	{
		return;
	}
	SharedWorld &s = shared();
	facta::FactRig r(s, "FactionIsengard");
	const UpgradeTemplate *has = s.world->upgrades().findUpgrade("Upgrade_HasWargSentry");
	const UpgradeTemplate *enable = s.world->upgrades().findUpgrade("Upgrade_WargSentryPurchaseButtonEnable");
	REQUIRE(has != nullptr);
	REQUIRE(enable != nullptr);
	auto wargs = [&] {
		std::vector<Object *> out;
		for (Object *o = r.logic().getFirstObject(); o; o = o->getNextObject())
		{
			if (o->getTemplate()->getName() == "WargSentry" && !o->isDestroyed() && !o->isEffectivelyDead())
			{
				out.push_back(o);
			}
		}
		return out;
	};
	Object *sentry = r.make("IsengardWargSentry", r.spot(2200.0f, 1300.0f, 330.0f));
	REQUIRE(sentry != nullptr);
	sentry->friend_onBuildComplete();
	r.frames(40);
	REQUIRE(wargs().size() == 1u);
	CHECK(sentry->hasUpgrade(has));
	CHECK_FALSE(sentry->hasUpgrade(enable));
	REQUIRE(r.select(sentry));
	const ControlBarButton *b = r.find("Command_PurchaseNewWargSentry");
	REQUIRE(b != nullptr);
	CHECK(b->state == ButtonState::Restricted);

	const ObjectID first = wargs().front()->getID();
	wargs().front()->kill(DAMAGE_UNRESISTABLE, 0);
	r.frames(5);
	CHECK(wargs().empty());
	CHECK_FALSE(sentry->hasUpgrade(has));
	CHECK(sentry->hasUpgrade(enable));
	r.local()->depositMoney(1000);
	r.frames(2);
	b = r.find("Command_PurchaseNewWargSentry");
	REQUIRE(b != nullptr);
	CHECK(b->state == ButtonState::Enabled);
	const unsigned before = r.money();
	REQUIRE(r.press("Command_PurchaseNewWargSentry"));
	r.frames(2);
	CHECK(before - r.money() == 100u); // upgrade.ini Upgrade_HasWargSentry BuildCost
	int waited = 0;
	for (; waited < 100 && wargs().empty(); ++waited)
	{
		r.frames(1);
	}
	REQUIRE(wargs().size() == 1u);
	CHECK(wargs().front()->getID() != first);
	CHECK(sentry->hasUpgrade(has));
	CHECK_FALSE(sentry->hasUpgrade(enable));
}

TEST_CASE("economy106 retail: a Gondor barracks shows its whole 1.06 command set, the Sell button in the Palantir only")
{
	if (!retailtest::bfme2Only() || !haveWorld("economy106 barracks"))
	{
		return;
	}
	SharedWorld &s = shared();
	facta::FactRig r(s, "FactionMen");
	Object *barracks = r.make("GondorBarracks", r.spot(2200.0f, 1300.0f, 330.0f));
	r.frames(3);
	REQUIRE(r.select(barracks));
	r.frames(30);
	std::vector<std::string> arc, side;
	for (const ControlBarButton &b : r.shown())
	{
		REQUIRE(b.button != nullptr);
		CHECK(b.state == ButtonState::Enabled);
		(b.inPalantir ? arc : side).push_back(std::to_string(b.slot + 1) + " " + b.button->m_name);
	}
	// commandset.ini GondorBarracksCommandSet; commandbutton.ini Command_Sell: InPalantir = Yes, its Radial line is commented out
	const std::vector<std::string> radial = { "1 Command_ConstructGondorFighterHorde", "2 Command_ConstructGondorTowerShieldGuardHorde",
		"3 Command_PurchaseTechnologyGondorBasicTraining", "4 Command_PurchaseUpgradeGondorBarracksLevel2" };
	std::vector<std::string> palantir = radial;
	palantir.push_back("6 Command_Sell");
	CHECK(side == radial);
	CHECK(arc == palantir);
}

TEST_CASE("economy106 retail: what the Men's hordes take of the command points and the treasury in 1.06")
{
	if (!retailtest::bfme2Only() || !haveWorld("economy106 command points"))
	{
		return;
	}
	SharedWorld &s = shared();
	facta::FactRig r(s, "FactionMen");
	struct Row
	{
		const char *horde;
		int points;
	};
	// 1.06's object/goodfaction/hordes/men/menhordes.ini, CommandPoints
	// The hordes themselves do not count (1.06 RVA 0x2A7588: 0 unless SELECTABLE, 0 for STRUCTURE and HORDE): their soldiers do, at each soldier's own CommandPoints. The two agree except
	// for the rangers: gondorranger.ini has 6 a man (10 men, also in the summoned horde) next to the horde's 70 / 0, which only a purchase looks at
	const Row rows[] = {
		{ "GondorFighterHorde", 60 }, { "GondorTowerShieldGuardHorde", 60 }, { "GondorArcherHorde", 60 }, { "GondorRangerHorde", 60 },
		{ "GondorKnightHorde", 80 }, { "RohanRohirrimHorde", 80 }, { "GondorRangerHorde_Summoned", 60 },
	};
	float x = 1800.0f;
	for (const Row &row : rows)
	{
		INFO(row.horde);
		const int before = r.local()->commandPoints().getUsage();
		REQUIRE(r.make(row.horde, r.spot(x, 1300.0f, 150.0f)) != nullptr);
		r.frames(1);
		CHECK(r.local()->commandPoints().getUsage() - before == row.points);
		x += 150.0f;
	}
	CHECK(Economy::templateInt(*r.logic().things().findTemplate("GondorRangerHorde"), "CommandPoints") == 70);
	CHECK(Economy::templateInt(*r.logic().things().findTemplate("GondorRangerHorde_Summoned"), "CommandPoints") == 0);
	const ThingTemplate *ranger = r.logic().things().findTemplate("GondorRangerHorde");
	REQUIRE(ranger != nullptr);
	CHECK(BuildAssistant::calcCostToBuild(*ranger, r.local(), nullptr, -1) == 600); // gamedata.ini GONDOR_RANGER_BUILDCOST 600 (1.00: 500)
}
