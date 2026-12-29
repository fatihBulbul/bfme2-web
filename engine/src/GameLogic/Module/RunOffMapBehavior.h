// OpenBFME. GPL-3.0.
// RunOffMapBehavior (BFME2 1.06 game.dat): a riderless horse leaves the map, and is deleted there. Users in the scope: the riderless horses of Gondor and
// Rohan (goodfactionsubobjects.ini) and the mumakil (mumakil.ini).
//   Data: RunToLocation (no reader), RequiresSpecificTrigger, RunOffMapWaypointName, DieOnMap.
//   onObjectCreated: without RequiresSpecificTrigger the object flees at once. triggerFlee 0x4622FC; Object::runOffMapOrDie (0x298893) is the other caller.
#pragma once

#include "GameLogic/Module/BehaviorModule.h"

#include <string>

class ModuleFactory;
class MultiIniFieldParse;
class StateHasher;

class RunOffMapBehaviorModuleData : public ModuleData
{
public:
	Coord2D m_runToLocation{ 10.0f, 10.0f };
	bool m_requiresSpecificTrigger = false;
	std::string m_runOffMapWaypointName; // + 0x14
	bool m_dieOnMap = false;
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RunOffMapBehavior : public BehaviorModule, public RunOffMapInterface
{
public:
	OBFME_MODULE_XFER(RunOffMapBehavior)
	RunOffMapBehavior(Thing *thing, const RunOffMapBehaviorModuleData *data) : BehaviorModule(thing, data), m_data(data) {}
	static void registerClass(ModuleFactory &modules);
	RunOffMapInterface *getRunOffMapInterface() override { return this; }
	void onObjectCreated() override;
	void triggerFlee() override; // 0x4622FC
	void crc(StateHasher &h) const override;

private:
	const RunOffMapBehaviorModuleData *m_data;
};
