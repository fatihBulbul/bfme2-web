// OpenBFME. GPL-3.0. See ScorchMesh.h.

#include "GameClient/ScorchMesh.h"

#include "GameClient/MapChunks.h"
#include "GameEngineDevice/W3DDevice/GameClient/TerrainLightScale.h"
#include "GameEngineDevice/W3DDevice/GameClient/W3DObjectLighting.h"
#include "GameEngineDevice/W3DDevice/GameClient/WorldHeightMap.h"

#include <algorithm>
#include <cmath>

namespace
{
constexpr float kCell = 10.0f; // MAP_XY_FACTOR
constexpr float kHeightScale = 0.0390625f;
constexpr float kFarthest = 1.0e6f; // far past any map: a mark beyond it is damaged data

// getFlipState: the diagonal the terrain draws the cell with. The last row and column have no cell.
bool flipState(const WorldHeightMap &map, int x, int y)
{
	if (x < 0 || y < 0 || x >= map.getXExtent() - 1 || y >= map.getYExtent() - 1)
	{
		return false;
	}
	float u[4], v[4];
	std::uint8_t alpha[4];
	bool flip = false;
	map.getAlphaUVData(x, y, u, v, alpha, &flip, TerrainUvOptions());
	return flip;
}
} // namespace

void ScorchMesh::build(const std::vector<ScorchFx> &scorches, const WorldHeightMap &map)
{
	vertices.clear();
	indices.clear();
	marks = 0;
	const int border = map.getBorderSize();
	const int xExtent = map.getXExtent(), yExtent = map.getYExtent();
	for (int s = (int)scorches.size() - 1; s >= 0; --s)
	{
		const ScorchFx &mark = scorches[(size_t)s];
		if (mark.removed)
		{
			continue; // 0x67A44: a mark the radius clear 0x69C5F took away
		}
		++marks;
		const int type = mark.type < 0 || mark.type >= 9 ? 0 : mark.type;
		const float uOffset = (float)(type % 3) * (1.0f / 3);
		const float vOffset = (float)(type / 3) * (1.0f / 3);
		// cut to the map before the cast (the same cells for every mark a map can hold; a damaged map's value cannot overflow the int)
		const auto low = [&](float at) { return (int)std::max(std::floor((at - mark.radius) * (1.0f / kCell)) - 1.0f, (float)-border); };
		const auto high = [&](float at, int extent) {
			return (int)std::min(std::ceil((at + mark.radius) * (1.0f / kCell)) + 1.0f, (float)(extent - border));
		};
		if (!std::isfinite(mark.position.x) || !std::isfinite(mark.position.y) || !std::isfinite(mark.radius)
			|| std::fabs(mark.position.x) + std::fabs(mark.radius) > kFarthest || std::fabs(mark.position.y) + std::fabs(mark.radius) > kFarthest)
		{
			continue;
		}
		const int minX = low(mark.position.x), minY = low(mark.position.y);
		const int maxX = high(mark.position.x, xExtent), maxY = high(mark.position.y, yExtent);
		if (maxX - minX < 2 || maxY - minY < 2)
		{
			continue; // no cell on the map: nothing is drawn
		}

		const int first = (int)vertices.size();
		const float width = (float)(maxX - minX - 1) * kCell;
		const float height = (float)(maxY - minY - 1) * kCell;
		const float left = (float)minX * kCell;
		const float top = (float)minY * kCell;
		for (int j = minY; j < maxY; ++j)
		{
			const float y = (float)j * kCell;
			for (int i = minX; i < maxX; ++i)
			{
				if ((int)vertices.size() >= kMaxVertices)
				{
					vertices.resize((size_t)first);
					return;
				}
				const float x = (float)i * kCell;
				const int cx = std::max(0, std::min(i + border, xExtent - 1)); // getClippedHeight
				const int cy = std::max(0, std::min(j + border, yExtent - 1));
				vertices.push_back(Vertex{ x, y, (float)map.getHeight(cx, cy) * kHeightScale + 1.0f, (x - left) / width * (1.0f / 3) + uOffset,
					(y - top) / height * (1.0f / 3) + vOffset });
			}
		}
		const int row = maxX - minX;
		for (int j = 0; j < maxY - minY - 1; ++j)
		{
			for (int i = 0; i < maxX - minX - 1; ++i)
			{
				if ((int)indices.size() + 6 > kMaxIndices)
				{
					return;
				}
				const int a = first + j * row + i;
				if (flipState(map, i + minX + border, j + minY + border))
				{
					indices.insert(indices.end(), { a + 1, a + row, a, a + 1, a + 1 + row, a + row });
				}
				else
				{
					indices.insert(indices.end(), { a, a + 1 + row, a + row, a, a + 1, a + 1 + row });
				}
			}
		}
	}
}

void ScorchMesh::shade(const GlobalLightingData &lighting, std::uint8_t out[3])
{
	float raw[3];
	TerrainLightScale::rawScale(lighting, raw);
	const GlobalLight &light = lighting.tod[std::max(0, std::min(3, lighting.timeOfDay - 1))].terrain[0];
	const float scale = W3DObjectLightingUtil::effectColorScale(lighting);
	for (int c = 0; c < 3; ++c)
	{
		const float value = std::min(1.0f, scale * (raw[c] * light.diffuse[c] * 0.5f + light.ambient[c]));
		out[c] = (std::uint8_t)(int)(value * 255.0f);
	}
}
