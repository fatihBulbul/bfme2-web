// The terrain scorch marks' mesh: BaseHeightMapRenderObjClass::updateScorches (BFME2 1.06 0x678BB). Every expected value is worked out by hand
// from that body for a small synthetic map.

#include "GameClient/MapChunks.h"
#include "GameClient/ScorchMesh.h"
#include "GameEngineDevice/W3DDevice/GameClient/WorldHeightMap.h"
#include "GameLogic/FXEvents.h"
#include "GameLogic/GameLogic.h"
#include "doctest.h"
#include "LogicTestUtil.h"

#include <algorithm>
#include <limits>

namespace
{
// a map of width x width samples with a border of 2 cells; the height of a sample is 64 * x + y raw units
WorldHeightMap makeMap(int width)
{
	WorldHeightMap map;
	map.m_width = map.m_height = width;
	map.m_borderSize = 2;
	map.m_dataSize = width * width;
	for (int y = 0; y < width; ++y)
	{
		for (int x = 0; x < width; ++x)
		{
			map.m_data.push_back((std::uint16_t)(64 * x + y));
		}
	}
	return map;
}
} // namespace

TEST_CASE("scorch mesh: a mark is a grid of the map's cells one cell wider than its radius, one unit above the samples (BFME2 0x678BB)")
{
	const WorldHeightMap map = makeMap(40);
	ScorchMesh mesh;
	mesh.build({ ScorchFx{ Coord3D{ 105.0f, 95.0f, 0.0f }, 20.0f, 5 } }, map);
	// x: floor(85 / 10) - 1 = 7 up to (not with) ceil(125 / 10) + 1 = 14; y: floor(7.5) - 1 = 6 up to ceil(11.5) + 1 = 13
	REQUIRE(mesh.vertices.size() == 49);
	CHECK(mesh.indices.size() == 6 * 6 * 6);
	CHECK(mesh.marks == 1);
	const ScorchMesh::Vertex &a = mesh.vertices.front(), &b = mesh.vertices.back();
	CHECK(a.x == 70.0f);
	CHECK(a.y == 60.0f);
	CHECK(b.x == 130.0f);
	CHECK(b.y == 120.0f);
	// the sample under (7, 6) is (9, 8) with the border: 64 * 9 + 8 = 584; 584 * 0.0390625 = 22.8125
	CHECK(a.z == 23.8125f);
	// (15, 14): 974 * 0.0390625 = 38.046875
	CHECK(b.z == 39.046875f);
	// type 5 is column 2, row 1 of the 3 x 3 texture
	CHECK(a.u == doctest::Approx(2.0f / 3.0f));
	CHECK(a.v == doctest::Approx(1.0f / 3.0f));
	CHECK(b.u == doctest::Approx(1.0f));
	CHECK(b.v == doctest::Approx(2.0f / 3.0f));
	// an unflipped cell: (SW, NE, NW), (SW, SE, NE)
	const std::vector<std::int32_t> firstCell(mesh.indices.begin(), mesh.indices.begin() + 6);
	CHECK(firstCell == std::vector<std::int32_t>{ 0, 8, 7, 0, 1, 8 });
}

TEST_CASE("scorch mesh: the grid is cut at the map's extent and a type outside 0 .. 8 draws the first picture (BFME2 0x678BB)")
{
	const WorldHeightMap map = makeMap(12);
	ScorchMesh mesh;
	mesh.build({ ScorchFx{ Coord3D{ 0.0f, 0.0f, 0.0f }, 500.0f, 9 } }, map);
	// from -border (-2) to extent - border (10): 12 samples a side
	REQUIRE(mesh.vertices.size() == 144);
	CHECK(mesh.vertices.front().x == -20.0f);
	CHECK(mesh.vertices.back().x == 90.0f);
	CHECK(mesh.vertices.front().u == 0.0f);
	CHECK(mesh.vertices.front().v == 0.0f);
	CHECK(mesh.vertices.front().z == 1.0f);
}

TEST_CASE("scorch mesh: marks are written from the last slot, and the one that passes 8194 vertices ends the buffer (BFME2 0x678BB)")
{
	const WorldHeightMap map = makeMap(200);
	std::vector<ScorchFx> marks;
	for (int i = 0; i < 4; ++i)
	{
		marks.push_back(ScorchFx{ Coord3D{ 1000.0f, 1000.0f, 0.0f }, 250.0f, i });
	}
	ScorchMesh mesh;
	mesh.build(marks, map);
	// a mark: floor(75) - 1 = 74 up to ceil(125) + 1 = 126: 52 * 52 = 2704 samples; three fit (8112), the fourth is dropped
	CHECK(mesh.vertices.size() == 8112);
	CHECK(mesh.indices.size() == 3 * 51 * 51 * 6);
	CHECK(mesh.marks == 4);
	CHECK(mesh.vertices.front().v == doctest::Approx(1.0f / 3.0f)); // slot 3 first: type 3 is the second row
	CHECK(*std::max_element(mesh.indices.begin(), mesh.indices.end()) == 8111);
}

TEST_CASE("scorch mesh: the vertex colour is overbright * (ambient + 0.5 * light scale * diffuse), at most 1 (BFME2 0x678BB, RW 0x4670E1)")
{
	GlobalLightingData lighting;
	lighting.version = 8;
	lighting.timeOfDay = 2;
	lighting.terrainLightingMultiplier = 2.0f;
	lighting.hasTerrainLightScale = true;
	lighting.terrainLightScale[1] = 0.5f;
	GlobalLight &light = lighting.tod[1].terrain[0];
	light.ambient[0] = 0.25f;
	light.ambient[1] = 0.125f;
	light.ambient[2] = 0.0f;
	light.diffuse[0] = 1.0f;
	light.diffuse[1] = 0.5f;
	light.diffuse[2] = 0.25f;
	std::uint8_t out[3];
	ScorchMesh::shade(lighting, out);
	CHECK((int)out[0] == 255); // 2 * (0.25 + 0.5) = 1.5
	CHECK((int)out[1] == 127); // 2 * (0.125 + 0.5 * 0.5 * 0.5) = 0.5 -> 127.5
	CHECK((int)out[2] == 63);  // 2 * 0.125 = 0.25 -> 63.75
}

TEST_CASE("scorch mesh: a mark off the map or with damaged numbers adds nothing and leaves the others whole")
{
	const WorldHeightMap map = makeMap(40);
	const float nan = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
	ScorchMesh mesh;
	mesh.build({ ScorchFx{ Coord3D{ 105.0f, 95.0f, 0.0f }, 20.0f, 5 }, ScorchFx{ Coord3D{ nan, 95.0f, 0.0f }, 20.0f, 1 },
				   ScorchFx{ Coord3D{ 105.0f, inf, 0.0f }, 20.0f, 1 }, ScorchFx{ Coord3D{ 105.0f, 95.0f, 0.0f }, 3.0e30f, 1 },
				   ScorchFx{ Coord3D{ 9000.0f, 95.0f, 0.0f }, 20.0f, 1 }, ScorchFx{ Coord3D{ -9000.0f, -9000.0f, 0.0f }, 20.0f, 1 } },
		map);
	CHECK(mesh.vertices.size() == 49);
	CHECK(mesh.indices.size() == 216);
	CHECK(*std::max_element(mesh.indices.begin(), mesh.indices.end()) == 48);
}

TEST_CASE("scorch mesh: the radius clear hides every mark whose circle meets the circle, a duplicate brings it back (BFME2 0x69C5F, 0x67EA3, 0x678BB)")
{
	const WorldHeightMap map = makeMap(40);
	ScorchBuffer b;
	b.add(Coord3D{ 100.0f, 100.0f, 0.0f }, 20.0f, 1);
	b.add(Coord3D{ 140.0f, 100.0f, 0.0f }, 20.0f, 1);
	b.add(Coord3D{ 100.0f, 160.0f, 30.0f }, 20.0f, 1);
	std::uint64_t version = b.version();
	// the first is exactly 30 away (18, 24, 0): 20 + 10 is not above 30, so it stays
	b.removeInRadius(Coord3D{ 118.0f, 124.0f, 0.0f }, 10.0f);
	CHECK(!b.entries()[0].removed);
	CHECK(!b.entries()[1].removed); // sqrt(22 * 22 + 24 * 24) = 32.56 is above 30 too
	CHECK(b.version() == version + 1); // m_scorchesInBuffer = 0: the mesh is built again
	b.removeInRadius(Coord3D{ 118.0f, 124.0f, 0.0f }, 10.5f);
	CHECK(b.entries()[0].removed);
	CHECK(!b.entries()[1].removed);
	// the height counts: 30 below the third mark, a radius of 10 does not reach it
	b.removeInRadius(Coord3D{ 100.0f, 160.0f, 0.0f }, 10.0f);
	CHECK(!b.entries()[2].removed);
	ScorchMesh mesh;
	mesh.build(b.entries(), map);
	CHECK(mesh.marks == 2);
	// a duplicate of the hidden mark clears the flag, adds nothing and does not ask for a new mesh while two marks are in it
	version = b.version();
	b.add(Coord3D{ 101.0f, 100.0f, 0.0f }, 20.0f, 1);
	CHECK(b.entries().size() == 3);
	CHECK(!b.entries()[0].removed);
	CHECK(b.version() == version);
	mesh.build(b.entries(), map);
	CHECK(mesh.marks == 3);
	// with at most one mark in the mesh updateScorches builds it every frame: the mark is back at once
	b.removeInRadius(Coord3D{ 100.0f, 100.0f, 0.0f }, 500.0f);
	mesh.build(b.entries(), map);
	CHECK(mesh.marks == 0);
	CHECK(mesh.vertices.empty());
	version = b.version();
	b.add(Coord3D{ 100.0f, 100.0f, 0.0f }, 20.0f, 1);
	CHECK(b.version() == version + 1);
}

TEST_CASE("scorch mesh: the logic's radius clear asks the client to clear the marks there (BFME2 0x282CFB -> 0x91EEC)")
{
	struct Sink : FXEventSink
	{
		std::vector<FXEvent> events;
		void onFXEvent(const FXEvent &e) override { events.push_back(e); }
	} sink;
	logictest::LogicWorld f;
	GameLogic &logic = *f.logic;
	logic.fxEvents().setSink(&sink);
	logic.clearTaintArea(Coord3D{ 30.0f, 40.0f, 5.0f }, 75.0f, -1);
	REQUIRE(sink.events.size() == 1);
	CHECK(sink.events[0].kind == FXEvent::CLEAR_SCORCHES);
	CHECK(sink.events[0].position.x == 30.0f);
	CHECK(sink.events[0].position.y == 40.0f);
	CHECK(sink.events[0].position.z == 5.0f);
	CHECK(sink.events[0].radius == 75.0f);
	logic.fxEvents().setSink(nullptr);
}
