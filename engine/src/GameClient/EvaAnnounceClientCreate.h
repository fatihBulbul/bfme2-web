// OpenBFME. GPL-3.0.
//
// EvaAnnounceClientCreate, from the 1.06 game.dat (RVAs are 1.06's): a ClientUpdate module that has the announcer say an object is there (the dropped
// Ring, Gollum, the summoned heroes and beasts). Client presentation: no simulation state (S-7778).
//   data (ctor 0x4C999D, table 0x85ECB8): AnnouncementEventEnemy / Ally / Owner (+8 / +0xC / +0x10, default -1), DelayBeforeAnnouncementMS (+0x14, in
//     frames), OnlyIfVisible, CountAsFirstSightedAnnoucement, UseObjectsPosition, CreateFakeRadarEvent (+0x18 .. +0x1B, default No). No code of the module
//     reads CreateFakeRadarEvent. CountAsFirstSightedAnnoucement sets the drawable's status 0x80, which only Drawable::onComingOutOfShroud (0x27893E, not
//     ported) reads: see S-7778.
//   onBuildComplete (0x4C9A51): the first call sets the frame of the announcement: now + the delay, at least 2 frames later and not before frame 7.
//   clientUpdate (0x4C9A82): once that frame is reached, one try: nothing when OnlyIfVisible and the drawable is fully obscured by the shroud (+0x440) or
//     hidden (0x270260); the owner's event for the local player's object, the allies' for an ally's, the enemies' for an enemy's or a neutral one.
#pragma once

#include "Common/INI.h"
#include "Common/INIDataTypes.h"
#include "Common/Module.h"
#include "GameLogic/ObjectTypes.h"

#include <vector>

class DrawableManager;
class ModuleFactory;
struct LogicSnapshot;

class EvaAnnounceClientCreateModuleData : public ModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p);

	int m_eventEnemy = -1;            ///< +0x8
	int m_eventAlly = -1;             ///< +0xC
	int m_eventOwner = -1;            ///< +0x10
	UnsignedInt m_delayFrames = 0;    ///< +0x14
	bool m_onlyIfVisible = false;     ///< +0x18
	bool m_countAsFirstSighted = false; ///< +0x19
	bool m_useObjectsPosition = false; ///< +0x1A
	bool m_createFakeRadarEvent = false; ///< +0x1B
};

class EvaAnnounceClientCreate : public DrawableModule
{
public:
	EvaAnnounceClientCreate(Thing *thing, const EvaAnnounceClientCreateModuleData *data);

	void onBuildComplete(UnsignedInt frame); ///< 0x4C9A51
	bool isWaiting() const { return m_fireFrame != 0; } ///< 0xA7801: the client updates a module that is not asleep
	bool takeDue(UnsignedInt frame);         ///< 0x4C9A82's first half: true once, when the frame is reached
	int eventFor(bool owner, Relationship relationship) const; ///< -1: none
	UnsignedInt fireFrame() const { return m_fireFrame; }

	// ClientEvent::BUILD_COMPLETE: the drawable's modules are told; the drawable waits in `waiting` until its announcement is due
	static void buildComplete(DrawableManager &drawables, ObjectID object, UnsignedInt frame, std::vector<ObjectID> &waiting);
	// the client update of the waiting drawables, after the snapshot reached them
	static void updateAll(DrawableManager &drawables, const LogicSnapshot &snapshot, std::vector<ObjectID> &waiting);

	static void registerClass(ModuleFactory &modules);

private:
	void announce(const LogicSnapshot &snapshot);

	const EvaAnnounceClientCreateModuleData *m_data;
	UnsignedInt m_fireFrame = 0; ///< +0x10
	bool m_scheduled = false;    ///< +0x14
};
