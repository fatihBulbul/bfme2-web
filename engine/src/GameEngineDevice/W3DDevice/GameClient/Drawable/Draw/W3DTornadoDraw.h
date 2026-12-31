// OpenBFME. GPL-3.0.
//
// W3DTornadoDraw: the ground picture of the whirlwinds (GaladrielTornado, GaladrielTornado02, ElrondWhirlwind, CreateAHeroTornado_Level1 .. 3): DecalCount
// ground decals that shrink to the middle, turn faster and get stronger while they shrink, and start again at the full size.
//
// BFME2 1.06 (RVA):
//   - module data: ctor 0xD16B4 (DecalCount + 0x3C = 0, DecalMaxRadius + 0x40 = 200), table 0xD16A3 (DecalTemplate + 0x08: a RadiusDecalTemplate read by
//     0x330D91, DecalCount, DecalMaxRadius);
//   - W3DTornadoDraw: ctor 0xD181D, vtable 0x7CE218; slot + 0x18 onDrawableBoundToObject 0xD19F9; slot + 0x2C doDrawModule 0xD17BA;
//     reactToTransformChange 0xD17EF; dtor 0xD18AB;
//   - 0xD19F9: 0xD18F8(template, template MaxRadius, the drawable's place, DecalCount). DecalMaxRadius is read from the ini and used by nothing;
//   - 0xD18F8: nothing without an object; radius = min(template MaxRadius, the argument), i.e. MaxRadius; for i = 0 .. DecalCount - 1 a RadiusDecal of radius
//     i * radius / DecalCount, made by RadiusDecalTemplate::createRadiusDecal 0x331459: none without a player or a Texture or for a radius that is not above 0
//     (so never for i = 0), none with OnlyVisibleToOwningPlayer when the object's player is not the local one; width and height 2 * radius, angle 0,
//     Color (0: the player's), and a radius above 110 (0xC0DB68) sets Shadow + 0x64 (a decal of the terrain only);
//   - 0xD17BA, every client frame: each decal to the drawable's place, then RadiusDecal::update 0x330F98, whose spiral branch (RotationsPerMinute,
//     SpiralAcceleration and MaxRadius all above 0: 0x331103 .. 0x331115) replaces the throb's opacity and the template's colour (see step()).
// 0xD19F9 also asks for a tint of the drawable (0x271779: colour 1.5 / 1.5 / 1.5, 30 frames in, for good): NOT PORTED (stop S-7779), the port's live drawables have no
// tint envelope.

#pragma once

#include "Common/INI.h"
#include "Common/INIDataTypes.h"
#include "Common/Module.h"
#include "GameClient/RadiusCursor.h"
#include "GameClient/SelectionDecals.h"

#include <cstdint>
#include <functional>
#include <map>
#include <vector>

class W3DTornadoDrawModuleData : public ModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p); ///< 0xD16A3

	RadiusDecalTemplate m_decalTemplate; ///< + 0x08 DecalTemplate
	unsigned m_decalCount = 0;           ///< + 0x3C DecalCount
	float m_decalMaxRadius = 200.0f;     ///< + 0x40 DecalMaxRadius (no reader in 1.06)
};

// the player a drawable's object belongs to when the drawable is bound to it (Object::getControllingPlayer 0x28AFA9)
struct TornadoOwner
{
	bool havePlayer = false;
	bool isLocal = false;          ///< the local player of the player list
	std::uint32_t color = 0;       ///< the player's colour (Color 0 in the template)
};

class W3DTornadoDraw
{
public:
	struct Decal
	{
		float size = 0.0f;         ///< Shadow + 0x58 / + 0x5C
		float angle = 0.0f;        ///< Shadow + 0x20
		int opacity = 0;           ///< Shadow + 0x2C
		std::uint32_t rgb = 0;     ///< Shadow + 0x24
		bool terrainOnly = false;  ///< Shadow + 0x64
	};

	// onDrawableBoundToObject (0xD19F9)
	W3DTornadoDraw(const W3DTornadoDrawModuleData &data, const TornadoOwner &owner);
	// doDrawModule (0xD17BA) of client frame `clientFrame`
	void step(unsigned clientFrame);
	// the decals at `position`, the last made first (the shadow manager's addDecal 0x10BB11 puts a new one at the head of its list)
	void append(const Coord3D &position, std::vector<SelectionDecal> &out) const;
	const std::vector<Decal> &decals() const { return m_decals; }

	static float normalizeAngle(float angle); ///< 0x238954

private:
	const W3DTornadoDrawModuleData &m_data;
	std::vector<Decal> m_decals;
};

// the tornado draws of the live drawables (a whirlwind's decals live from its drawable's making to its drawable's end)
class W3DTornadoDraws
{
public:
	void clear();
	// a client frame count of `now`; then every drawable that has the module, then end()
	void begin(unsigned now);
	void visit(std::uint32_t drawable, const W3DTornadoDrawModuleData &data, const Coord3D &position, const std::function<TornadoOwner()> &owner);
	void end(std::vector<SelectionDecal> &out);

private:
	struct Entry
	{
		W3DTornadoDraw draw;
		Coord3D position;
		unsigned next;  ///< the client frame its next doDrawModule belongs to
		bool seen;
	};
	std::map<std::uint32_t, Entry> m_entries; // by DrawableID: a later drawable is a later one in the manager's list
	unsigned m_now = 0;
};
