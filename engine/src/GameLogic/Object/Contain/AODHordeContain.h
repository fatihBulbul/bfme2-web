// OpenBFME. GPL-3.0.
//
// AODHordeContain: the horde contain of the Army of the Dead (RohanOathbreakerHorde, RohanOathbreakerHordeSmall, AragornOathbreakerHordeSmall). Its members do not
// walk to their slots: the member pass puts them on a position that swings around the slot, the ranks follow the path the horde object took one behind the
// other, the members climb over a large unit they touched, and an army whose oath is fulfilled scatters.
//
// TARGET FACTS (BFME2 1.06 game.dat, read with the disassembler; the names are Open-BFME-2's):
//   * AODHordeContainModuleData: HordeContain's fields plus the 18 of the table in AODHordeContain.cpp. Constructor defaults: the ten frequency / amplitude
//     values 0, OathFulfilledZFactor 1, LargeUnitHeightFactor 0.45, LargeUnitMinHeight 0, LargeUnitMaxHeight 999999, LargeUnitTimeout 2,
//     LargeUnitTailOff 1, ScatterSpeedFactor 0.3, ScatterRandomness 0.4.
//   * state (offsets from the contain interface): + 0x1F0 vector of { phase, amplitude, frequency, phaseZ, amplitudeZ, frequencyZ }, + 0x1FC the tracked
//     large unit, + 0x200 the frame it was touched, + 0x204 its position, + 0x210 its radius, + 0x214 its height, + 0x218 the scatter distance, then the path
//     (60 entries of position and angle, newest first), its count, the rows (20 of slot x, angle, position, flag) and their count.
//   * init 0x47B690 (when the first member arrives: the slots are built then); onContaining: Drawable::fadeIn(25), ExperienceTracker::gainLevel(true), base.
//   * member pass 0x47A77E, rows along the path 0x47A413, member position 0x47AC8F, member order 0x47A895, trackLargeUnit 0x47B625.
//   * module slot 0x94 (0x470B21) is `return false`: no survivor moves up into a free slot. isPassengerAllowedToFire is false.
// INFERENCE (stop S-7772): the port places a joining member without Pathfinder's destination adjustment (HordeContain::placeMember, S-149); a query of a member's
// position from outside the member pass (getMemberFormationPosition) changes no state (retail's sets the work flag and drops a timed out unit there too).

#pragma once

#include "Common/INI.h"
#include "GameLogic/Object/Contain/HordeContainBehaviorData.h"
#include "GameLogic/Object/Contain/HordeContainRuntime.h"

#include <array>
#include <vector>

class ModuleFactory;

class AODHordeContainBehaviorData : public HordeContainBehaviorData
{
public:
	float m_frequencyScale = 0.0f;        ///< + 0x274
	float m_frequencyRandomness = 0.0f;   ///< + 0x278
	float m_amplitudeScale = 0.0f;        ///< + 0x27C
	float m_amplitudeRandomness = 0.0f;   ///< + 0x280
	float m_stillAmplitude = 0.0f;        ///< + 0x284
	float m_frequencyScaleZ = 0.0f;       ///< + 0x288
	float m_frequencyRandomnessZ = 0.0f;  ///< + 0x28C
	float m_amplitudeScaleZ = 0.0f;       ///< + 0x290
	float m_amplitudeRandomnessZ = 0.0f;  ///< + 0x294
	float m_stillAmplitudeZ = 0.0f;       ///< + 0x298
	float m_oathFulfilledZFactor = 1.0f;  ///< + 0x29C
	float m_largeUnitHeightFactor = 0.45f; ///< + 0x2A0
	float m_largeUnitMinHeight = 0.0f;    ///< + 0x2A4
	float m_largeUnitMaxHeight = 999999.0f; ///< + 0x2A8
	unsigned m_largeUnitTimeout = 2;      ///< + 0x2AC (logic frames)
	float m_largeUnitTailOff = 1.0f;      ///< + 0x2B0
	float m_scatterSpeedFactor = 0.3f;    ///< + 0x2B4
	float m_scatterRandomness = 0.4f;     ///< + 0x2B8

	static void buildFieldParse(MultiIniFieldParse &p);
};

class AODHordeContain : public HordeContain
{
public:
	OBFME_MODULE_XFER(AODHordeContain)
	AODHordeContain(Thing *thing, const AODHordeContainBehaviorData *data);

	static void registerClass(ModuleFactory &modules);

	void crc(StateHasher &hasher) const override;
	bool isPassengerAllowedToFire() const override { return false; }
	bool addToContain(Object *obj) override;
	bool acceptCreatedMember(Object *member) override;
	Coord3D getMemberFormationPosition(const Object *member) const override;
	void trackLargeUnit(Object *member, Object *other) override;
	bool runMemberPass() override;

	// diagnostics (tests)
	ObjectID trackedUnit() const { return m_trackedUnit; }
	float scatter() const { return m_scatter; }
	int rowCount() const { return (int)m_rows.size(); }

protected:
	void placeMember(Object *member) override;
	Coord3D passSlotPosition(const Object &member, const HordeContainCore::Placement &owner, float &slotAngle) override;
	void memberOrder(Object &member, const Coord3D &slotPos, float orientation, bool force) override;

private:
	struct Swing
	{
		float phase = 0.0f, amplitude = 0.0f, frequency = 0.0f;
		float phaseZ = 0.0f, amplitudeZ = 0.0f, frequencyZ = 0.0f;
	};
	struct PathPoint
	{
		Coord3D position{ 0.0f, 0.0f, 0.0f };
		float angle = 0.0f;
	};
	struct Row
	{
		float x = 0.0f;
		float angle = 0.0f;
		Coord3D position{ 0.0f, 0.0f, 0.0f };
	};
	struct Effects
	{
		bool workDone = false;
		bool trackingOver = false;
	};
	static constexpr size_t kMaxPath = 60;
	static constexpr size_t kMaxRows = 20;

	void memberJoins(Object &member);
	void initFormation();                         // 0x47B690
	void pushPathPoint(const Coord3D &position);
	void updateRows();                            // 0x47A413
	const Row *rowOf(const Object &member) const;
	Coord3D swingingPosition(const Object &member, Effects &effects) const; // 0x47AC8F

	const AODHordeContainBehaviorData *m_aod;
	bool m_initialised = false;
	std::vector<Swing> m_swings; ///< + 0x1F0, one per slot
	ObjectID m_trackedUnit = INVALID_ID; ///< + 0x1FC
	unsigned m_trackFrame = 0;           ///< + 0x200
	Coord3D m_trackPosition{ 0.0f, 0.0f, 0.0f }; ///< + 0x204
	float m_trackRadius = 0.0f;          ///< + 0x210
	float m_trackHeight = 0.0f;          ///< + 0x214
	float m_scatter = 0.0f;              ///< + 0x218
	std::vector<PathPoint> m_path;       ///< newest first, at most kMaxPath
	std::vector<Row> m_rows;             ///< at most kMaxRows
};
