// OpenBFME. GPL-3.0.
//
// ModelConditionAudioLoopClientBehavior, from the 1.06 game.dat (RVAs are 1.06's). Client presentation: no simulation state (S-7778).
//   data   +0x8 the entries of the repeated `ModelCondition` field (0x4CC371): a sound, the conditions it needs (+4) and the ones that refuse it (+0x50).
//   module +0x14 the handle of the playing sound, +0x18 the sound of the entry picked last.
//   pick (0x4CBE66): the first entry whose required conditions are all in the drawable's flags and none of whose excluded ones is.
//   refresh (0x4CBFC7): nothing while the picked sound stays the same; else the held sound is removed (0x4CBF9A: TheAudio vslot 0x6C, only a handle of a
//     real sound, >= 5) and the new one is added for the drawable (vslot 0x64). A sound that ended by itself is not started again.
//   It runs as the drawable's model condition listener (0x4CC06C, called by Drawable::updateDrawable's flush 0x27566B); the destructor (0x4CC0FE) removes
//   the held sound.
#pragma once

#include "Common/Audio/AudioEventRTS.h"
#include "Common/INI.h"
#include "Common/INIDataTypes.h"
#include "Common/Module.h"
#include "Common/ModelState.h"
#include "GameClient/Drawable.h"

#include <functional>
#include <string>
#include <vector>

class AudioManager;
class ModuleFactory;

struct ModelConditionAudioLoopEntry
{
	std::string sound; ///< +0; empty: the null reference
	ModelConditionFlags required; ///< +0x4
	ModelConditionFlags excluded; ///< +0x50
};

class ModelConditionAudioLoopClientBehaviorModuleData : public ModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseModelCondition(INI *ini, void *instance, void *store, const void *userData); ///< 0x4CC371
	// a test's own event table; unset: the world's (ContainParseHooks::audioEventExists)
	static std::function<bool(const std::string &)> &soundExists();

	std::vector<ModelConditionAudioLoopEntry> m_entries; ///< +0x8
};

class ModelConditionAudioLoopClientBehavior : public DrawableModule, public ModelConditionListener
{
public:
	ModelConditionAudioLoopClientBehavior(Thing *thing, const ModelConditionAudioLoopClientBehaviorModuleData *data);
	~ModelConditionAudioLoopClientBehavior() override; ///< 0x4CC0FE

	void onModelConditionsChanged(const ModelConditionFlags &flags) override; ///< 0x4CC06C

	static const std::string &pick(const ModelConditionAudioLoopClientBehaviorModuleData &data, const ModelConditionFlags &flags); ///< 0x4CBE66
	void refresh(AudioManager *audio, std::uint32_t drawableId, const ModelConditionFlags &flags); ///< 0x4CBFC7
	void clear(AudioManager *audio); ///< 0x4CBF9A

	AudioHandle handle() const { return m_handle; }
	const std::string &current() const { return m_current; }

	static void registerClass(ModuleFactory &modules);

private:
	AudioManager *audio() const;

	const ModelConditionAudioLoopClientBehaviorModuleData *m_data;
	AudioHandle m_handle = AHSV_NoSound; ///< +0x14 (1 at construction, 0x4CBECA)
	std::string m_current;               ///< +0x18
	// Platform/Port: retail's TheAudio lives as long as the game; the port's manager can be attached and detached, and a handle means nothing to another one
	AudioManager *m_handleOf = nullptr;
};
