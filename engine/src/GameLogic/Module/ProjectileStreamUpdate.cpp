// OpenBFME. GPL-3.0.
// Derived from Command & Conquer Generals Zero Hour, (c) 2001-2003 Electronic Arts Inc., GPL-3.0.
// See GameLogic/Module/ProjectileStreamUpdate.h for the target facts and the addresses.

#include "GameLogic/Module/ProjectileStreamUpdate.h"

#include "Common/Player.h"
#include "Common/StateHash.h"
#include "Common/Thing/ModuleFactory.h"
#include "Common/Thing/ThingFactory.h"
#include "Common/Thing/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/SnapshotXfer.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponState.h"

#include <stdexcept>
#include <string>

void ProjectileStreamUpdateModuleData::buildFieldParse(MultiIniFieldParse &) {} // 1.06: the block has no fields

ProjectileStreamUpdate::ProjectileStreamUpdate(Thing *thing, const ProjectileStreamUpdateModuleData *data)
	: UpdateModule(thing, data)
{
	m_projectileIDs.fill(INVALID_ID); // 0x33EE25
}

void ProjectileStreamUpdate::addProjectile(ObjectID sourceID, ObjectID newID, ObjectID victimID, const Coord3D *victimPos)
{
	if (m_owningObject == INVALID_ID)
	{
		m_owningObject = sourceID;
	}
	const auto push = [this](ObjectID id) {
		m_projectileIDs[(size_t)m_nextFreeIndex] = id;
		m_nextFreeIndex = (m_nextFreeIndex + 1) % MAX_PROJECTILE_STREAM;
	};
	if (victimID != INVALID_ID)
	{
		if (victimID != m_targetObject)
		{
			push(INVALID_ID); // the first shot too: the module starts without a target
			m_targetObject = victimID;
		}
		m_targetPosition = Coord3D{ 0.0f, 0.0f, 0.0f };
	}
	else if (victimPos)
	{
		if (!(m_targetPosition.x == victimPos->x && m_targetPosition.y == victimPos->y && m_targetPosition.z == victimPos->z))
		{
			push(INVALID_ID);
			m_targetPosition = *victimPos;
		}
		m_targetObject = INVALID_ID;
	}
	push(newID);
}

void ProjectileStreamUpdate::cullFrontOfList()
{
	const GameLogic &logic = getObject()->logic();
	while (m_firstValidIndex != m_nextFreeIndex)
	{
		const ObjectID id = m_projectileIDs[(size_t)m_firstValidIndex];
		if (id != INVALID_ID && logic.findObjectByID(id))
		{
			break;
		}
		m_firstValidIndex = (m_firstValidIndex + 1) % MAX_PROJECTILE_STREAM;
	}
}

bool ProjectileStreamUpdate::considerDying() const
{
	return m_firstValidIndex == m_nextFreeIndex && m_owningObject != INVALID_ID && !getObject()->logic().findObjectByID(m_owningObject);
}

UpdateSleepTime ProjectileStreamUpdate::update()
{
	cullFrontOfList();
	if (considerDying())
	{
		getObject()->logic().destroyObject(getObject());
	}
	return UPDATE_SLEEP_NONE;
}

std::vector<Coord3D> ProjectileStreamUpdate::getAllPoints(const std::function<bool(const Object &, Coord3D &)> &position) const
{
	const GameLogic &logic = getObject()->logic();
	std::vector<Coord3D> points;
	for (int i = m_firstValidIndex; i != m_nextFreeIndex; i = (i + 1) % MAX_PROJECTILE_STREAM)
	{
		const ObjectID id = m_projectileIDs[(size_t)i];
		const Object *projectile = id != INVALID_ID ? logic.findObjectByID(id) : nullptr;
		Coord3D p{ 0.0f, 0.0f, 0.0f };
		if (projectile && !position(*projectile, p))
		{
			p = Coord3D{ 0.0f, 0.0f, 0.0f };
		}
		points.push_back(p);
	}
	return points;
}

void ProjectileStreamUpdate::crc(StateHasher &h) const
{
	UpdateModule::crc(h);
	for (ObjectID id : m_projectileIDs)
	{
		h.addU32(id);
	}
	h.addI32(m_nextFreeIndex);
	h.addI32(m_firstValidIndex);
	h.addU32(m_owningObject);
	h.addU32(m_targetObject);
	h.addFloat(m_targetPosition.x);
	h.addFloat(m_targetPosition.y);
	h.addFloat(m_targetPosition.z);
}

// 0x33EF8E: UpdateModule's, then version (1, 2)
void ProjectileStreamUpdate::xfer(Xfer &x)
{
	xferUpdateModule(x);
	SnapshotXfer::version(x, 1, 2);
	for (ObjectID &id : m_projectileIDs)
	{
		x.xferObjectID(&id);
	}
	x.xferInt(&m_nextFreeIndex);
	x.xferInt(&m_firstValidIndex);
	x.xferObjectID(&m_owningObject);
	x.xferObjectID(&m_targetObject);
	SnapshotXfer::coord3D(x, m_targetPosition);
	SnapshotXfer::checkRange(m_nextFreeIndex, 0, MAX_PROJECTILE_STREAM - 1, "ProjectileStreamUpdate m_nextFreeIndex");
	SnapshotXfer::checkRange(m_firstValidIndex, 0, MAX_PROJECTILE_STREAM - 1, "ProjectileStreamUpdate m_firstValidIndex");
}

void ProjectileStreamUpdate::registerClass(ModuleFactory &modules)
{
	const char *name = "ProjectileStreamUpdate";
	modules.bindTypedData<ProjectileStreamUpdateModuleData>(name, MODULETYPE_BEHAVIOR);
	modules.bindModuleProc(name, MODULETYPE_BEHAVIOR, [name](Thing *thing, const ModuleData *data, const ModuleFactory::ModuleTemplate &) -> std::unique_ptr<Module> {
		const ProjectileStreamUpdateModuleData *typed = dynamic_cast<const ProjectileStreamUpdateModuleData *>(data);
		if (!typed)
		{
			throw std::logic_error(std::string(name) + ": the module data is not typed");
		}
		return std::make_unique<ProjectileStreamUpdate>(thing, typed);
	});
}

namespace ProjectileStream
{
void prepareForFiring(GameLogic &logic, Weapon &weapon)
{
	const WeaponTemplate *t = weapon.getTemplate();
	if (!t || t->m_projectileStreamName.empty())
	{
		return;
	}
	Object *owner = weapon.getOwnerID() != INVALID_ID ? logic.findObjectByID(weapon.getOwnerID()) : nullptr;
	if (!owner)
	{
		weapon.setProjectileStreamID(INVALID_ID); // 0x2CC513
		return;
	}
	if (weapon.projectileStreamID() != INVALID_ID && logic.findObjectByID(weapon.projectileStreamID()))
	{
		return;
	}
	weapon.setProjectileStreamID(INVALID_ID); // 0x2CC526
	const ThingTemplate *tt = logic.things().findTemplate(t->m_projectileStreamName);
	if (!tt)
	{
		logic.reportError("weapon " + t->getName() + ": the ProjectileStreamName '" + t->m_projectileStreamName + "' is not an object template");
		return;
	}
	Player *player = owner->getControllingPlayer();
	if (Object *stream = logic.newObject(tt, player ? player->getDefaultTeam() : nullptr, ObjectStatusMaskType{}))
	{
		weapon.setProjectileStreamID(stream->getID()); // 0x2CC571
	}
}

void destroyWeaponStream(GameLogic &logic, Weapon &weapon)
{
	if (weapon.projectileStreamID() == INVALID_ID)
	{
		return;
	}
	if (Object *stream = logic.findObjectByID(weapon.projectileStreamID()))
	{
		logic.destroyObject(stream);
	}
	weapon.setProjectileStreamID(INVALID_ID);
}

void noteShot(GameLogic &logic, ObjectID streamID, const Object &source, const Object &projectile, const Object &victim)
{
	Object *stream = streamID != INVALID_ID ? logic.findObjectByID(streamID) : nullptr;
	ProjectileStreamUpdate *update = stream ? dynamic_cast<ProjectileStreamUpdate *>(stream->findModule("ProjectileStreamUpdate")) : nullptr;
	if (!update)
	{
		return;
	}
	stream->setPosition(source.getPosition()); // 0x33EF86
	update->addProjectile(source.getID(), projectile.getID(), victim.getID(), victim.getPosition());
}
}
