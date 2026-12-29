// OpenBFME. GPL-3.0.
//
// FireLogicSystem: TheFireLogicSystem, the burning ground of the map (BFME2 1.06 decomp FireLogicSystem.cpp / FireLogicSystem.h, functions 0x285672 ..
// 0x2885ED; the addresses here are 1.06 RVAs). data\ini\firelogicsystem.ini gives the four terrain types; the map's flammability bytes (blend tile data
// version 16 .. 24) give each 10 x 10 cell one of them.
//
// TARGET FACTS (read from the decomp where it is tier A, else from the disassembly):
//   * a cell (0x14 bytes): the state (0 none, 1 burning, 2 burnt out), the fuel and the burn rate (u16), the decay (10 bits), the resistance (8 bits), the
//     highest burn rate (12 bits), bit 30 "newly ignited" and bit 31 "burnt out by its fire" (it grows back), the objects and the trees that stand on it;
//   * NewMap (0x287015): rows = floor(hi.x * 0.1) + 1 and cols likewise of getMaximumPathfindExtent; each cell takes the limits of its terrain type (type 0
//     has none: nothing burns there);
//   * update (0x287FAD), once per logic frame, one tenth of the rows at a time: (1) a burning cell's rate falls by its decay and the weather's, the rate is
//     taken from the fuel and from the lumber of its trees, at rate 0 or without fuel it is burnt out; (2) every burning cell gives its rate as
//     DAMAGE_LOGICAL_FIRE / DEATH_BURNED to each object on it, summed per object, in object id order, not to one high above the terrain; (3) a cell with
//     fuel takes over the four neighbours' rates above its resistance, to at most its highest burn rate; MaxCellsBurning bounds the burning set;
//   * an object stands on cells while it is in the world (0x28DCC4 / 0x28BAC0 -> 0x287552): one that is not IMMOBILE and small (or with a bounding circle
//     below 30) on one cell; another on every cell its ACTIVE shapes (offset z up to 10) cover, and an IMMOBILE one gives these cells its template's
//     Flammability block (0x285F43; no block: zeros, so nothing burns under it). Trees do the same with one cell (0x286373). When the last one leaves,
//     the cell goes back towards its terrain type (0x285778);
//   * ChangeBurnRateInArea / ChangeFuelInArea (0x2871A4, 0x2873DF, 0x2864E6): a midpoint circle of rows.
// PORT: the snapshot is OpenBFME's own (run-length cells in the obfme:Weather trailer, S-7777) and the state hash has a section only once a cell was ignited.

#pragma once

#include "Common/INIDataTypes.h"
#include "Common/INI.h"

#include <climits>
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

class ArchiveFileSystem;
class GameLogic;
class Object;
class PathfindTerrain;
class StateHasher;
class ThingTemplate;
class Xfer;

class FireLogicSystem
{
public:
	enum State
	{
		STATE_NONE = 0,
		STATE_BURNING = 1,
		STATE_BURNT = 2
	};
	enum
	{
		TERRAIN_TYPES = 4, ///< 0x285EF6's four TerrainCellType records
		SLICES = 10
	};
	struct Limits ///< the TerrainCellType block and the template's Flammability block
	{
		RGBColor color{};
		std::string name;
		std::uint32_t fuel = 0;       ///< at most 0xFFFF
		std::uint32_t maxBurnRate = 0; ///< at most 0xFFF
		std::uint32_t decay = 0;      ///< at most 0x3FF
		std::uint32_t resistance = 0; ///< at most 0xFF
	};
	struct Settings
	{
		int maxCellsBurning = INT_MAX; ///< 0x286EC8: 0x7FFFFFFF without the row
		Limits types[TERRAIN_TYPES];
		bool loaded = false;
	};
	struct Cell
	{
		std::uint16_t fuel = 0, rate = 0, decay = 0, maxRate = 0;
		std::uint8_t resistance = 0;
		std::uint8_t state = STATE_NONE;
		bool ignited = false; ///< bit 30: a rate given since the cell's last update
		bool regrows = false; ///< bit 31
		std::int32_t objects = -1, trees = -1; ///< heads of the node lists
	};

	explicit FireLogicSystem(GameLogic &logic);
	~FireLogicSystem();

	// data\ini\firelogicsystem.ini; false with an error naming the problem
	static bool load(ArchiveFileSystem &fs, Settings &out, std::string *error);
	static bool scan(const std::string &text, Settings &out, std::string *error);
	void setSettings(const Settings &s) { m_settings = s; }
	const Settings &settings() const { return m_settings; }

	void reset();
	// 0x287015; then (PORT) the trees and objects already there take their cells. `macros`: the table the templates were loaded with. The terrain must outlive the grid
	void newMap(const PathfindTerrain &terrain, const INIMacroTable &macros);
	void update(); ///< 0x287FAD

	// ---- who stands where ----
	void objectEntered(const Object &obj);    ///< 0x28DCC4 -> 0x287C21
	void objectLeft(const Object &obj);       ///< 0x28BAC0 -> 0x287C39
	void objectMoved(const Object &obj, bool changed); ///< 0x292D49 (a new position or angle) and 0x28AB75 (a new geometry): leave, enter
	void treeAdded(std::uint32_t treeId, int record, const Coord3D &position, const ThingTemplate &tmpl); ///< 0x286373
	void treeRemoved(std::uint32_t treeId, const Coord3D &position); ///< 0x28641F

	// ---- the changes ----
	void changeFuelInArea(const Coord3D &pos, float radius, int fuel, int maxBurnRate, int decay, int resistance, bool onlyBurning); ///< 0x2864E6
	void changeBurnRateInArea(const Coord3D &pos, float radius, int amount, bool onlyBurning); ///< 0x2871A4
	// 0x2873DF: only the cells whose centre's offset from `pos`, dotted with `dir` (not normalised), is at least `threshold`
	void changeBurnRateInArea(const Coord3D &pos, float radius, const Coord3D &dir, float threshold, int amount, bool onlyBurning);
	void changeBurnRateEverywhere(int amount); ///< 0x287519

	// ---- the questions ----
	bool hasGrid() const { return !m_cells.empty(); }
	int rows() const { return m_rows; } ///< the x cells
	int cols() const { return m_cols; } ///< the y cells
	const Cell *cellAt(int x, int y) const { return x >= 0 && y >= 0 && x < m_rows && y < m_cols ? &m_cells[index(x, y)] : nullptr; }
	bool isBurning(int cellX, int cellY) const { const Cell *c = cellAt(cellX, cellY); return c && c->rate > 0; }
	bool isBurningAt(float worldX, float worldY) const; ///< the cell floor((v + 0.5) * 0.1), as the AI's site test reads it
	bool anyBurning() const { return m_burning > 0; }
	int burningCells() const { return m_burning; }
	const std::set<std::pair<int, int>> &burningPoints() const { return m_points; } ///< + 0x84 as cells; for the client's flames
	static int worldCentre(int cell) { return cell * 10 + 5; }                        ///< the world's integer retail keeps in + 0x84
	int stateAt(int worldX, int worldY) const; ///< 0x286459 (getCellKind)
	int registeredCells(const Object &obj) const; ///< the node count, -1 when the object is not registered
	// the changes of the cells' states, for the client: it only grows, a client rereads the grid when it differs
	std::uint32_t revision() const { return m_revision; }
	bool everIgnited() const { return m_everIgnited; }

	void crc(StateHasher &h) const;
	struct Staged
	{
		int rows = 0, cols = 0, slice = 0;
		bool everIgnited = false;
		std::uint32_t burnt = 0, consumed = 0;
		std::vector<Cell> cells;
		std::set<std::pair<int, int>> points;
		std::vector<std::pair<std::int32_t, std::uint32_t>> stale; ///< (cell, tree id): a harvested tree keeps its node
	};
	void xfer(Xfer &x, Staged *staged); ///< loading reads into `staged`
	void commit(Staged &&staged);        ///< after every object and tree is loaded
	void rebuild();                      ///< a snapshot from before the grid was saved: the map's own start with today's objects and trees
	static std::string stopLine(); ///< [S-7777]

private:
	struct Node
	{
		std::uint32_t id = 0;
		std::int32_t record = -1; ///< a tree's record index
		std::int32_t next = -1;
	};
	struct Registration
	{
		bool in = false;
		std::vector<std::int32_t> cells;
	};
	size_t index(int x, int y) const { return (size_t)x * (size_t)m_cols + (size_t)y; }
	Cell *cell(int x, int y) { return x >= 0 && y >= 0 && x < m_rows && y < m_cols ? &m_cells[index(x, y)] : nullptr; }
	void setRate(Cell &c, unsigned rate);
	void setRegrows(Cell &c, bool on);
	void setState(Cell &c, int state);
	int terrainType(int x, int y) const;
	bool underwater(int x, int y) const;
	void resetCell(int x, int y);                         ///< 0x285778
	void changeCellToTemplate(Cell &c, const Limits &l);   ///< 0x285F43
	const Limits &flammabilityOf(const ThingTemplate &tt); ///< the Flammability block 0x33BC6A, zeros without one
	bool addObjectNode(std::uint32_t id, int x, int y);    ///< 0x286D4E(add): true when the cell is new to the object
	void removeObjectNode(std::uint32_t id, int cellIndex); ///< 0x286D4E(remove)
	std::int32_t newNode(std::uint32_t id, std::int32_t record, std::int32_t next);
	void freeNode(std::int32_t n);
	void registerObject(const Object &obj, Registration &r); ///< 0x287552
	bool singleCell(const Object &obj, int &x, int &y) const;
	void changeFuelRow(int left, int right, int y, int fuel, int maxBurnRate, int decay, int resistance, bool onlyBurning); ///< 0x285DC5
	void changeRateCell(int x, int y, int amount, bool onlyBurning);
	void standAll();
	template <class Row> static void circle(const Coord3D &pos, float radius, Row row);

	GameLogic &m_logic;
	Settings m_settings;
	const PathfindTerrain *m_terrain = nullptr;
	int m_rows = 0, m_cols = 0;   ///< + 0x78, + 0x7C
	int m_slice = 0;              ///< + 0x80
	std::vector<Cell> m_cells;    ///< + 0x70
	std::set<std::pair<int, int>> m_points; ///< + 0x84: the burning cells (retail keeps their centres), in x then y order
	std::uint16_t m_regrow = 1;   ///< + 0x94
	std::vector<Node> m_nodes;
	std::int32_t m_freeNode = -1;
	std::vector<Registration> m_registered; ///< by object id (retail: the count in the object)
	std::unordered_map<const ThingTemplate *, Limits> m_flammability;
	std::unique_ptr<INIEnvironment> m_env;
	int m_burning = 0, m_regrowing = 0; ///< cells with a rate / with bit 31: the update has nothing to do when both are 0
	bool m_everIgnited = false;
	std::uint32_t m_burnt = 0, m_consumed = 0; ///< running totals for the hash
	std::uint32_t m_revision = 0;
};
