// OpenBFME. GPL-3.0.
//
// Lane BFME2MODE-0 (AGENTS.md, docs/EDITIONS.md): the skirmish AI's edition variant. The one place the skirmish AI's rules differ between
// BFME2 1.06 and RotWK 2.01; each row cites both binaries. GameLogic::edition() picks the row (the mounted data decides it).
//
// Phase 0 ports the priority constant divergence in AIFarmKillSquad::initializeTeamTemplate (Open-BFME-2 / BFME2-Rebuild
// Code/GameEngine/Source/GameLogic/SkirmishAI/AITacticalAI/AITacticsGenerator/TargetlessTactics/AIFarmKillSquad.cpp:99-115):
//   RW    0x9BB479, at 0x9BB49D: mov dword ptr [esi + 0x21C], 500   (the team template's priority)
//   BFME2 0x9ACFE7, at 0x9AD00B: mov dword ptr [esi + 0x21C], 30
// Faz 5 (BFME2-Rebuild AIFarmKillSquad.cpp:104-106, BFME2 0x005ACFE7 tier A; AITactic.cpp:73 BFME2 0x004ECE61 tier A):
//   BFME2 1.06 sets forbidden KindOf { HERO, ARCHER, MACHINE } (does NOT forbid DOZER);
//   RotWK 2.01 (RW 0x9BB491..0x9BB499) adds KINDOF_DOZER -> { HERO, ARCHER, MACHINE, DOZER }.
#pragma once

#include "Common/GameEdition.h"

namespace SkirmishAIEditionRules
{
constexpr int kFarmKillPriorityRotWK = 500; // RW 0x9BB49D
constexpr int kFarmKillPriorityBfme2 = 30;  // BFME2 0x9AD00B

// the FarmKillSquad team template's priority (+ 0x21C)
constexpr int farmKillPriority(GameEdition e)
{
	return e == GameEdition::BFME2_106 ? kFarmKillPriorityBfme2 : kFarmKillPriorityRotWK;
}

// BFME2 0x005ACFE7 forbids { HERO, ARCHER, MACHINE }; RotWK RW 0x9BB499 adds DOZER
constexpr bool farmKillForbidsDozer(GameEdition e)
{
	return e != GameEdition::BFME2_106;
}
} // namespace SkirmishAIEditionRules
