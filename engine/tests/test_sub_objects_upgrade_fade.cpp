// SubObjectsUpgrade's fade (BFME2 1.06): the rates 0x4B4DBF gives the drawable and the records the draw module steps (0xC445D, 0xB38F9). Every
// expected value is worked out by hand from those bodies.

#include "GameClient/SubObjectFade.h"
#include "GameLogic/Module/SubObjectsUpgradeFade.h"
#include "doctest.h"

#include <vector>

TEST_CASE("sub object fade: the rates follow 0x4B4DBF")
{
	using SubObjectsUpgradeFade::rates;
	// the constructor's default of half a second is 15 client frames; no wait
	SubObjectsUpgradeFade::Rates r = rates(0.5f, 0.0f, false, true, 0, 0);
	CHECK(r.fade == 1.0f / 0.5f / 30.0f);
	CHECK(r.wait == 0.0f);
	r = rates(2.0f, 1.0f, false, true, 0, 0);
	CHECK(r.fade == 1.0f / 2.0f / 30.0f);
	CHECK(r.wait == 1.0f / 1.0f / 30.0f);
	// FadeTimeInSeconds = 0 is no fade, the wait alone is kept
	r = rates(0.0f, 1.0f, false, true, 0, 0);
	CHECK(r.fade == 0.0f);
	CHECK(r.wait == 1.0f / 30.0f);
	// SkipFadeOnCreate: both 0
	r = rates(0.5f, 1.0f, true, true, 100, 0);
	CHECK(r.fade == 0.0f);
	CHECK(r.wait == 0.0f);
	// without a producer the first three logic frames of the object have no fade
	CHECK(rates(0.5f, 0.0f, false, false, 12, 10).fade == 0.0f);
	CHECK(rates(0.5f, 0.0f, false, false, 13, 10).fade == 1.0f / 0.5f / 30.0f);
	CHECK(rates(0.5f, 0.0f, false, true, 10, 10).fade == 1.0f / 0.5f / 30.0f);
}

TEST_CASE("sub object fade: a record keeps its opacity, waits, then steps to its end")
{
	std::vector<SubObjectRecord> list;
	SubObjectFade::record(list, "Shield", true, 0.0f, 0.0f); // CurDrawableHideSubObjectPermanently
	REQUIRE(list.size() == 1);
	CHECK(list[0].opacity == 0.0001f); // 0xBBB9B0
	SubObjectFade::record(list, "SHIELD", false, 0.25f, 0.5f); // _strcmpi: the same record
	REQUIRE(list.size() == 1);
	SubObjectRecord &r = list[0];
	CHECK_FALSE(r.hide);
	CHECK(r.opacity == 0.0001f);
	CHECK(r.wait == 1.0f);
	CHECK_FALSE(SubObjectFade::step(r)); // the wait: 1 -> 0.5 -> 0, the opacity stands
	CHECK(r.wait == 0.5f);
	CHECK_FALSE(SubObjectFade::step(r));
	CHECK(r.wait == 0.0f);
	CHECK(r.opacity == 0.0001f);
	float o = 0.0001f;
	for (int i = 0; i < 3; ++i)
	{
		o += 0.25f;
		CHECK(SubObjectFade::step(r));
		CHECK(r.opacity == o);
	}
	CHECK(SubObjectFade::step(r));
	CHECK(r.opacity == 1.0f); // 1.0001 is cut to 1

	// a new record of a show starts at 0.9999 and of a hide at 0.0001: the first step ends either
	SubObjectFade::record(list, "Blade", false, 0.1f, 0.0f);
	CHECK(list[1].opacity == 0.9999f); // 0xBCA400
	CHECK(SubObjectFade::step(list[1]));
	CHECK(list[1].opacity == 1.0f);
	SubObjectFade::record(list, "Club", true, -0.1f, 0.0f);
	CHECK(SubObjectFade::step(list[2]));
	CHECK(list[2].opacity == 0.0f);
}
