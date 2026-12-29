// OpenBFME. GPL-3.0.
//
// TerrainFireClient (FIRELOGIC-106): the client's picture of the burning ground, BFME2 1.06's W3DFire (BFME2-Rebuild W3DFire.cpp, 1.06 RVAs):
//   * createParticleSystems 0x9873C: the `Fire` block's TerrainFireSystem always, its TerrainSmokeSystem when the detail level's EffectsLOD is above 1;
//     neither is saved. Both are GPU_TERRAINFIRE systems, which emit over TheFireLogicSystem's burning points (ParticleSystem::emitTerrainFire, 0x3B0869).
//   * update 0x98894, once per client frame: no fire system -> createParticleSystems; then, with EnableScorches and EffectsLOD above 1, when the frame is
//     past the next scorch frame: next = frame + (int)ScorchFrequency; per burning point a draw in 0 .. 1 below ScorchIntensity puts a scorch within 10
//     units of it, 1 above the ground, of type 7 (8 on a snowy map), radius ScorchSize.
// Client only: it reads the points copied from the logic and draws the client random stream.

#pragma once

#include "GameClient/FireSetting.h"
#include "GameClient/ParticleSys.h"

#include <cstdint>
#include <utility>
#include <vector>

class FXPlayback;

class TerrainFireClient
{
public:
	void setSetting(const FireSetting &setting) { m_setting = setting; }
	const FireSetting &setting() const { return m_setting; }
	void setEffectsLOD(int lod) { m_effectsLOD = lod; } ///< GameLODManager + 0x1778
	// 0x98894; `points` are the burning cells' centres, `snowy` the map's weather
	void update(FXPlayback &playback, const std::vector<std::pair<int, int>> &points, bool snowy);
	void destroyParticleSystems(FXPlayback &playback); ///< 0x98690
	FXParticleSystem::ParticleSystemID fireSystem() const { return m_fire; }
	FXParticleSystem::ParticleSystemID smokeSystem() const { return m_smoke; }

private:
	void createParticleSystems(FXPlayback &playback);

	FireSetting m_setting;
	int m_effectsLOD = 3; ///< the manager's constructor (0x201F3E)
	FXParticleSystem::ParticleSystemID m_fire = FXParticleSystem::INVALID_PARTICLE_SYSTEM_ID, m_smoke = FXParticleSystem::INVALID_PARTICLE_SYSTEM_ID;
	std::uint32_t m_nextScorchFrame = 0;
};
