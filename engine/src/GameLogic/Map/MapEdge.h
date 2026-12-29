// OpenBFME. GPL-3.0.
// TerrainLogic::findClosestEdgePoint (vslot 0x34; RW 0x67D949, BFME2 1.06 0x27D5E0 on the active extent of vslot 0x20): the nearest map edge to a point in the
// order low y, high x, high y, low x (a later side only when strictly nearer), the point moved onto that side, its z the ground height there (vslot 0x18).

#pragma once

#include "Common/INIDataTypes.h"

class GameLogic;

namespace MapEdge
{
// false: the map has no active boundary (the edge is then taken as (0, 0) .. (0, 0), the caller reports it)
bool findClosestEdgePoint(const GameLogic &logic, const Coord3D &pos, Coord3D &out);
}
