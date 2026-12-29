// OpenBFME. GPL-3.0.
//
// The rampage and the run off the map. BFME2 1.06 only: every address here is an RVA of 1.06's game.dat (BFME2-Rebuild).
//   * AI command 0x3A -> privateRampage: nothing while the current state is 0x2D; else the machine is cleared, the source kept, state 0x2D. Its one sender in
//     1.06 is the script function ObjectEnterRampageState (0x33712B; LiveScripting::enterRampageState): the trolls' ReallyDamaged event.
//   * AIRampageState (0x2D; constructor 0x33F80E): onEnter 0x34BD1B, update 0x34FE10, onExit 0x34BDF8, the weapon 0x34BE57.
//   * AI commands 0x38 / 0x41 -> bfmePrivateCommand38 / 41 (0x26B78E / 0x26B7FC): move to a point, then be deleted (state 0x1E) or die (state 0x37).
//   * AIMoveAndDeleteState (0x1E; onEnter 0x34ECDB, update 0x34A02D) and AIMoveToPositionAndDieState (0x37): the internal move without an adjusted
//     destination; the goal is appended to the path once the path is there, so the unit walks past the last cell the pathfinder can offer.
//   * all three states go idle on success and on failure (0x3520E8, 0x3528F4, 0x352923).
// NOT PORTED: TimeToEjectPassengersOnRampage (S-7776): only cinematicobjects.ini and demotest.ini set it; the client's move voice of 0x38 / 0x41 (sources
// player and script; the port's one caller is the AI).

#pragma once

#include "GameLogic/AI/AIMove.h"
#include "GameLogic/AI/AIStateMachine.h"

#include <memory>

enum AIRampageStateType
{
	AI_MOVE_AND_DELETE = 0x1E,
	AI_RAMPAGE = 0x2D,
	AI_MOVE_TO_POSITION_AND_DIE = 0x37
};

class AIRampageState : public AIState
{
public:
	explicit AIRampageState(AIStateMachine &m) : AIState(m, "AIRampageState") {}
	StateReturnType onEnter() override;
	StateReturnType update() override;
	void onExit(StateExitType status) override;
	void crc(class StateHasher &hasher) const override;
	void xfer(class Xfer &x) override; // version (1, 1), + 0x20, + 0x24, + 0x28

	unsigned endFrame() const { return m_endFrame; }

private:
	void fireRampageWeapon(); // 0x34BE57
	bool m_firing = false;         ///< + 0x20
	unsigned m_endFrame = 0;       ///< + 0x24
	unsigned m_ejectFrame = ~0u;   ///< + 0x28 (0xFFFFFFFF: never)
};

class AIMoveOffState : public AIState
{
public:
	AIMoveOffState(AIStateMachine &m, bool die) : AIState(m, die ? "AIMoveToPositionAndDieState" : "AIMoveAndDeleteState"), m_die(die) {}
	StateReturnType onEnter() override;
	StateReturnType update() override;
	void onExit(StateExitType status) override;
	void onTemporaryStateEnded() override;
	void crc(class StateHasher &hasher) const override;
	void xfer(class Xfer &x) override;

private:
	const bool m_die;                      // the class: 0x37 dies, 0x1E is deleted
	std::unique_ptr<AIMoveToState> m_move; ///< the AIInternalMoveToState base
	Coord3D m_goal{ 0.0f, 0.0f, 0.0f };    ///< + 0x20
	bool m_appendGoal = false;             ///< + 0x4C
};
