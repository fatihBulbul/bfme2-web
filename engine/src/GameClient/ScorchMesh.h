// OpenBFME. GPL-3.0.
//
// ScorchMesh: the vertices and triangles of the terrain scorch marks, BaseHeightMapRenderObjClass::updateScorches (BFME2 1.06 0x678BB,
// BaseHeightMap.cpp:483). Client / draw only: never read by the logic.
//
//   * every mark is a grid of the height map's own cells (10 units) one cell wider than its radius on each side, cut at the map's extent,
//     one unit above the height samples, so it follows the ground exactly; a cell's diagonal is the terrain's (getFlipState);
//   * the marks are written from the last slot of the buffer to the first (a mark in a lower slot is drawn over one in a higher slot), and the
//     buffer holds 8194 vertices and 49164 indices: the mark that no longer fits, and every one after it, is not drawn;
//   * the vertex colour is min(1, overbright * (terrain ambient + 0.5 * terrain light scale * terrain diffuse)), cut to a byte.

#pragma once

#include "GameClient/ClientEffects.h"

#include <cstdint>
#include <vector>

class WorldHeightMap;
struct GlobalLightingData;

struct ScorchMesh
{
	static constexpr int kMaxVertices = 8194;
	static constexpr int kMaxIndices = 49164;

	struct Vertex
	{
		float x, y, z, u, v;
	};
	std::vector<Vertex> vertices;
	std::vector<std::int32_t> indices;
	int marks = 0; // m_scorchesInBuffer: the marks begun

	void build(const std::vector<ScorchFx> &scorches, const WorldHeightMap &map);

	// The vertex colour's three bytes for the map's lighting (the first terrain light of its time of day).
	static void shade(const GlobalLightingData &lighting, std::uint8_t out[3]);
};
