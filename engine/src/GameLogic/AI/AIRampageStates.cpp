// OpenBFME. GPL-3.0.
// See GameLogic/AI/AIRampageStates.h for the sources and what is not ported.

#include "GameLogic/AI/AIRampageStates.h"

#include "Common/StateHash.h"
#include "Common/Xfer.h"
#include "GameLogic/AI/AIGarrisonStates.h"
#include "GameLogic/AI/AIPathfind.h"
#include "GameLogic/AI/AIWorld.h"
#include "GameLogic/AI/AIXfer.h"
#include "GameLogic/Combat/CombatNames.h"
#include "GameLogic/Combat/ObjectWeapons.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Object/Object.h"

namespace
{
const std::uint32_t kAllPlayers = 0xFFFFFu;

const char kEjectStop[] = "[S-7776] AIRampageState: TimeToEjectPassengersOnRampage is due and the passengers stay (0x34FE10: contain vslot 0xF8, not read)";

unsigned statusOf(const char *name) { return (unsigned)CombatNames::status(name); }

void scoreLastDamager(Object &obj)
{
	const ActiveBody *body = dynamic_cast<const ActiveBody *>(obj.getBodyModule());
	if (Object *killer = body ? obj.logic().findObjectByID(body->lastDamager()) : nullptr)
	{
		killer->scoreTheKill(obj, 1); // 0x294D61
	}
}
} // namespace

// 0x298893
bool Object::runOffMapOrDie()
{
	RunOffMapInterface *flee = nullptr;
	for (const std::unique_ptr<BehaviorModule> &m : modules())
	{
		if ((flee = m->getRunOffMapInterface()) != nullptr) // vslot 0x8C, the first module that answers
		{
			break;
		}
	}
	scoreLastDamager(*this);
	if (!flee)
	{
		kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL); // 0x298930
		return false;
	}
	if (Object *container = getContainedBy())
	{
		ContainModuleInterface *contain = container->getContain();
		if (contain && contain->getHordeContainInterface())
		{
			contain->removeFromContain(this); // the horde interface's slot 14 (0x470717): the spot released, the member out, an empty horde destroyed
			setProducer(nullptr);
		}
	}
	flee->triggerFlee(); // slot 0
	return true;
}

// ---- the commands ----------------------------------------------------------------------------------------------------------------

bool AIUpdateInterface::aiRampage(CommandSourceType source)
{
	if (!acceptCommand(source, 0x3A) || currentStateId() == (unsigned)AI_RAMPAGE)
	{
		return false;
	}
	m_machine->clear();
	setLastCommandSource(source);
	m_machine->setState(AI_RAMPAGE);
	wakeUpNow();
	return true;
}

bool AIUpdateInterface::moveOff(const Coord3D &pos, CommandSourceType source, int command, unsigned state)
{
	if (!acceptCommand(source, command) || !GarrisonRules::isMobile(*getObject()))
	{
		return false;
	}
	if (m_curLocomotor)
	{
		m_curLocomotor->setPreferredPoint(*getObject()->getPosition()); // 0x1E4147
	}
	m_machine->clear();
	Coord3D goal;
	goalPositionClipped(pos, source, goal); // 0x265667
	m_machine->setGoalPosition(goal);
	m_mover->clearBlocked(); // + 0x16C, + 0x3B8
	setLastCommandSource(source);
	m_machine->setState(state);
	wakeUpNow();
	return true;
}

bool AIUpdateInterface::aiMoveToAndDelete(const Coord3D &pos, CommandSourceType source) { return moveOff(pos, source, 0x38, AI_MOVE_AND_DELETE); }
bool AIUpdateInterface::aiMoveToAndDie(const Coord3D &pos, CommandSourceType source) { return moveOff(pos, source, 0x41, AI_MOVE_TO_POSITION_AND_DIE); }

// ---- AIRampageState ----------------------------------------------------------------------------------------------------------------

// 0x34BD1B
StateReturnType AIRampageState::onEnter()
{
	Object &obj = owner();
	AIUpdateInterface &a = ai();
	GameLogic &logic = obj.logic();
	m_firing = false;
	a.chooseLocomotorSet(LOCOMOTORSET_ENRAGED);
	if (AIWorld *world = logic.aiWorld())
	{
		world->pathfinder().removeGoal(a.adapter()); // 0x28AD32
	}
	a.setScriptLock(true);            // + 0x3C6
	a.setPreventPlayerCommands(true); // + 0x3C5
	static const int kRampage = CombatNames::weaponSetBit("RAMPAGE"); // 8
	obj.setWeaponSetFlag(kRampage, true);
	logic.deselectObject(obj, kAllPlayers, true);
	obj.setStatus(statusOf("UNSELECTABLE"), true); // 3
	obj.setStatus(statusOf("RAMPAGING"), true);    // 0x39
	const AIUpdateInterface::CombatSettings &c = a.combatSettings();
	const unsigned time = c.rampageRequiresAflame && !obj.testStatus(statusOf("AFLAME")) ? 0u : c.rampageTime;
	m_endFrame = logic.getFrame() + time;
	m_ejectFrame = c.timeToEjectPassengersOnRampage == 0 ? ~0u : logic.getFrame() + (time != 0 ? c.timeToEjectPassengersOnRampage : 0u);
	return STATE_CONTINUE;
}

// 0x34BE57
void AIRampageState::fireRampageWeapon()
{
	Object &obj = owner();
	ObjectWeapons *w = obj.getWeapons();
	Weapon *weapon = w ? w->currentWeapon() : nullptr;
	if (!weapon)
	{
		return;
	}
	const int status = w->weaponStatusWriteBack(*weapon); // 0x2CCFC7
	if (!m_firing)
	{
		if (status == WEAPON_READY_TO_FIRE)
		{
			m_firing = true;
			obj.setStatus(statusOf("IS_FIRING_WEAPON"), true); // 0xD
		}
		return;
	}
	if (status == WEAPON_READY_TO_FIRE)
	{
		w->setFiringConditionForCurrentWeapon();
		const Coord3D at = *obj.getPosition();
		w->fireCurrentWeapon(nullptr, &at);
	}
	else if (status == WEAPON_FIRING)
	{
		m_firing = false;
	}
}

// 0x34FE10
StateReturnType AIRampageState::update()
{
	Object &obj = owner();
	const unsigned now = obj.logic().getFrame();
	fireRampageWeapon();
	if (m_ejectFrame <= now)
	{
		obj.logic().noteStop(kEjectStop);
		m_ejectFrame = ~0u;
	}
	if (m_endFrame <= now)
	{
		obj.runOffMapOrDie();
		return STATE_SUCCESS;
	}
	return STATE_CONTINUE;
}

// 0x34BDF8
void AIRampageState::onExit(StateExitType)
{
	if (ai().isDestroying())
	{
		return; // the object is being deleted: its modules are going away (as every state's exit in the port)
	}
	Object &obj = owner();
	obj.setStatus(statusOf("RAMPAGING"), false);
	static const int kRampage = CombatNames::weaponSetBit("RAMPAGE");
	obj.setWeaponSetFlag(kRampage, false);
	ai().setPreventPlayerCommands(false);
	ai().setScriptLock(false);
	static const int kCharging = CombatNames::modelCondition("CHARGING"); // 132: Object + 0x11C bit 4 is SET here
	obj.setModelConditionState(kCharging, true);
	obj.kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
}

void AIRampageState::crc(StateHasher &h) const
{
	h.addBool(m_firing);
	h.addU32(m_endFrame);
	h.addU32(m_ejectFrame);
}

void AIRampageState::xfer(Xfer &x)
{
	XferVersion v{ 1, 1 };
	x.xferVersion(v);
	x.xferBool(&m_firing);
	x.xferUnsignedInt(&m_endFrame);
	x.xferUnsignedInt(&m_ejectFrame);
}

// ---- AIMoveAndDeleteState / AIMoveToPositionAndDieState ------------------------------------------------------------------------------

// 0x34ECDB
StateReturnType AIMoveOffState::onEnter()
{
	Object &obj = owner();
	machine().lock(); // + 0x38
	Object *target = machine().goalObject();
	m_goal = target ? *target->getPosition() : machine().goalPosition();
	m_appendGoal = true;
	if (!m_die)
	{
		static const int kMoving = CombatNames::modelCondition("MOVING");            // 61: + 0x110 bit 29
		static const int kRunning = CombatNames::modelCondition("RUNNING_OFF_MAP"); // 252: + 0x128 bit 28
		obj.setModelConditionState(kMoving, true);
		obj.setModelConditionState(kRunning, true);
	}
	m_move = std::make_unique<AIMoveToState>(ai().mover(), m_goal, false); // + 0x48 = 0
	return m_move->onEnter();
}

// 0x34A02D
StateReturnType AIMoveOffState::update()
{
	Object &obj = owner();
	if (obj.isEffectivelyDead() || !m_move)
	{
		return STATE_FAILURE;
	}
	if (Locomotor *loco = ai().curLocomotor())
	{
		loco->setFlags(loco->flags() | LOCOMOTOR_FLAG_ALLOW_INVALID_POSITION); // + 0x44 |= 2
	}
	Path *path = ai().mover().path();
	if (m_appendGoal && !ai().mover().isWaitingForPath() && path)
	{
		m_goal.z = obj.logic().getGroundHeight(m_goal.x, m_goal.y);
		m_move->setGoal(m_goal);
		path->appendNode(&m_goal, LAYER_GROUND);
		m_appendGoal = false;
	}
	const StateReturnType st = m_move->update();
	if (st != STATE_CONTINUE)
	{
		if (m_die)
		{
			scoreLastDamager(obj);
			obj.kill(DAMAGE_UNRESISTABLE, DEATH_NORMAL);
		}
		else
		{
			obj.logic().destroyObject(&obj);
		}
	}
	return st;
}

void AIMoveOffState::onExit(StateExitType)
{
	machine().unlock();
	if (m_move)
	{
		if (!ai().isDestroying())
		{
			m_move->onExit();
		}
		m_move.reset();
	}
}

void AIMoveOffState::onTemporaryStateEnded()
{
	if (m_move)
	{
		m_move->clearWaitingForPath();
	}
}

void AIMoveOffState::crc(StateHasher &h) const
{
	h.addFloat(m_goal.x);
	h.addFloat(m_goal.y);
	h.addFloat(m_goal.z);
	h.addBool(m_appendGoal);
	h.addBool(m_move != nullptr);
	if (m_move)
	{
		m_move->crc(h);
	}
}

void AIMoveOffState::xfer(Xfer &x) // OpenBFME layout (S-4220), as every move state
{
	XferVersion v{ 1, 1 };
	x.xferVersion(v);
	AIXfer::coord(x, m_goal);
	x.xferBool(&m_appendGoal);
	xferMove(x, ai().mover(), m_move);
}
