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
//
// Faz 7 (verified directly against retail BFME2 1.06 game.dat md5 34391b253b0ee12d6cec1178f46d3bf9):
//   - AIUnitBuilder::build (BFME2 0x00998C3A vs RW 0x9A1051 / 0x9A03A1): BFME2 checks only !m_heroQueued (no phase/economy/army gate).
//   - AIUnitBuilder::getHeroIndex (BFME2 0x00998207 vs RW 0x9A05DB / 0x9A0677): BFME2 draws random [0, names-1] at line 0xE1 with no Upgrade_RingHero override;
//     RotWK draws [1, names-1] at line 0xE8 and forces index 0 when Upgrade_RingHero is complete.
//   - AIUnitBuilder::createBestHeroToBuild (BFME2 0x0099858C vs RW 0x9A0993): BFME2 subtracts queued m_constructingList command points (0x9985AC..0x9985DB)
//     from remaining CP and compares reserve (+0xC -> +0x14, 0x998685..0x99868E) against heroCost; RotWK drops the queued-CP subtraction and checks money + reserve.
//   - AIBuilder::moneySaverUpdate (BFME2 0x008EC0C1 vs RW 0x8F0502): BFME2 sets reserveTarget = heroCost directly and saves money * pct without the
//     RotWK d * 5000 cap, /(3 - d) divisor, or economy > 2 gate.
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

// RW 0x9A03A1 adds phase != 0 && economy > 2 && army > 6; BFME2 0x00998C3A checks only !heroInProgress
constexpr bool heroRequiresEconomyAndArmy(GameEdition e)
{
	return e != GameEdition::BFME2_106;
}

// BFME2 0x00998296 pushes 0 (line 0xE1); RotWK RW 0x9A05DB pushes 1 (line 0xE8)
constexpr int heroRandomMinIndex(GameEdition e)
{
	return e == GameEdition::BFME2_106 ? 0 : 1;
}

constexpr int heroRandomLine(GameEdition e)
{
	return e == GameEdition::BFME2_106 ? 0xE1 : 0xE8;
}

// RotWK RW 0x9A0677 forces index 0 on Upgrade_RingHero; BFME2 0x00998207 has no such override
constexpr bool heroForcesRingHeroIndex(GameEdition e)
{
	return e != GameEdition::BFME2_106;
}

// BFME2 0x009985AC..0x009985DB subtracts queued requests' commandPoints from remaining CP; RotWK RW 0x9A0993 drops it
constexpr bool heroSubtractsQueuedCommandPoints(GameEdition e)
{
	return e == GameEdition::BFME2_106;
}

// BFME2 0x00998685..0x0099868E checks reserve >= heroCost; RotWK RW 0x9A0A74 checks money + reserve >= heroCost
constexpr bool heroChecksReserveOnly(GameEdition e)
{
	return e == GameEdition::BFME2_106;
}

// BFME2 0x008EC0C1 saves money * pct directly toward heroCost; RotWK RW 0x8F0502 adds d*5000 cap, /(3-d), and economy > 2
constexpr bool moneySaverUsesDifficultyScaling(GameEdition e)
{
	return e != GameEdition::BFME2_106;
}
} // namespace SkirmishAIEditionRules
