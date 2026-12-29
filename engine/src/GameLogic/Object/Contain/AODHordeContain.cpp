// OpenBFME. GPL-3.0.
// See GameLogic/Object/Contain/AODHordeContain.h for the target facts and the addresses.

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif

#include "GameLogic/Object/Contain/AODHordeContain.h"

#include "Common/RandomValue.h"
#include "Common/StateHash.h"
#include "Common/Thing/ModuleFactory.h"
#include "Common/Thing/ThingTemplate.h"
#include "GameLogic/Combat/CombatLineOfSight.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsBehavior.h"
#include "GameLogic/Module/SquishCollide.h"
#include "GameLogic/Object/Contain/HordeContainCore.h"
#include "GameLogic/Object/ExperienceTracker.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/SimMath.h"
#include "GameLogic/SnapshotXfer.h"

#include <cstddef>
#include <stdexcept>

namespace
{
constexpr float kPi = 3.14159274f;
constexpr float kTwoPi = 6.28318548f;
constexpr float kHalfPi = 1.57079637f;
constexpr float kRowTurn = 0.17453294f;      // 10 degrees per pass
constexpr float kPastPathEnd = 99999.9f;     // the last path point's segment has no end
constexpr float kStillWork = 0.01f;          // 0x7CF628
constexpr float kLift = 0.95f;               // 0x7C4DD4
constexpr float kTrackedRadius = 17.0f;
constexpr unsigned kFadeInFrames = 25;
constexpr int kLargeUnit = 2;                // DeadCollideSize LARGE
constexpr const char *kFile = "AODHordeContain.cpp";

#define AOD_OFF(member) (int)offsetof(AODHordeContainBehaviorData, member)
const FieldParse kAODHordeContainFieldParse[] = {
	{ "FrequencyScale", INI::parseReal, nullptr, AOD_OFF(m_frequencyScale) },
	{ "FrequencyRandomness", INI::parseReal, nullptr, AOD_OFF(m_frequencyRandomness) },
	{ "AmplitudeScale", INI::parseReal, nullptr, AOD_OFF(m_amplitudeScale) },
	{ "AmplitudeRandomness", INI::parseReal, nullptr, AOD_OFF(m_amplitudeRandomness) },
	{ "StillAmplitude", INI::parseReal, nullptr, AOD_OFF(m_stillAmplitude) },
	{ "FrequencyScaleZ", INI::parseReal, nullptr, AOD_OFF(m_frequencyScaleZ) },
	{ "FrequencyRandomnessZ", INI::parseReal, nullptr, AOD_OFF(m_frequencyRandomnessZ) },
	{ "AmplitudeScaleZ", INI::parseReal, nullptr, AOD_OFF(m_amplitudeScaleZ) },
	{ "AmplitudeRandomnessZ", INI::parseReal, nullptr, AOD_OFF(m_amplitudeRandomnessZ) },
	{ "StillAmplitudeZ", INI::parseReal, nullptr, AOD_OFF(m_stillAmplitudeZ) },
	{ "OathFulfilledZFactor", INI::parseReal, nullptr, AOD_OFF(m_oathFulfilledZFactor) },
	{ "LargeUnitHeightFactor", INI::parseReal, nullptr, AOD_OFF(m_largeUnitHeightFactor) },
	{ "LargeUnitMinHeight", INI::parseReal, nullptr, AOD_OFF(m_largeUnitMinHeight) },
	{ "LargeUnitMaxHeight", INI::parseReal, nullptr, AOD_OFF(m_largeUnitMaxHeight) },
	{ "LargeUnitTimeout", INI::parseDurationUnsignedInt, nullptr, AOD_OFF(m_largeUnitTimeout) },
	{ "LargeUnitTailOff", INI::parseReal, nullptr, AOD_OFF(m_largeUnitTailOff) },
	{ "ScatterSpeedFactor", INI::parseReal, nullptr, AOD_OFF(m_scatterSpeedFactor) },
	{ "ScatterRandomness", INI::parseReal, nullptr, AOD_OFF(m_scatterRandomness) },
	{ nullptr, nullptr, nullptr, 0 }
};
#undef AOD_OFF

struct Bits
{
	int oathFulfilled = AIUpdateInterface::modelConditionBit("OATH_FULLFILLED"); // 215 (the data's spelling)
	int justBuilt = AIUpdateInterface::modelConditionBit("JUST_BUILT");          // 218
	int moving = AIUpdateInterface::modelConditionBit("MOVING");
};

const Bits &bits()
{
	static const Bits b;
	return b;
}

bool has(const Object &obj, int bit)
{
	return bit >= 0 && obj.testModelCondition(bit);
}

void put(Object &obj, int bit, bool on)
{
	if (bit >= 0 && obj.testModelCondition(bit) != on)
	{
		obj.setModelConditionState(bit, on);
	}
}

float normalizeAngle(float a)
{
	while (a > kPi)
	{
		a = SimMath::subf32(a, kTwoPi);
	}
	while (-kPi >= a)
	{
		a = SimMath::addf32(a, kTwoPi);
	}
	return a;
}

float unitClamp(float v)
{
	return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}

// ((1 - still) * speed + still) * scale
double swingAmount(float still, float speed, float scale)
{
	return SimMath::pc24MulW(SimMath::pc24AddW(SimMath::pc24MulW(SimMath::pc24SubW(1.0, still), speed), still), scale);
}

// sin(frame * scale * frequency + phase)
double swingSine(unsigned frame, float scale, float frequency, float phase)
{
	const double a = SimMath::pc24AddW(SimMath::pc24MulW(SimMath::pc24MulW(SimMath::fildU32(frame), scale), frequency), phase);
	return SimMath::sind(SimMath::fstpDword(a));
}
} // namespace

void AODHordeContainBehaviorData::buildFieldParse(MultiIniFieldParse &p)
{
	HordeContainBehaviorData::buildFieldParse(p);
	p.add(kAODHordeContainFieldParse);
}

void AODHordeContain::registerClass(ModuleFactory &modules)
{
	const std::string name = "AODHordeContain";
	modules.bindTypedData<AODHordeContainBehaviorData>(name, MODULETYPE_BEHAVIOR);
	modules.bindModuleProc(name, MODULETYPE_BEHAVIOR, [name](Thing *thing, const ModuleData *data, const ModuleFactory::ModuleTemplate &) -> std::unique_ptr<Module> {
		const auto *typed = dynamic_cast<const AODHordeContainBehaviorData *>(data);
		if (!typed)
		{
			throw std::logic_error(name + " without its typed module data");
		}
		return std::make_unique<AODHordeContain>(thing, typed);
	});
}

AODHordeContain::AODHordeContain(Thing *thing, const AODHordeContainBehaviorData *data)
	: HordeContain(thing, data)
	, m_aod(data)
{
	m_core->setFillInDisabled(true);
}

// onContaining, before HordeContain's
void AODHordeContain::memberJoins(Object &member)
{
	if (ObjectClientHooks *client = member.clientHooks())
	{
		client->fadeIn(member, kFadeInFrames);
	}
	if (ExperienceTracker *xp = member.getExperienceTracker())
	{
		xp->gainLevel(true);
	}
	initFormation();
}

bool AODHordeContain::addToContain(Object *obj)
{
	for (const Object *m : m_members)
	{
		if (m == obj)
		{
			return false;
		}
	}
	memberJoins(*obj);
	return HordeContain::addToContain(obj);
}

bool AODHordeContain::acceptCreatedMember(Object *member)
{
	for (const Object *m : m_members)
	{
		if (m == member)
		{
			return false;
		}
	}
	if (!m_deleting && !getObject()->isDestroyed())
	{
		memberJoins(*member);
	}
	return HordeContain::acceptCreatedMember(member);
}

void AODHordeContain::initFormation()
{
	if (m_initialised || !m_core->built())
	{
		return;
	}
	m_initialised = true;
	GameLogicRandom &random = getObject()->logic().random();
	const auto around = [&random](float spread, int line) {
		return random.getValueReal(SimMath::subf32(1.0f, spread), SimMath::addf32(1.0f, spread), kFile, line);
	};
	const std::vector<HordeContainCore::Slot> &slots = m_core->slots();
	m_swings.clear();
	for (size_t i = 0; i < slots.size(); ++i)
	{
		Swing s;
		s.amplitude = around(m_aod->m_amplitudeRandomness, 0x20A);
		s.phase = random.getValueReal(0.0f, SimMath::mulf32(m_aod->m_frequencyRandomness, kTwoPi), kFile, 0x20B);
		s.frequency = around(m_aod->m_frequencyRandomness, 0x20C);
		s.amplitudeZ = around(m_aod->m_amplitudeRandomnessZ, 0x20F);
		s.phaseZ = random.getValueReal(0.0f, SimMath::mulf32(m_aod->m_frequencyRandomnessZ, kTwoPi), kFile, 0x210);
		s.frequencyZ = around(m_aod->m_frequencyRandomnessZ, 0x211);
		m_swings.push_back(s);
	}
	const Coord3D horde = *getObject()->getPosition();
	const float angle = getObject()->getOrientation();
	const float c = SimMath::cosf32(angle), s = SimMath::sinf32(angle);
	m_rows.clear();
	for (const HordeContainCore::Slot &slot : slots)
	{
		if (m_rows.size() >= kMaxRows)
		{
			break;
		}
		bool known = false;
		for (const Row &r : m_rows)
		{
			known = known || r.x == slot.x;
		}
		if (known)
		{
			continue;
		}
		Row row;
		row.x = slot.x;
		row.angle = angle;
		const float back = SimMath::subf32(slot.x, m_rows.empty() ? slot.x : m_rows.front().x);
		row.position = Coord3D{ SimMath::addf32(horde.x, SimMath::mulf32(back, c)), SimMath::addf32(horde.y, SimMath::mulf32(back, s)), horde.z };
		m_rows.push_back(row);
	}
	m_path.clear();
	for (size_t i = m_rows.size(); i-- > 0;)
	{
		pushPathPoint(m_rows[i].position);
	}
}

void AODHordeContain::pushPathPoint(const Coord3D &position)
{
	if (m_path.size() >= kMaxPath)
	{
		m_path.pop_back();
	}
	m_path.insert(m_path.begin(), PathPoint{ position, getObject()->getOrientation() });
}

// Each row stands on the path as far behind the first row as its slots are
void AODHordeContain::updateRows()
{
	if (m_rows.empty() || m_path.empty())
	{
		return;
	}
	const float x0 = m_rows.front().x;
	float consumed = 0.0f;
	size_t seg = 0;
	Coord3D v{ -1.0f, 0.0f, 0.0f };
	for (Row &row : m_rows)
	{
		float need = SimMath::subf32(SimMath::subf32(x0, row.x), consumed);
		float length = kPastPathEnd;
		for (;;)
		{
			if (seg + 1 < m_path.size())
			{
				const Coord3D &a = m_path[seg].position;
				const Coord3D &b = m_path[seg + 1].position;
				v = Coord3D{ SimMath::subf32(b.x, a.x), SimMath::subf32(b.y, a.y), 0.0f };
				length = SimMath::fstpDword(SimMath::length3d(v.x, v.y, v.z));
			}
			else
			{
				length = kPastPathEnd;
			}
			if (length > need || seg + 1 >= m_path.size())
			{
				break;
			}
			++seg;
			need = SimMath::subf32(need, length);
			consumed = SimMath::addf32(consumed, length);
		}
		Coord3D dir = v;
		ObjectKnockback::normalize(dir);
		const Coord3D &from = m_path[seg].position;
		row.position = Coord3D{ SimMath::addf32(from.x, SimMath::mulf32(dir.x, need)), SimMath::addf32(from.y, SimMath::mulf32(dir.y, need)),
			SimMath::addf32(from.z, SimMath::mulf32(dir.z, need)) };
		const float angle = m_path[seg].angle;
		const float next = seg + 1 < m_path.size() ? m_path[seg + 1].angle : angle;
		const float turn = normalizeAngle(SimMath::subf32(next, angle));
		const float target = normalizeAngle(SimMath::addf32(SimMath::mulf32(SimMath::divf32(need, length), turn), angle));
		const float diff = normalizeAngle(SimMath::subf32(target, row.angle));
		float result = target;
		if (diff > kRowTurn)
		{
			result = SimMath::addf32(row.angle, kRowTurn);
		}
		else if (diff < -kRowTurn)
		{
			result = SimMath::subf32(row.angle, kRowTurn);
		}
		row.angle = normalizeAngle(result);
	}
}

const AODHordeContain::Row *AODHordeContain::rowOf(const Object &member) const
{
	const std::vector<HordeContainCore::Slot> &slots = m_core->slots();
	const size_t slot = (size_t)m_core->slotIndexOrZero(member.getID());
	if (m_rows.empty() || slot >= slots.size())
	{
		return nullptr;
	}
	for (size_t i = m_rows.size(); i-- > 1;)
	{
		if (m_rows[i].x == slots[slot].x)
		{
			return &m_rows[i];
		}
	}
	return &m_rows.front();
}

Coord3D AODHordeContain::swingingPosition(const Object &member, Effects &effects) const
{
	const Object *horde = getObject();
	const Row *row = rowOf(member);
	if (!row)
	{
		return *horde->getPosition();
	}
	const int index = m_core->slotIndexOrZero(member.getID());
	const HordeContainCore::Slot &slot = m_core->slots()[(size_t)index];
	Coord3D pos = row->position;
	pos.x = SimMath::fstpDword(SimMath::pc24SubW(pos.x, SimMath::pc24MulW(SimMath::sind(row->angle), slot.y)));
	pos.y = SimMath::fstpDword(SimMath::pc24AddW(SimMath::pc24MulW(SimMath::cosd(row->angle), slot.y), pos.y));
	if ((size_t)index >= m_swings.size())
	{
		return pos;
	}
	const Swing &swing = m_swings[(size_t)index];
	const unsigned frame = horde->logic().getFrame();

	AIUpdateInterface *hordeAi = horde->getAIUpdateInterface();
	float speed = 0.0f;
	if (hordeAi)
	{
		if (const Locomotor *l = hordeAi->curLocomotor())
		{
			const float maxSpeed = l->getMaxSpeedForCondition(hordeAi->locomotorHost());
			speed = maxSpeed != 0.0f ? SimMath::divf32(l->speed(), maxSpeed) : 0.0f; // the port's guard: retail divides
		}
	}

	const float still = unitClamp(m_aod->m_stillAmplitude);
	effects.workDone = effects.workDone || still > kStillWork;
	const float sine = SimMath::fstpDword(SimMath::pc24MulW(swingSine(frame, m_aod->m_frequencyScale, swing.frequency, swing.phase), swing.amplitude));
	const float side = SimMath::mulf32(SimMath::fstpDword(swingAmount(still, speed, m_aod->m_amplitudeScale)), sine);
	Coord2D offset{ 0.0f, 0.0f };
	{
		const float length = side < 0.0f ? -side : side;
		const float toSide = side == 0.0f ? 0.0f : (side < 0.0f ? -kHalfPi : kHalfPi);
		const float angle = SimMath::addf32(toSide, row->angle);
		offset.x = SimMath::mulf32(SimMath::cosf32(angle), length);
		offset.y = SimMath::fstpDword(SimMath::pc24MulW(SimMath::sind(angle), length));
	}

	const float stillZ = unitClamp(m_aod->m_stillAmplitudeZ);
	effects.workDone = effects.workDone || stillZ > kStillWork;
	const double lift = SimMath::pc24AddW(SimMath::pc24MulW(swingSine(frame, m_aod->m_frequencyScaleZ, swing.frequencyZ, swing.phaseZ), swing.amplitudeZ), kLift);
	const float rise = SimMath::fstpDword(SimMath::pc24MulW(swingAmount(stillZ, speed, m_aod->m_amplitudeScaleZ), lift));

	const bool fulfilled = has(member, bits().oathFulfilled);
	const float hordeAngle = horde->getOrientation();
	const float c = SimMath::cosf32(hordeAngle), s = SimMath::sinf32(hordeAngle);
	if (fulfilled)
	{
		Coord3D out{ SimMath::subf32(SimMath::mulf32(slot.x2, c), SimMath::mulf32(slot.y2, s)), SimMath::addf32(SimMath::mulf32(slot.x2, s), SimMath::mulf32(slot.y2, c)), 0.0f };
		ObjectKnockback::normalize(out);
		const float away = SimMath::addf32(
			SimMath::mulf32(SimMath::mulf32(SimMath::mulf32((float)(index % 5), m_aod->m_scatterRandomness), m_scatter), 0.25f),
			SimMath::mulf32(m_aod->m_scatterSpeedFactor, m_scatter));
		offset.x = SimMath::addf32(SimMath::mulf32(out.x, away), offset.x);
		offset.y = SimMath::addf32(SimMath::mulf32(out.y, away), offset.y);
	}
	pos.x = SimMath::addf32(offset.x, pos.x);
	pos.y = SimMath::addf32(offset.y, pos.y);

	float z = 0.0f;
	if (!hordeAi)
	{
		z = horde->logic().getGroundHeight(pos.x, pos.y);
	}
	else if (!hordeAi->locomotorHost().isUnderwater(pos.x, pos.y, &z))
	{
		z = hordeAi->layerHeightAt(pos.x, pos.y);
	}
	z = SimMath::addf32(z, rise);

	if (m_trackedUnit != INVALID_ID && !effects.trackingOver)
	{
		const unsigned since = frame - m_trackFrame;
		const unsigned timeout = m_aod->m_largeUnitTimeout;
		if (since >= timeout)
		{
			effects.trackingOver = true;
			pos.z = z;
			return pos; // 0x47B0E6: past the scatter's height too
		}
		float height = SimMath::mulf32(m_aod->m_largeUnitHeightFactor, m_trackHeight);
		height = height > m_aod->m_largeUnitMaxHeight ? m_aod->m_largeUnitMaxHeight : height;
		height = m_aod->m_largeUnitMinHeight > height ? m_aod->m_largeUnitMinHeight : height;
		const unsigned half = timeout >> 1;
		float fade = 1.0f;
		if (since > half)
		{
			fade = SimMath::fstpDword(SimMath::pc24SubW(1.0, SimMath::pc24DivW(SimMath::fildU32(since - half), SimMath::fildU32(half))));
		}
		const float dx = SimMath::subf32(pos.x, m_trackPosition.x), dy = SimMath::subf32(pos.y, m_trackPosition.y);
		float along = SimMath::addf32(SimMath::mulf32(dx, c), SimMath::mulf32(dy, s));
		float across = SimMath::subf32(SimMath::mulf32(dy, c), SimMath::mulf32(dx, s));
		along = along < 0.0f ? -along : along;
		across = across < 0.0f ? -across : across;
		across = SimMath::subf32(across, m_trackRadius);
		across = across < 0.0f ? 0.0f : across;
		const float distance = SimMath::addf32(across, along);
		const float tail = SimMath::mulf32(m_aod->m_largeUnitTailOff, height);
		if (tail > distance)
		{
			const float t = SimMath::divf32(distance, tail);
			const double curve = SimMath::pc24AddW(SimMath::pc24MulW(SimMath::sqrtPC24(t), t), SimMath::pc24MulW(SimMath::pc24MulW(t, t), SimMath::pc24SubW(1.0, t)));
			z = SimMath::fstpDword(SimMath::pc24AddW(SimMath::pc24MulW(SimMath::pc24MulW(SimMath::pc24SubW(1.0, curve), height), fade), z));
		}
	}
	if (fulfilled)
	{
		const float zf = m_aod->m_oathFulfilledZFactor;
		const float up = SimMath::addf32(
			SimMath::mulf32(SimMath::mulf32(SimMath::mulf32(SimMath::mulf32((float)((index + 2) % 5), m_aod->m_scatterRandomness), zf), m_scatter), 0.25f),
			SimMath::mulf32(SimMath::mulf32(m_aod->m_scatterSpeedFactor, zf), m_scatter));
		z = SimMath::addf32(up, z);
	}
	pos.z = z;
	return pos;
}

Coord3D AODHordeContain::getMemberFormationPosition(const Object *member) const
{
	if (m_meleeEngaged || m_rows.empty())
	{
		return HordeContain::getMemberFormationPosition(member);
	}
	Effects ignored;
	return swingingPosition(*member, ignored);
}

Coord3D AODHordeContain::passSlotPosition(const Object &member, const HordeContainCore::Placement &owner, float &slotAngle)
{
	if (m_meleeEngaged || m_rows.empty())
	{
		return HordeContain::passSlotPosition(member, owner, slotAngle);
	}
	slotAngle = 0.0f;
	Effects effects;
	const Coord3D pos = swingingPosition(member, effects);
	m_workDone = m_workDone || effects.workDone;
	if (effects.trackingOver)
	{
		m_trackedUnit = INVALID_ID;
	}
	return pos;
}

void AODHordeContain::placeMember(Object *member)
{
	if (m_rows.empty() || m_core->slotOf(member->getID()) < 0)
	{
		HordeContain::placeMember(member);
		return;
	}
	const Object *horde = getObject();
	Coord3D pos = getMemberFormationPosition(member);
	const AIUpdateInterface *hordeAi = horde->getAIUpdateInterface();
	pos.z = hordeAi ? hordeAi->layerHeightAt(pos.x, pos.y) : horde->logic().getGroundHeight(pos.x, pos.y);
	member->setPosition(&pos);
	member->setOrientation(horde->getOrientation());
}

bool AODHordeContain::runMemberPass()
{
	Object *horde = getObject();
	float maxSpeed = 20.0f;
	float acceleration = 2.0f;
	if (AIUpdateInterface *ai = horde->getAIUpdateInterface())
	{
		if (const Locomotor *l = ai->curLocomotor())
		{
			maxSpeed = l->getMaxSpeedForCondition(ai->locomotorHost());
			acceleration = l->getMaxAcceleration(ai->locomotorHost());
		}
	}
	if (!m_rows.empty())
	{
		const Coord3D &p = *horde->getPosition();
		const Coord3D &r = m_rows.front().position;
		const float moved = SimMath::fstpDword(SimMath::length3d(SimMath::subf32(p.x, r.x), SimMath::subf32(p.y, r.y), SimMath::subf32(p.z, r.z)));
		if (moved > acceleration)
		{
			pushPathPoint(p);
		}
		updateRows();
	}
	if (has(*horde, bits().oathFulfilled))
	{
		m_scatter = SimMath::addf32(m_scatter, maxSpeed);
	}
	return HordeContain::runMemberPass();
}

void AODHordeContain::memberOrder(Object &member, const Coord3D &slotPos, float orientation, bool force)
{
	Object *horde = getObject();
	if (has(member, bits().justBuilt))
	{
		HordeContain::memberOrder(member, slotPos, orientation, force);
		put(member, bits().justBuilt, false);
		return;
	}
	AIUpdateInterface *ai = member.getAIUpdateInterface();
	if (ai && ai->isStateActive())
	{
		put(member, bits().moving, false);
		return;
	}
	if (m_meleeEngaged)
	{
		moveHub(member, slotPos, orientation);
		return;
	}
	const Row *row = rowOf(member);
	float angle = row ? row->angle : orientation;
	float maxSpeed = 9999.0f;
	float maxTurn = kPi;
	if (ai)
	{
		if (const Locomotor *l = ai->curLocomotor())
		{
			maxSpeed = SimMath::mulf32(l->getMaxSpeedForCondition(ai->locomotorHost()), 1.25f);
			maxTurn = l->getMaxTurnRate(ai->locomotorHost());
		}
	}
	put(member, bits().moving, has(*horde, bits().moving));
	const Coord3D at = *member.getPosition();
	if (has(*horde, bits().oathFulfilled))
	{
		put(member, bits().oathFulfilled, true);
		float turn = ObjectKnockback::relativeAngle2D(member, slotPos);
		turn = turn > maxTurn ? maxTurn : (turn < -maxTurn ? -maxTurn : turn);
		angle = SimMath::addf32(member.getOrientation(), turn);
	}
	else
	{
		put(member, bits().oathFulfilled, false);
	}
	Coord3D step{ SimMath::subf32(slotPos.x, at.x), SimMath::subf32(slotPos.y, at.y), SimMath::subf32(slotPos.z, at.z) };
	Coord3D to = slotPos;
	if (SimMath::fstpDword(SimMath::length3d(step.x, step.y, step.z)) > maxSpeed)
	{
		ObjectKnockback::normalize(step);
		to = Coord3D{ SimMath::addf32(at.x, SimMath::mulf32(step.x, maxSpeed)), SimMath::addf32(at.y, SimMath::mulf32(step.y, maxSpeed)),
			SimMath::addf32(at.z, SimMath::mulf32(step.z, maxSpeed)) };
	}
	member.setOrientation(angle);
	member.setPosition(&to);
	if (ai)
	{
		ai->locomotorHost().setPendingPosition(to);
	}
	if (PhysicsBehavior *physics = member.physicsModule())
	{
		physics->setStunned(false);
	}
}

void AODHordeContain::trackLargeUnit(Object *member, Object *other)
{
	(void)member;
	if (!other || other->isEffectivelyDead() || other->getID() == m_trackedUnit || CrushTemplateInfo::cached(*other).deadCollideSize != kLargeUnit)
	{
		return;
	}
	m_trackedUnit = other->getID();
	m_trackPosition = *other->getPosition();
	m_trackRadius = kTrackedRadius;
	m_trackHeight = CombatLineOfSight::maxHeightAbovePosition(*other);
	m_trackFrame = getObject()->logic().getFrame();
}

void AODHordeContain::crc(StateHasher &h) const
{
	HordeContain::crc(h);
	h.addBool(m_initialised);
	h.addU32((std::uint32_t)m_swings.size());
	for (const Swing &s : m_swings)
	{
		for (float v : { s.phase, s.amplitude, s.frequency, s.phaseZ, s.amplitudeZ, s.frequencyZ })
		{
			h.addFloat(v);
		}
	}
	h.addU32(m_trackedUnit);
	h.addU32(m_trackFrame);
	const auto coord = [&h](const Coord3D &p) {
		h.addFloat(p.x);
		h.addFloat(p.y);
		h.addFloat(p.z);
	};
	coord(m_trackPosition);
	h.addFloat(m_trackRadius);
	h.addFloat(m_trackHeight);
	h.addFloat(m_scatter);
	h.addU32((std::uint32_t)m_path.size());
	for (const PathPoint &p : m_path)
	{
		coord(p.position);
		h.addFloat(p.angle);
	}
	h.addU32((std::uint32_t)m_rows.size());
	for (const Row &r : m_rows)
	{
		h.addFloat(r.x);
		h.addFloat(r.angle);
		coord(r.position);
	}
}

void AODHordeContain::xfer(Xfer &x)
{
	// version 1 is the block an OpenBFME build wrote while the class was an unported shell (UnportedUpdateModule: its call count); version 2 is the port's
	XferVersion v{ 1, 2 };
	x.xferVersion(v);
	if (v.current < 2)
	{
		std::uint32_t shellCalls = 0;
		xferUpdateModule(x);
		x.xferUnsignedInt(&shellCalls);
		return;
	}
	// normalizeAngle subtracts whole turns one at a time, as the original does: a damaged save's angle (infinite, or far beyond any turn) must not reach it
	auto xferAngle = [&](float &angle) {
		x.xferReal(&angle);
		if (x.isLoading() && !(angle >= -1000.0f && angle <= 1000.0f)) // false for NaN too
		{
			throw XferException("an Army of the Dead horde's angle is out of range");
		}
	};
	HordeContain::xfer(x);
	x.xferBool(&m_initialised);
	SnapshotXfer::each(x, m_swings, 24, [&](Swing &s) {
		for (float *v : { &s.phase, &s.amplitude, &s.frequency, &s.phaseZ, &s.amplitudeZ, &s.frequencyZ })
		{
			x.xferReal(v);
		}
	});
	x.xferObjectID(&m_trackedUnit);
	x.xferUnsignedInt(&m_trackFrame);
	SnapshotXfer::coord3D(x, m_trackPosition);
	x.xferReal(&m_trackRadius);
	x.xferReal(&m_trackHeight);
	x.xferReal(&m_scatter);
	SnapshotXfer::each(x, m_path, 16, [&](PathPoint &p) {
		SnapshotXfer::coord3D(x, p.position);
		xferAngle(p.angle);
	});
	SnapshotXfer::checkRange((std::int64_t)m_path.size(), 0, (std::int64_t)kMaxPath, "an Army of the Dead horde's path");
	SnapshotXfer::each(x, m_rows, 20, [&](Row &r) {
		x.xferReal(&r.x);
		xferAngle(r.angle);
		SnapshotXfer::coord3D(x, r.position);
	});
	SnapshotXfer::checkRange((std::int64_t)m_rows.size(), 0, (std::int64_t)kMaxRows, "an Army of the Dead horde's rows");
}
