// OpenBFME. GPL-3.0.
// See GameLogic/Module/OathbreakersFadeAwayBehavior.h for the target facts and the addresses.

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif

#include "GameLogic/Module/OathbreakersFadeAwayBehavior.h"

#include "Common/StateHash.h"
#include "Common/Thing/ModuleFactory.h"
#include "Common/Thing/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/ObjectTemplateInfo.h"
#include "GameLogic/SimMath.h"
#include "GameLogic/SnapshotXfer.h"

#include <cstddef>
#include <stdexcept>

namespace
{
constexpr unsigned kIdleFrames = 5;

const FieldParse kFadeAwayFieldParse[] = {
	{ "FadeOutTime", INI::parseDurationUnsignedInt, nullptr, (int)offsetof(OathbreakersFadeAwayBehaviorModuleData, m_fadeOutTime) },
	{ nullptr, nullptr, nullptr, 0 }
};

bool oathFulfilled(const Object &obj)
{
	static const int bit = AIUpdateInterface::modelConditionBit("OATH_FULLFILLED"); // 215
	return bit >= 0 && obj.testModelCondition(bit);
}
} // namespace

void OathbreakersFadeAwayBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	p.add(kFadeAwayFieldParse);
}

void OathbreakersFadeAwayBehavior::registerClass(ModuleFactory &modules)
{
	const std::string name = "OathbreakersFadeAwayBehavior";
	modules.bindTypedData<OathbreakersFadeAwayBehaviorModuleData>(name, MODULETYPE_BEHAVIOR);
	modules.bindModuleProc(name, MODULETYPE_BEHAVIOR, [name](Thing *thing, const ModuleData *data, const ModuleFactory::ModuleTemplate &) -> std::unique_ptr<Module> {
		const auto *typed = dynamic_cast<const OathbreakersFadeAwayBehaviorModuleData *>(data);
		if (!typed)
		{
			throw std::logic_error(name + " without its typed module data");
		}
		return std::make_unique<OathbreakersFadeAwayBehavior>(thing, typed);
	});
}

OathbreakersFadeAwayBehavior::OathbreakersFadeAwayBehavior(Thing *thing, const OathbreakersFadeAwayBehaviorModuleData *data)
	: UpdateModule(thing, data)
	, m_data(data)
{
}

UpdateSleepTime OathbreakersFadeAwayBehavior::update()
{
	Object *obj = getObject();
	if (oathFulfilled(*obj))
	{
		if (!m_started)
		{
			static const int member = ObjectTemplateInfoBuilder::objectStatusIndex("HORDE_MEMBER");
			if (!(member >= 0 && obj->testStatus((unsigned)member)))
			{
				if (AIUpdateInterface *ai = obj->getAIUpdateInterface())
				{
					ai->aiBusy(CMD_FROM_AI);
				}
			}
			m_started = true;
		}
		const unsigned frames = m_data->m_fadeOutTime > 1 ? m_data->m_fadeOutTime : 1;
		m_opacity = SimMath::fstpDword(SimMath::pc24SubW(m_opacity, SimMath::pc24DivW(1.0, SimMath::fildU32(frames))));
		GameLogic &logic = obj->logic();
		if (m_opacity < 0.0f)
		{
			m_opacity = 0.0f;
			Object *producer = logic.findObjectByID(obj->getProducerID());
			if (producer && producer->isKindOfName("HORDE") && obj->getContainedBy() == producer)
			{
				if (ContainModuleInterface *contain = producer->getContain())
				{
					contain->removeFromContain(obj);
				}
			}
			logic.destroyObject(obj);
		}
		else if (ObjectClientHooks *client = obj->clientHooks())
		{
			client->setDrawableOpacity(*obj, m_opacity);
		}
	}
	if (obj->isEffectivelyDead())
	{
		return UPDATE_SLEEP_FOREVER;
	}
	return oathFulfilled(*obj) ? UPDATE_SLEEP_NONE : UPDATE_SLEEP(kIdleFrames);
}

void OathbreakersFadeAwayBehavior::crc(StateHasher &hasher) const
{
	UpdateModule::crc(hasher);
	hasher.addBool(m_started);
	hasher.addFloat(m_opacity);
}

// Version 1 is the block an OpenBFME build wrote while the class was an unported shell (UnportedUpdateModule: its call count); version 2 is the port's.
void OathbreakersFadeAwayBehavior::xfer(Xfer &x)
{
	XferVersion v{ 1, 2 };
	x.xferVersion(v);
	xferUpdateModule(x);
	if (v.current < 2)
	{
		std::uint32_t shellCalls = 0;
		x.xferUnsignedInt(&shellCalls);
		return;
	}
	x.xferBool(&m_started);
	x.xferReal(&m_opacity);
}
