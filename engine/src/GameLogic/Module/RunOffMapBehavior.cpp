// OpenBFME. GPL-3.0.
// See GameLogic/Module/RunOffMapBehavior.h for the target facts and the addresses.

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif

#include "GameLogic/Module/RunOffMapBehavior.h"

#include "Common/INI.h"
#include "Common/StateHash.h"
#include "Common/Thing/ModuleFactory.h"
#include "GameLogic/AI/AIPathfind.h"
#include "GameLogic/AI/AIWorld.h"
#include "GameLogic/Combat/CombatNames.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Map/TerrainLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/SimMath.h"
#include "GameLogic/SnapshotXfer.h"

#include <cstddef>
#include <stdexcept>

namespace
{
const float kRunDistance = 500.0f; // 0x7C7A54

const FieldParse kRunOffMapFieldParse[] = { // 0x842F70
	{ "RunToLocation", INI::parseCoord2D, nullptr, (int)offsetof(RunOffMapBehaviorModuleData, m_runToLocation) },
	{ "RequiresSpecificTrigger", INI::parseBool, nullptr, (int)offsetof(RunOffMapBehaviorModuleData, m_requiresSpecificTrigger) },
	{ "RunOffMapWaypointName", INI::parseAsciiString, nullptr, (int)offsetof(RunOffMapBehaviorModuleData, m_runOffMapWaypointName) },
	{ "DieOnMap", INI::parseBool, nullptr, (int)offsetof(RunOffMapBehaviorModuleData, m_dieOnMap) },
	{ nullptr, nullptr, nullptr, 0 }
};
} // namespace

void RunOffMapBehaviorModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	p.add(kRunOffMapFieldParse);
}

void RunOffMapBehavior::registerClass(ModuleFactory &modules)
{
	const std::string name = "RunOffMapBehavior";
	modules.bindTypedData<RunOffMapBehaviorModuleData>(name, MODULETYPE_BEHAVIOR);
	modules.bindModuleProc(name, MODULETYPE_BEHAVIOR, [name](Thing *thing, const ModuleData *data, const ModuleFactory::ModuleTemplate &) -> std::unique_ptr<Module> {
		const auto *typed = dynamic_cast<const RunOffMapBehaviorModuleData *>(data);
		if (!typed)
		{
			throw std::logic_error(name + " without its typed module data");
		}
		return std::make_unique<RunOffMapBehavior>(thing, typed);
	});
}

// 0x462213
void RunOffMapBehavior::onObjectCreated()
{
	if (!m_data->m_requiresSpecificTrigger)
	{
		triggerFlee();
	}
}

// 0x4622FC
void RunOffMapBehavior::triggerFlee()
{
	Object *obj = getObject();
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai)
	{
		return;
	}
	GameLogic &logic = obj->logic();
	const TerrainLogic *terrain = logic.terrain();
	Coord3D target;
	if (const Waypoint *w = terrain ? terrain->findWaypointByName(m_data->m_runOffMapWaypointName) : nullptr)
	{
		target = w->location;
	}
	else
	{
		const Coord3D &p = *obj->getPosition();
		const Coord2D dir = ai->locomotorHost().getUnitDirectionVector2D(); // 0x30A25F
		target.x = SimMath::addf32(p.x, SimMath::mulf32(dir.x, kRunDistance));
		target.y = SimMath::addf32(p.y, SimMath::mulf32(dir.y, kRunDistance));
		target.z = logic.getGroundHeight(target.x, target.y);
	}
	AIWorld *world = logic.aiWorld();
	if (world && !world->pathfinder().quickDoesPathExist(ai->adapter(), obj->getPosition(), &target, nullptr)) // 0x2F477E
	{
		const ActiveBody *body = dynamic_cast<const ActiveBody *>(obj->getBodyModule());
		if (Object *killer = body ? logic.findObjectByID(body->lastDamager()) : nullptr)
		{
			killer->scoreTheKill(*obj, 1);
		}
		obj->kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
		return;
	}
	if (m_data->m_dieOnMap)
	{
		ai->aiMoveToAndDie(target, CMD_FROM_AI);
	}
	else
	{
		ai->aiMoveToAndDelete(target, CMD_FROM_AI);
	}
	obj->setStatus((unsigned)CombatNames::status("FLEE_OFF_MAP"), true); // 0x32
	static const int kRunning = CombatNames::modelCondition("RUNNING_OFF_MAP"); // 252
	obj->setModelConditionState(kRunning, true);
}

void RunOffMapBehavior::crc(StateHasher &h) const
{
	BehaviorModule::crc(h);
}

// No field of its own (the shell of the unported class wrote the same block)
void RunOffMapBehavior::xfer(Xfer &x)
{
	XferVersion v{ 1, 1 };
	x.xferVersion(v);
	xferBehaviorModule(x);
}
