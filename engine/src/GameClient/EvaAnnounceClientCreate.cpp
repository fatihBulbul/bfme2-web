// OpenBFME. GPL-3.0.
// See GameClient/EvaAnnounceClientCreate.h for the target facts and the addresses.

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif

#include "GameClient/EvaAnnounceClientCreate.h"

#include "Common/AsciiString.h"
#include "Common/Audio/AudioEntryPoints.h"
#include "Common/INIException.h"
#include "Common/Thing/ModuleFactory.h"
#include "GameClient/Drawable.h"
#include "GameClient/DrawableManager.h"
#include "GameClient/LogicSnapshot.h"
#include "GameLogic/ContainParseHooks.h"

#include <algorithm>
#include <cstddef>
#include <stdexcept>

namespace
{
// 0x1DEE74: "None" is -1, else an event of Eva.ini
void parseEvaEventID(INI *ini, void *, void *store, const void *)
{
	const std::string name = ini->getNextToken();
	int index = -1;
	if (AsciiStringUtil::compareNoCase(name, "None") != 0)
	{
		const ContainParseHooks &hooks = TheContainParseHooks();
		if (!hooks.evaEventIndex)
		{
			throw INIException(8, "Eva event '%s' cannot be resolved: no TheEva lookup is installed", name.c_str());
		}
		index = hooks.evaEventIndex(name);
		if (index < 0)
		{
			throw INIException(3, "Expected a recognized Eva event name or 'None'; got '%s'", name.c_str());
		}
	}
	*static_cast<int *>(store) = index;
}

#define EA_OFF(member) (int)offsetof(EvaAnnounceClientCreateModuleData, member)
// 0x85ECB8
const FieldParse kFieldParse[] = {
	{ "AnnouncementEventEnemy", parseEvaEventID, nullptr, EA_OFF(m_eventEnemy) },
	{ "AnnouncementEventAlly", parseEvaEventID, nullptr, EA_OFF(m_eventAlly) },
	{ "AnnouncementEventOwner", parseEvaEventID, nullptr, EA_OFF(m_eventOwner) },
	{ "DelayBeforeAnnouncementMS", INI::parseDurationUnsignedInt, nullptr, EA_OFF(m_delayFrames) },
	{ "OnlyIfVisible", INI::parseBool, nullptr, EA_OFF(m_onlyIfVisible) },
	{ "CountAsFirstSightedAnnoucement", INI::parseBool, nullptr, EA_OFF(m_countAsFirstSighted) },
	{ "UseObjectsPosition", INI::parseBool, nullptr, EA_OFF(m_useObjectsPosition) },
	{ "CreateFakeRadarEvent", INI::parseBool, nullptr, EA_OFF(m_createFakeRadarEvent) },
	{ nullptr, nullptr, nullptr, 0 }
};
#undef EA_OFF
} // namespace

void EvaAnnounceClientCreateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	p.add(kFieldParse);
}

EvaAnnounceClientCreate::EvaAnnounceClientCreate(Thing *thing, const EvaAnnounceClientCreateModuleData *data)
	: DrawableModule(thing, data)
	, m_data(data)
{
}

void EvaAnnounceClientCreate::onBuildComplete(UnsignedInt frame)
{
	if (m_scheduled)
	{
		return;
	}
	m_scheduled = true;
	const UnsignedInt least = 2, first = 7;
	m_fireFrame = std::max(frame + std::max(m_data->m_delayFrames, least), first);
}

bool EvaAnnounceClientCreate::takeDue(UnsignedInt frame)
{
	if (m_fireFrame == 0 || m_fireFrame > frame)
	{
		return false;
	}
	m_fireFrame = 0;
	return true;
}

int EvaAnnounceClientCreate::eventFor(bool owner, Relationship relationship) const
{
	if (owner)
	{
		return m_data->m_eventOwner;
	}
	switch (relationship)
	{
	case ENEMIES:
	case NEUTRAL: return m_data->m_eventEnemy;
	case ALLIES: return m_data->m_eventAlly;
	}
	return -1;
}

void EvaAnnounceClientCreate::announce(const LogicSnapshot &snapshot)
{
	const Drawable &d = *getDrawable();
	if (m_data->m_onlyIfVisible && (d.shroudLook().fullyObscured || d.presentedLook(&snapshot, false).hidden))
	{
		return;
	}
	const ObjectSnapshot *rec = snapshot.find(d.getObjectID());
	if (!rec || !snapshot.players)
	{
		return;
	}
	const PlayerView &players = *snapshot.players;
	const int event = eventFor(rec->ownerIndex >= 0 && rec->ownerIndex == players.localIndex,
		(Relationship)players.relationshipOf(players.localIndex, rec->ownerIndex)); // 0x2AD11E
	if (event == -1)
	{
		return;
	}
	const Coord3D at = *d.getPosition();
	AudioApi::reportEvaAt(event, m_data->m_useObjectsPosition ? &at : nullptr, at); // 0x1DE2DA
}

void EvaAnnounceClientCreate::buildComplete(DrawableManager &drawables, ObjectID object, UnsignedInt frame, std::vector<ObjectID> &waiting)
{
	Drawable *d = drawables.findByObject(object);
	if (!d)
	{
		return;
	}
	bool waits = false;
	for (const std::unique_ptr<DrawableModule> &m : d->clientModules())
	{
		if (EvaAnnounceClientCreate *e = dynamic_cast<EvaAnnounceClientCreate *>(m.get()))
		{
			e->onBuildComplete(frame);
			waits = waits || e->isWaiting();
		}
	}
	if (waits && std::find(waiting.begin(), waiting.end(), object) == waiting.end())
	{
		waiting.push_back(object);
	}
}

void EvaAnnounceClientCreate::updateAll(DrawableManager &drawables, const LogicSnapshot &snapshot, std::vector<ObjectID> &waiting)
{
	for (size_t i = 0; i < waiting.size();)
	{
		bool waits = false;
		if (Drawable *d = drawables.findByObject(waiting[i]))
		{
			for (const std::unique_ptr<DrawableModule> &m : d->clientModules())
			{
				if (EvaAnnounceClientCreate *e = dynamic_cast<EvaAnnounceClientCreate *>(m.get()))
				{
					if (e->takeDue(snapshot.frame))
					{
						e->announce(snapshot);
					}
					waits = waits || e->isWaiting();
				}
			}
		}
		if (waits)
		{
			++i;
		}
		else
		{
			waiting.erase(waiting.begin() + (std::ptrdiff_t)i);
		}
	}
}

void EvaAnnounceClientCreate::registerClass(ModuleFactory &modules)
{
	modules.bindTypedData<EvaAnnounceClientCreateModuleData>("EvaAnnounceClientCreate", MODULETYPE_CLIENT_UPDATE);
	modules.bindModuleProc("EvaAnnounceClientCreate", MODULETYPE_CLIENT_UPDATE,
		[](Thing *thing, const ModuleData *data, const ModuleFactory::ModuleTemplate &) -> std::unique_ptr<Module> {
			const auto *typed = dynamic_cast<const EvaAnnounceClientCreateModuleData *>(data);
			if (!typed)
			{
				throw std::logic_error("EvaAnnounceClientCreate: the module data is not typed");
			}
			return std::make_unique<EvaAnnounceClientCreate>(thing, typed);
		});
}
