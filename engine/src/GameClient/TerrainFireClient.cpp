// OpenBFME. GPL-3.0. See TerrainFireClient.h.

#include "GameClient/TerrainFireClient.h"

#include "GameClient/FXPlayback.h"

using namespace FXParticleSystem;

void TerrainFireClient::destroyParticleSystems(FXPlayback &playback)
{
	for (ParticleSystemID *id : { &m_fire, &m_smoke })
	{
		if (*id != INVALID_PARTICLE_SYSTEM_ID)
		{
			playback.particles().destroyParticleSystemByID(*id);
			*id = INVALID_PARTICLE_SYSTEM_ID;
		}
	}
}

void TerrainFireClient::createParticleSystems(FXPlayback &playback)
{
	destroyParticleSystems(playback);
	ParticleSystemManager &manager = playback.particles();
	if (const ParticleSystemTemplate *t = playback.particleTemplates().findTemplate(m_setting.terrainFireSystem))
	{
		m_fire = manager.createParticleSystem(t, true);
	}
	if (m_effectsLOD > 1)
	{
		if (const ParticleSystemTemplate *t = playback.particleTemplates().findTemplate(m_setting.terrainSmokeSystem))
		{
			m_smoke = manager.createParticleSystem(t, true);
		}
	}
}

void TerrainFireClient::update(FXPlayback &playback, const std::vector<std::pair<int, int>> &points, bool snowy)
{
	// the handles are cleared when their system goes
	if (!playback.particles().findParticleSystemByID(m_fire))
	{
		m_fire = INVALID_PARTICLE_SYSTEM_ID;
		createParticleSystems(playback);
	}
	const std::uint32_t frame = playback.clientFrame();
	if (!m_setting.enableScorches || m_effectsLOD <= 1 || frame <= m_nextScorchFrame)
	{
		return;
	}
	W3DDrawRandom &rng = playback.clientRandom();
	m_nextScorchFrame = frame + (std::uint32_t)(int)m_setting.scorchFrequency.getValue(rng);
	for (const std::pair<int, int> &p : points)
	{
		if (!(m_setting.scorchIntensity > rng.real(0.0f, 1.0f)))
		{
			continue;
		}
		Coord3D at;
		at.z = playback.groundHeight((float)p.first, (float)p.second) + 1.0f;
		at.y = (float)p.second + rng.real(-10.0f, 10.0f); // y draws first
		at.x = (float)p.first + rng.real(-10.0f, 10.0f);
		playback.addMapScorch(at, m_setting.scorchSize.getValue(rng), snowy ? 8 : 7);
	}
}
