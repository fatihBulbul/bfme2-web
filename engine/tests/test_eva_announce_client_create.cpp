// OpenBFME unit tests: EvaAnnounceClientCreate (BFME2 1.06 game.dat: table 0x85ECB8, onBuildComplete 0x4C9A51, clientUpdate 0x4C9A82; S-7778).

#include "doctest.h"

#include "HudTestUtil.h"
#include "IniTestUtil.h"
#include "LogicTestUtil.h"
#include "RetailTestMount.h"

#include "Common/Audio/AudioAssetCache.h"
#include "Common/Audio/AudioEntryPoints.h"
#include "Common/Audio/AudioIni.h"
#include "Common/Audio/GameAudio.h"
#include "Common/Audio/SimulatedAudioDevice.h"
#include "Common/Thing/ThingTemplate.h"
#include "GameClient/ClientBehaviorModules.h"
#include "GameClient/DrawableManager.h"
#include "GameClient/Eva.h"
#include "GameClient/EvaAnnounceClientCreate.h"
#include "GameClient/LiveGame.h"
#include "GameLogic/ContainParseHooks.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object/Object.h"

#include <cstdlib>
#include <string>

namespace
{
using Data = EvaAnnounceClientCreateModuleData;
using Announce = EvaAnnounceClientCreate;

const Data *announceData(const ThingTemplate &t)
{
	for (const auto &n : t.clientUpdateModules().nuggets())
	{
		if (const Data *d = dynamic_cast<const Data *>(n.data.get()))
		{
			return d;
		}
	}
	return nullptr;
}

std::string loadAnnounce(logictest::LogicWorld &f, const std::string &name, const std::string &lines)
{
	return f.w.load("Object " + name + "\n  ClientUpdate = EvaAnnounceClientCreate ModuleTag_Eva\n" + lines + "  End\nEnd\n", INI_LOAD_OVERWRITE, name + ".ini");
}

struct EvaNames
{
	ContainParseHooks saved = TheContainParseHooks();
	EvaNames()
	{
		TheContainParseHooks().evaEventIndex = [](const std::string &n) { return n == "Foe" ? 4 : n == "Friend" ? 5 : n == "Mine" ? 6 : -1; };
	}
	~EvaNames() { TheContainParseHooks() = saved; }
};
} // namespace

TEST_CASE("EvaAnnounce: the fields of 1.06 0x85ECB8 and their defaults")
{
	logictest::LogicWorld f;
	ClientBehaviorModules::registerAll(f.w.modules);
	EvaNames names;
	REQUIRE(loadAnnounce(f, "Plain", "").empty());
	const Data *d = announceData(*f.w.get("Plain"));
	REQUIRE(d);
	CHECK(d->m_eventEnemy == -1);
	CHECK(d->m_eventAlly == -1);
	CHECK(d->m_eventOwner == -1);
	CHECK(d->m_delayFrames == 0u);
	CHECK_FALSE(d->m_onlyIfVisible);
	CHECK_FALSE(d->m_countAsFirstSighted);
	CHECK_FALSE(d->m_useObjectsPosition);
	CHECK_FALSE(d->m_createFakeRadarEvent);
	REQUIRE(loadAnnounce(f, "Full",
				"    AnnouncementEventEnemy = Foe\n    AnnouncementEventAlly = None\n    AnnouncementEventOwner = Mine\n    DelayBeforeAnnouncementMS = 1000\n"
				"    OnlyIfVisible = Yes\n    CountAsFirstSightedAnnoucement = Yes\n    UseObjectsPosition = Yes\n    CreateFakeRadarEvent = Yes\n")
				.empty());
	d = announceData(*f.w.get("Full"));
	REQUIRE(d);
	CHECK(d->m_eventEnemy == 4);
	CHECK(d->m_eventAlly == -1);
	CHECK(d->m_eventOwner == 6);
	CHECK(d->m_delayFrames == 5u); // 1000 ms at 5 logic frames a second
	CHECK(d->m_onlyIfVisible);
	CHECK(d->m_countAsFirstSighted);
	CHECK(d->m_useObjectsPosition);
	CHECK(d->m_createFakeRadarEvent);
	CHECK(loadAnnounce(f, "Bad", "    AnnouncementEventAlly = Nobody\n").find("'Nobody'") != std::string::npos);
}

TEST_CASE("EvaAnnounce: one try, at the build frame + the delay (at least 2 frames, never before frame 7); the event by the relationship")
{
	Data d;
	d.m_eventEnemy = 4;
	d.m_eventAlly = 5;
	d.m_eventOwner = 6;
	{
		Announce a(nullptr, &d);
		CHECK_FALSE(a.isWaiting());
		CHECK_FALSE(a.takeDue(100));
		a.onBuildComplete(0);
		CHECK(a.fireFrame() == 7u);
	}
	Announce a(nullptr, &d);
	a.onBuildComplete(100);
	CHECK(a.fireFrame() == 102u);
	a.onBuildComplete(200); // the first call only
	CHECK(a.fireFrame() == 102u);
	CHECK_FALSE(a.takeDue(101));
	CHECK(a.takeDue(102));
	CHECK_FALSE(a.takeDue(103));
	a.onBuildComplete(300);
	CHECK_FALSE(a.isWaiting());
	d.m_delayFrames = 5;
	Announce late(nullptr, &d);
	late.onBuildComplete(100);
	CHECK(late.fireFrame() == 105u);

	CHECK(a.eventFor(true, ENEMIES) == 6);
	CHECK(a.eventFor(false, ENEMIES) == 4);
	CHECK(a.eventFor(false, NEUTRAL) == 4);
	CHECK(a.eventFor(false, ALLIES) == 5);
}

TEST_CASE("EvaAnnounce 1.06 data: the enemy's Sauron is announced once, after his delay; the player's own only by his owner event")
{
	if (!hudtest::haveWorld("EvaAnnounce 1.06 data") || !std::getenv("OPENBFME_TESTS_BFME2"))
	{
		return;
	}
	for (const bool own : { false, true })
	{
		CAPTURE(own);
		auto &shared = hudtest::shared();
		hudtest::Rig rig(shared);
		INIEnvironment env;
		AudioIniState ini;
		env.fileSystem = shared.mount->fs.get();
		ini.registerBlocks(env.blocks);
		INI reader(env);
		ini.loadAll(reader);
		INI evaReader(env);
		ini.loadEva(evaReader);
		AudioAssetCache cache(shared.mount->fs.get(), 16u << 20);
		SimulatedAudioDevice device(&cache);
		AudioManager manager(ini, cache, device, RandomAlgorithm::ZH_CarryChain, 1u);
		Eva eva(ini, manager);
		eva.setLocalSide(rig.local->getSide());
		eva.setLocalPlayerIndex(rig.index());
		struct Bind
		{
			Bind(AudioManager &m, Eva &e) { AudioApi::install(&m); AudioApi::installEva(&e); }
			~Bind() { AudioApi::installEva(nullptr); AudioApi::install(nullptr); }
		} bind(manager, eva);
		Player *owner = own ? rig.local : rig.game->players().findPlayerWithName("Player_2");
		REQUIRE(owner);
		std::string error;
		Object *sauron = rig.game->createObject("MordorSauron", owner->getPlayerIndex(), Coord3D{ 1200.0f, 1200.0f, 0.0f }, 0.0f, &error);
		REQUIRE_MESSAGE(sauron != nullptr, error);
		const Data *d = announceData(*sauron->getTemplate());
		REQUIRE(d);
		CHECK(d->m_eventEnemy == eva.findEvent("EnemySauronSeen"));
		auto frame = [&] {
			rig.logic().runLogicFrame();
			rig.game->refreshClient(200.0, 0.0);
		};
		frame();
		const unsigned before = eva.counters().reported;
		sauron->friend_onBuildComplete();
		const UnsignedInt built = rig.logic().getFrame();
		int saidAt = -1;
		for (int i = 0; i < 40; ++i)
		{
			frame();
			if (saidAt < 0 && eva.counters().reported != before)
			{
				saidAt = (int)rig.logic().getFrame();
			}
		}
		CHECK(eva.counters().reported - before == (own ? 0u : 1u));
		CHECK(d->m_delayFrames == 0u);
		CHECK(d->m_eventAlly == -1);
		CHECK(d->m_eventOwner == -1);
		CHECK(built == 2u);
		CHECK(saidAt == (own ? -1 : 7)); // built + 2, but never before frame 7
	}
}
