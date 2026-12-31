// OpenBFME. GPL-3.0.
// Derived from Command & Conquer Generals Zero Hour, (c) 2001-2003 Electronic Arts Inc., GPL-3.0.
//
// ProjectileStreamUpdate: the object a weapon with a ProjectileStreamName keeps while it lives (1.06 data: the Fire Drake's FireDrakeFlame and its
// FlamethrowerProjectileStream). It remembers the weapon's projectiles in the order they were fired; W3DProjectileStreamDraw joins them with a textured line.
//
// TARGET FACTS (BFME2 1.06 game.dat, RVAs):
//   * module (ctor 0x33EE25): twenty projectile ids (+0x20), the next free index (+0x70), the first valid index (+0x74), the owner (+0x78), the victim (+0x7C)
//     and the target position (+0x80); the INI block has no fields;
//   * Weapon::prepareProjectileStreamForFiring 0x2CC4DD (from privateFireWeapon 0x2CE3AF: after the status test, before the delay draw and the ammo test):
//     no stream name: nothing; no owner object: the weapon forgets the stream; a live stream stays; else a new object for the owner's player's default team;
//   * ProjectileNugget::doEffectObject 0x509814 (a shot at an OBJECT; the position variant 0x509A3C has no stream code): after the launch the stream moves to
//     the firing object's position (0x33EF86) and takes the projectile (addProjectile 0x33EEE2);
//   * addProjectile: a new victim, or a new position, first writes one empty entry, so the draw does not join shots at different targets;
//   * update 0x33F11F, every frame: entries whose object is gone leave the front (0x33F033); with none left and the owner gone the stream is destroyed (0x33F06B);
//   * ~Weapon 0x2CC39E destroys the stream; xfer 0x33EF8E: UpdateModule's, then version (1, 2), the ids, both indices, the owner, the victim, the position.

#pragma once

#include "Common/INI.h"
#include "GameLogic/Module/UpdateModule.h"

#include <array>
#include <functional>
#include <vector>

class GameLogic;
class ModuleFactory;
class Object;
class StateHasher;
class ThingTemplate;
class Weapon;

class ProjectileStreamUpdateModuleData : public ModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p);
};

class ProjectileStreamUpdate : public UpdateModule
{
public:
	OBFME_MODULE_XFER(ProjectileStreamUpdate)
	static constexpr int MAX_PROJECTILE_STREAM = 20; // every index wraps with % 20 (0x33EF2D: idiv 0x14)

	ProjectileStreamUpdate(Thing *thing, const ProjectileStreamUpdateModuleData *data);
	~ProjectileStreamUpdate() override = default;

	void addProjectile(ObjectID sourceID, ObjectID newID, ObjectID victimID, const Coord3D *victimPos); // 0x33EEE2
	UpdateSleepTime update() override;                                                                  // 0x33F11F
	// 0x33F090: the entries from the first valid to the next free one, in firing order. `position` gives the shown position of a projectile's drawable and
	// answers false without one; such an entry, and one whose object is gone, is the zero point
	std::vector<Coord3D> getAllPoints(const std::function<bool(const Object &, Coord3D &)> &position) const;

	void crc(StateHasher &h) const override;
	int nextFreeIndex() const { return m_nextFreeIndex; }
	int firstValidIndex() const { return m_firstValidIndex; }
	ObjectID owningObject() const { return m_owningObject; }
	ObjectID targetObject() const { return m_targetObject; }
	const std::array<ObjectID, MAX_PROJECTILE_STREAM> &projectileIDs() const { return m_projectileIDs; }
	static void registerClass(ModuleFactory &modules);

private:
	void cullFrontOfList(); // 0x33F033
	bool considerDying() const; // 0x33F06B
	std::array<ObjectID, MAX_PROJECTILE_STREAM> m_projectileIDs{}; // +0x20
	int m_nextFreeIndex = 0;                                       // +0x70
	int m_firstValidIndex = 0;                                     // +0x74
	ObjectID m_owningObject = INVALID_ID;                          // +0x78
	ObjectID m_targetObject = INVALID_ID;                          // +0x7C
	Coord3D m_targetPosition{ 0.0f, 0.0f, 0.0f };                  // +0x80
};

namespace ProjectileStream
{
void prepareForFiring(GameLogic &logic, Weapon &weapon);  // 0x2CC4DD
void destroyWeaponStream(GameLogic &logic, Weapon &weapon); // ~Weapon 0x2CC39E
// 0x509946 .. 0x509A26: the shot of `source` that made `projectile` for `victim` joins the stream `streamID` (none: nothing)
void noteShot(GameLogic &logic, ObjectID streamID, const Object &source, const Object &projectile, const Object &victim);
}
