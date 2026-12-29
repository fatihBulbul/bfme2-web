// OpenBFME. GPL-3.0.
// See GameLogic/Map/MapEdge.h.

#include "GameLogic/Map/MapEdge.h"

#include "GameLogic/GameLogic.h"
#include "GameLogic/SimMath.h"

bool MapEdge::findClosestEdgePoint(const GameLogic &logic, const Coord3D &pos, Coord3D &out)
{
	float hiX = 0.0f, hiY = 0.0f;
	const bool bounded = logic.getActiveExtent(hiX, hiY); // vslot 0x20, the active boundary
	if (!bounded)
	{
		hiX = hiY = 0.0f;
	}
	const float loX = 0.0f, loY = 0.0f;
	auto dist = [](float a, float b) { return SimMath::fstpDword(SimMath::absD(SimMath::pc24SubW((double)a, (double)b))); };
	const float d[4] = { dist(pos.y, loY), dist(pos.x, hiX), dist(pos.y, hiY), dist(pos.x, loX) };
	int best = 0;
	float bestD = d[0];
	for (int i = 1; i < 4; ++i)
	{
		if (d[i] < bestD)
		{
			bestD = d[i];
			best = i;
		}
	}
	out = pos;
	switch (best)
	{
	case 0: out.y = loY; break;
	case 1: out.x = hiX; break;
	case 2: out.y = hiY; break;
	default: out.x = loX; break;
	}
	out.z = logic.getGroundHeight(out.x, out.y); // vslot 0x18 (1.06 0x27D6BD)
	return bounded;
}
