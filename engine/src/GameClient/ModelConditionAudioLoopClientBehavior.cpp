// OpenBFME. GPL-3.0.
// See GameClient/ModelConditionAudioLoopClientBehavior.h for the target facts and the addresses.

#include "GameClient/ModelConditionAudioLoopClientBehavior.h"

#include "Common/AsciiString.h"
#include "Common/Audio/GameAudio.h"
#include "Common/INI.h"
#include "Common/INIException.h"
#include "Common/Thing/ModuleFactory.h"
#include "GameClient/AnimationSoundClientBehavior.h"
#include "GameClient/Drawable.h"
#include "GameLogic/ContainParseHooks.h"

#include <stdexcept>

namespace
{
bool same(const char *a, const char *b)
{
	return AsciiStringUtil::compareNoCase(a, b) == 0; // _stricmp
}

const FieldParse kFieldParse[] = {
	{ "ModelCondition", ModelConditionAudioLoopClientBehaviorModuleData::parseModelCondition, nullptr, 0 },
	{ nullptr, nullptr, nullptr, 0 }
};

// 0x4CC3E1 .. 0x4CC41F (and 0x4CC431 .. 0x4CC46C): condition names up to the first token that is none; returns that token, null at the end of the line
const char *readConditions(INI *ini, ModelConditionFlags &mask)
{
	const char *tok = ini->getNextTokenOrNull(ini->getSepsColon());
	while (tok)
	{
		const int bit = ModelCondition::indexOf(tok);
		if (bit < 0)
		{
			break;
		}
		mask.set(bit);
		tok = ini->getNextTokenOrNull(ini->getSepsColon());
	}
	return tok;
}
} // namespace

void ModelConditionAudioLoopClientBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	p.add(kFieldParse);
}

std::function<bool(const std::string &)> &ModelConditionAudioLoopClientBehaviorModuleData::soundExists()
{
	static thread_local std::function<bool(const std::string &)> check;
	return check;
}

void ModelConditionAudioLoopClientBehaviorModuleData::parseModelCondition(INI *ini, void *instance, void *, const void *)
{
	ModelConditionAudioLoopClientBehaviorModuleData *data = static_cast<ModelConditionAudioLoopClientBehaviorModuleData *>(instance);
	ModelConditionAudioLoopEntry entry;
	const char *tok = ini->getNextTokenOrNull(ini->getSepsColon());
	while (tok)
	{
		if (same(tok, "Required"))
		{
			tok = readConditions(ini, entry.required);
		}
		else if (same(tok, "Excluded"))
		{
			tok = readConditions(ini, entry.excluded);
		}
		else if (same(tok, "Sound"))
		{
			tok = ini->getNextToken(ini->getSepsColon());
			if (same(tok, "NoSound"))
			{
				continue; // 0x4CC49D: the same token goes round again, so it ends in the exception below (no 1.06 object writes it)
			}
			const std::string name = tok;
			const std::function<bool(const std::string &)> &exists = soundExists() ? soundExists() : TheContainParseHooks().audioEventExists;
			if (!exists)
			{
				throw INIException(8, "ModelCondition line: TheAudio's event table is not installed");
			}
			if (!exists(name))
			{
				throw INIException(3, "Unknown sound %s", name.c_str()); // 0x4CC53F
			}
			entry.sound = name;
			tok = ini->getNextTokenOrNull(ini->getSepsColon());
		}
		else
		{
			throw INIException(5, "Expected one of %s, %s, or %s next", "Required", "Excluded", "Sound"); // 0x4CC555
		}
	}
	data->m_entries.push_back(entry); // 0x4CC50F
}

ModelConditionAudioLoopClientBehavior::ModelConditionAudioLoopClientBehavior(Thing *thing, const ModelConditionAudioLoopClientBehaviorModuleData *data)
	: DrawableModule(thing, data)
	, m_data(data)
{
}

ModelConditionAudioLoopClientBehavior::~ModelConditionAudioLoopClientBehavior()
{
	clear(audio()); // 0x4CC0FE
}

AudioManager *ModelConditionAudioLoopClientBehavior::audio() const
{
	const Drawable *d = getDrawable();
	const AnimationSoundModuleManager *m = d ? d->drawServices().animationSounds : nullptr; // the game's drawables reach TheAudio through it
	return m && m->audio ? m->audio() : nullptr;
}

const std::string &ModelConditionAudioLoopClientBehavior::pick(const ModelConditionAudioLoopClientBehaviorModuleData &data, const ModelConditionFlags &flags)
{
	static const std::string none;
	for (const ModelConditionAudioLoopEntry &e : data.m_entries)
	{
		if (flags.testForAll(e.required) && flags.testForNone(e.excluded)) // 0x1DFE56
		{
			return e.sound;
		}
	}
	return none;
}

void ModelConditionAudioLoopClientBehavior::clear(AudioManager *audio)
{
	if (audio && audio == m_handleOf && m_handle >= AHSV_FirstHandle)
	{
		audio->removeAudioEvent(m_handle);
	}
	m_handle = AHSV_NoSound;
	m_handleOf = nullptr;
	m_current.clear();
}

void ModelConditionAudioLoopClientBehavior::refresh(AudioManager *audio, std::uint32_t drawableId, const ModelConditionFlags &flags)
{
	const std::string &picked = pick(*m_data, flags);
	if (picked == m_current)
	{
		return;
	}
	clear(audio);
	m_current = picked;
	if (!picked.empty() && audio)
	{
		m_handle = audio->playSoundForDrawable(picked, drawableId);
		m_handleOf = audio;
	}
}

void ModelConditionAudioLoopClientBehavior::onModelConditionsChanged(const ModelConditionFlags &flags)
{
	refresh(audio(), (std::uint32_t)getDrawable()->getID(), flags);
}

void ModelConditionAudioLoopClientBehavior::registerClass(ModuleFactory &modules)
{
	modules.bindTypedData<ModelConditionAudioLoopClientBehaviorModuleData>("ModelConditionAudioLoopClientBehavior", MODULETYPE_CLIENT_BEHAVIOR);
	modules.bindModuleProc("ModelConditionAudioLoopClientBehavior", MODULETYPE_CLIENT_BEHAVIOR,
		[](Thing *thing, const ModuleData *data, const ModuleFactory::ModuleTemplate &) -> std::unique_ptr<Module> {
			const auto *typed = dynamic_cast<const ModelConditionAudioLoopClientBehaviorModuleData *>(data);
			if (!typed)
			{
				throw std::logic_error("ModelConditionAudioLoopClientBehavior: the module data is not typed");
			}
			return std::make_unique<ModelConditionAudioLoopClientBehavior>(thing, typed);
		});
}
