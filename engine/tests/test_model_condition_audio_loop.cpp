// OpenBFME unit tests: ModelConditionAudioLoopClientBehavior (BFME2 1.06 game.dat: parse 0x4CC371, pick 0x4CBE66, refresh 0x4CBFC7, clear 0x4CBF9A; S-7778).

#include "doctest.h"

#include "HudTestUtil.h"
#include "IniTestUtil.h"
#include "LogicTestUtil.h"
#include "RetailTestMount.h"

#include "Common/Audio/AudioAssetCache.h"
#include "Common/Audio/AudioIni.h"
#include "Common/Audio/GameAudio.h"
#include "Common/Audio/SimulatedAudioDevice.h"
#include "Common/Thing/ThingTemplate.h"
#include "GameClient/ClientBehaviorModules.h"
#include "GameClient/DrawableManager.h"
#include "GameClient/LiveGame.h"
#include "GameClient/LiveGameAudio.h"
#include "GameClient/ModelConditionAudioLoopClientBehavior.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object/Object.h"

#include <cstdlib>
#include <string>
#include <vector>

namespace
{
using Data = ModelConditionAudioLoopClientBehaviorModuleData;
using Loop = ModelConditionAudioLoopClientBehavior;

const Data *loopData(const ThingTemplate &t)
{
	for (const auto &n : t.clientBehaviorModules().nuggets())
	{
		if (const Data *d = dynamic_cast<const Data *>(n.data.get()))
		{
			return d;
		}
	}
	return nullptr;
}

std::string loadLoop(logictest::LogicWorld &f, const std::string &name, const std::string &lines)
{
	return f.w.load("Object " + name + "\n  ClientBehavior = ModelConditionAudioLoopClientBehavior ModuleTag_Loop\n" + lines + "  End\nEnd\n", INI_LOAD_OVERWRITE, name + ".ini");
}

ModelConditionFlags flagsOf(std::initializer_list<const char *> names)
{
	ModelConditionFlags f;
	for (const char *n : names)
	{
		const int bit = ModelCondition::indexOf(n);
		REQUIRE(bit >= 0);
		f.set(bit);
	}
	return f;
}

struct SoundCheck
{
	SoundCheck()
	{
		Data::soundExists() = [](const std::string &n) { return n == "Cheer" || n == "Taunt"; };
	}
	~SoundCheck() { Data::soundExists() = nullptr; }
};

// the world's own audio, as the game mounts it
struct RetailAudio
{
	INIEnvironment env;
	AudioIniState ini;
	std::unique_ptr<AudioAssetCache> cache;
	std::unique_ptr<SimulatedAudioDevice> device;
	std::unique_ptr<AudioManager> mgr;
	RetailAudio()
	{
		retailtest::Mount *mount = hudtest::shared().mount;
		env.fileSystem = mount->fs.get();
		ini.registerBlocks(env.blocks);
		INI reader(env);
		ini.loadAll(reader);
		cache = std::make_unique<AudioAssetCache>(mount->fs.get(), 32u << 20);
		device = std::make_unique<SimulatedAudioDevice>(cache.get());
		mgr = std::make_unique<AudioManager>(ini, *cache, *device, RandomAlgorithm::ZH_CarryChain, 3);
		mgr->enableEventLog(true);
	}
	// the addAudioEvent requests for `event` during the last frames() call
	int requests(const std::string &event)
	{
		int n = 0;
		for (const AudioLogEntry &e : log)
		{
			n += e.event == event && !e.play && !e.volume ? 1 : 0;
		}
		return n;
	}
	void take() { log = mgr->takeEventLog(); }
	std::vector<AudioLogEntry> log;
};
} // namespace

TEST_CASE("ModelConditionAudioLoop: the ModelCondition line (1.06 0x4CC371): Required / Excluded lists and the Sound in any order, and its three errors")
{
	logictest::LogicWorld f;
	ClientBehaviorModules::registerAll(f.w.modules);
	SoundCheck sounds;
	REQUIRE(loadLoop(f, "Soldier",
				"    ModelCondition = Required:EMOTION_CELEBRATING	Excluded:DYING ENGAGED	Sound:Cheer\n"
				"    ModelCondition = REQUIRED:MOVING ATTACKING Sound:Taunt\n")
				.empty());
	const Data *d = loopData(*f.w.get("Soldier"));
	REQUIRE(d);
	REQUIRE(d->m_entries.size() == 2);
	CHECK(d->m_entries[0].sound == "Cheer");
	CHECK(d->m_entries[0].required == flagsOf({ "EMOTION_CELEBRATING" }));
	CHECK(d->m_entries[0].excluded == flagsOf({ "DYING", "ENGAGED" }));
	CHECK(d->m_entries[1].sound == "Taunt");
	CHECK(d->m_entries[1].required == flagsOf({ "MOVING", "ATTACKING" }));
	CHECK_FALSE(d->m_entries[1].excluded.any());
	CHECK(loadLoop(f, "Bad1", "    ModelCondition = Required:DYING Sound:Nope\n").find("Unknown sound Nope") != std::string::npos);
	const std::string expected = "Expected one of Required, Excluded, or Sound next";
	CHECK(loadLoop(f, "Bad2", "    ModelCondition = Required:DYING Frames:2 Sound:Cheer\n").find(expected) != std::string::npos);
	CHECK(loadLoop(f, "Bad3", "    ModelCondition = Required:DYING Sound:NoSound\n").find(expected) != std::string::npos); // 0x4CC49D: the token goes round again
}

TEST_CASE("ModelConditionAudioLoop: the first entry whose required conditions are all set and whose excluded ones are not (1.06 0x4CBE66)")
{
	Data d;
	d.m_entries.push_back({ "Cheer", flagsOf({ "EMOTION_CELEBRATING" }), flagsOf({ "DYING", "ENGAGED" }) });
	d.m_entries.push_back({ "Taunt", flagsOf({ "MOVING", "ATTACKING" }), ModelConditionFlags() });
	CHECK(Loop::pick(d, ModelConditionFlags()).empty());
	CHECK(Loop::pick(d, flagsOf({ "MOVING" })).empty());
	CHECK(Loop::pick(d, flagsOf({ "MOVING", "ATTACKING" })) == "Taunt");
	CHECK(Loop::pick(d, flagsOf({ "MOVING", "ATTACKING", "EMOTION_CELEBRATING" })) == "Cheer");
	CHECK(Loop::pick(d, flagsOf({ "EMOTION_CELEBRATING", "ENGAGED" })).empty());
	CHECK(Loop::pick(d, flagsOf({ "MOVING", "ATTACKING", "EMOTION_CELEBRATING", "DYING" })) == "Taunt");
}

TEST_CASE("ModelConditionAudioLoop 1.06 data: a building that turns to RUBBLE plays BuildingSink once; a soldier's cheer loop starts with the condition and stops with it")
{
	if (!hudtest::haveWorld("ModelConditionAudioLoop 1.06 data") || !std::getenv("OPENBFME_TESTS_BFME2"))
	{
		return;
	}
	hudtest::Rig game(hudtest::shared());
	RetailAudio a;
	LiveGameAudio att(*game.game, *a.mgr);
	const Coord3D p{ 1200.0f, 1200.0f, 0.0f };
	std::string error;
	Object *tower = game.game->createObject("BaradDur1", game.index(), p, 0.0f, &error);
	REQUIRE_MESSAGE(tower != nullptr, error);
	Object *soldier = game.game->createObject("DwarvenGuardian", game.index(), Coord3D{ 1300.0f, 1300.0f, 0.0f }, 0.0f, &error);
	REQUIRE_MESSAGE(soldier != nullptr, error);
	a.mgr->setListenerPosition(*soldier->getPosition(), Coord3D{ 0.0f, 1.0f, 0.0f });
	double t = 0.0;
	auto frames = [&](int n) {
		for (int i = 0; i < n; ++i)
		{
			game.logic().runLogicFrame();
			game.game->refreshClient(200.0, 0.0);
			t += 200.0;
			a.device->setTime(t);
			a.mgr->update(t);
		}
		a.take();
	};
	const std::string cheer = "EmotionDwarfCompilationVoxCheerSinglesLoop";
	const int rubble = ModelCondition::indexOf("RUBBLE"), celebrating = ModelCondition::indexOf("EMOTION_CELEBRATING"), engaged = ModelCondition::indexOf("ENGAGED");
	const Data *d = loopData(*tower->getTemplate());
	REQUIRE(d);
	REQUIRE(d->m_entries.size() == 1);
	CHECK(d->m_entries[0].sound == "BuildingSink");
	CHECK(d->m_entries[0].required == flagsOf({ "RUBBLE" }));
	frames(3);
	CHECK(a.requests("BuildingSink") == 0);
	CHECK(a.requests(cheer) == 0);

	tower->setModelConditionState(rubble, true);
	frames(2);
	CHECK(a.requests("BuildingSink") == 1);
	tower->setModelConditionState(ModelCondition::indexOf("NIGHT"), true); // another change, the same pick: nothing new
	frames(2);
	CHECK(a.requests("BuildingSink") == 0);

	soldier->setModelConditionState(celebrating, true);
	frames(1);
	CHECK(a.requests(cheer) == 1);
	const Loop *loop = nullptr;
	for (const auto &m : game.game->drawables().findByObject(soldier->getID())->clientModules())
	{
		loop = loop ? loop : dynamic_cast<const Loop *>(m.get());
	}
	REQUIRE(loop);
	const AudioHandle first = loop->handle();
	CHECK(first >= AHSV_FirstHandle);
	CHECK(a.mgr->isCurrentlyPlaying(first));
	soldier->setModelConditionState(engaged, true); // excluded
	frames(1);
	CHECK(a.requests(cheer) == 0);
	CHECK(loop->current().empty());
	CHECK(loop->handle() == AHSV_NoSound);
	CHECK_FALSE(a.mgr->isCurrentlyPlaying(first));
	soldier->setModelConditionState(engaged, false);
	frames(1);
	CHECK(a.requests(cheer) == 1);
	const AudioHandle second = loop->handle();
	CHECK(second > first);
	CHECK(a.mgr->isCurrentlyPlaying(second));
	game.logic().destroyObject(soldier); // the module's destructor removes the sound (0x4CC0FE)
	frames(2);
	CHECK_FALSE(a.mgr->isCurrentlyPlaying(second));
}
