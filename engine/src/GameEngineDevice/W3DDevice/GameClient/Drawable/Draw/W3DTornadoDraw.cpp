// OpenBFME. GPL-3.0.
// See W3DTornadoDraw.h. Client only: it reads the drawable's place and the object's player, and changes nothing of the logic.

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic ignored "-Winvalid-offsetof"
#endif

#include "GameEngineDevice/W3DDevice/GameClient/Drawable/Draw/W3DTornadoDraw.h"

#include <cstddef>
#include <iterator>

namespace
{
// 0x330D91: the block's fields up to its End
void parseDecalTemplate(INI *ini, void *, void *store, const void *)
{
	ini->initFromINI(store, RadiusDecalTemplateFieldParse());
}

const FieldParse kTornadoFields[] = {
	{ "DecalTemplate", parseDecalTemplate, nullptr, (int)offsetof(W3DTornadoDrawModuleData, m_decalTemplate) },
	{ "DecalCount", INI::parseUnsignedInt, nullptr, (int)offsetof(W3DTornadoDrawModuleData, m_decalCount) },
	{ "DecalMaxRadius", INI::parseReal, nullptr, (int)offsetof(W3DTornadoDrawModuleData, m_decalMaxRadius) },
	{ nullptr, nullptr, nullptr, 0 },
};
} // namespace

void W3DTornadoDrawModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	p.add(kTornadoFields);
}

float W3DTornadoDraw::normalizeAngle(float angle)
{
	const float pi = 3.14159274f, twoPi = 6.28318548f; // 0x7C7468, 0x7C746C
	while (angle > pi)
	{
		angle -= twoPi;
	}
	while (angle <= -pi)
	{
		angle += twoPi;
	}
	return angle;
}

W3DTornadoDraw::W3DTornadoDraw(const W3DTornadoDrawModuleData &data, const TornadoOwner &owner)
	: m_data(data)
{
	const RadiusDecalTemplate &t = data.m_decalTemplate;
	if (!owner.havePlayer || t.texture.empty() || (t.onlyVisibleToOwningPlayer && !owner.isLocal))
	{
		return; // 0x331478, 0x331487, 0x33149F .. 0x3314B2
	}
	for (unsigned i = 0; i < data.m_decalCount; ++i)
	{
		const float radius = (float)i * t.maxRadius / (float)data.m_decalCount; // 0xD19A0 .. 0xD19A9
		if (!(radius > 0.0f))
		{
			continue; // 0x331496
		}
		Decal d;
		d.size = radius * 2.0f;
		d.rgb = (t.color ? t.color : owner.color) & 0xFFFFFFu;
		d.terrainOnly = radius > 110.0f; // 0x33153A
		m_decals.push_back(d);
	}
}

void W3DTornadoDraw::step(unsigned clientFrame)
{
	const RadiusDecalTemplate &t = m_data.m_decalTemplate;
	const float full = t.maxRadius * 2.0f;
	const bool spiral = t.rotationsPerMinute > 0.0f && t.spiralAcceleration > 0.0f && full > 0.0f; // 0x331103, 0x33110C, 0x331115
	for (Decal &d : m_decals)
	{
		if (!spiral)
		{
			d.opacity = RadiusCursor::throbOpacity(t, clientFrame, true); // 0x3310DF
			if (t.rotationsPerMinute != 0.0f)
			{
				d.angle = (float)clientFrame * ((1.0f / 30.0f) * 0.0174532924f * t.rotationsPerMinute * 60.0f); // 0x3311C1 .. 0x3311FA
			}
			continue;
		}
		float size = d.size - t.spiralAcceleration; // 0x331123
		if (size < 0.0f)
		{
			size += full;
		}
		else if (size > full)
		{
			size = full;
		}
		d.size = size;
		const float in = 1.0f - size / full;
		const float strength = in * in;
		const float turn = strength * t.rotationsPerMinute; // 0x331168: radians a frame; a statement of its own, so that no compiler fuses it with the sum
		d.angle = normalizeAngle(turn + d.angle);           // 0x33116D .. 0x331183
		d.opacity = (int)(strength * 255.0f);                                // 0x331186 .. 0x331197
		d.rgb = (std::uint32_t)d.opacity * 0x10101u;                         // 0x33119C .. 0x3311AC: grey of the same strength
	}
}

void W3DTornadoDraw::append(const Coord3D &position, std::vector<SelectionDecal> &out) const
{
	const RadiusDecalTemplate &t = m_data.m_decalTemplate;
	for (auto d = m_decals.rbegin(); d != m_decals.rend(); ++d)
	{
		SelectionDecal s;
		s.position = position; // 0x330DFD
		s.drawZ = position.z;
		s.size = d->size;
		s.angle = d->angle;
		s.texture = t.texture;
		s.texture2 = t.texture2;
		s.style = t.style;
		s.color = RadiusCursor::packedColor(t.style, d->rgb, d->opacity); // Shadow::setColor 0x330995
		s.terrainOnly = d->terrainOnly;
		out.push_back(std::move(s));
	}
}

void W3DTornadoDraws::clear()
{
	m_entries.clear();
	m_now = 0;
}

void W3DTornadoDraws::begin(unsigned now)
{
	m_now = now;
	for (auto &e : m_entries)
	{
		e.second.seen = false;
	}
}

void W3DTornadoDraws::visit(std::uint32_t drawable, const W3DTornadoDrawModuleData &data, const Coord3D &position, const std::function<TornadoOwner()> &owner)
{
	auto it = m_entries.find(drawable);
	if (it == m_entries.end())
	{
		it = m_entries.emplace(drawable, Entry{ W3DTornadoDraw(data, owner()), position, m_now, true }).first;
	}
	Entry &e = it->second;
	e.seen = true;
	e.position = position;
	for (; e.next <= m_now; ++e.next)
	{
		e.draw.step(e.next);
	}
}

void W3DTornadoDraws::end(std::vector<SelectionDecal> &out)
{
	for (auto it = m_entries.begin(); it != m_entries.end();)
	{
		it = it->second.seen ? std::next(it) : m_entries.erase(it); // the drawable is gone: ~W3DTornadoDraw 0xD18AB
	}
	for (auto it = m_entries.rbegin(); it != m_entries.rend(); ++it)
	{
		const size_t first = out.size();
		it->second.draw.append(it->second.position, out);
		for (size_t i = first; i < out.size(); ++i)
		{
			out[i].drawable = it->first;
		}
	}
}
