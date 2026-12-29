// OpenBFME. GPL-3.0.
// FireLogicSystem: see FireLogicSystem.h (BFME2 1.06 decomp FireLogicSystem.cpp; the addresses are 1.06 RVAs).

#include "GameLogic/Map/FireLogicSystem.h"

#include "Common/StateHash.h"
#include "Common/Thing/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/AI/AIPathfind.h"
#include "GameLogic/AI/AIPathfindHost.h"
#include "GameLogic/AI/AIWorld.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/GlobalWeatherSystem.h"
#include "GameLogic/Map/TerrainTrees.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/Object/Object.h"
#include "GameLogic/ObjectTemplateInfo.h"
#include "GameLogic/SimMath.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <stdexcept>

namespace
{
constexpr const char *kFile = "data\\ini\\firelogicsystem.ini";
constexpr std::uint32_t kMaxFuel = 0xFFFF, kMaxRate = 0xFFF, kMaxDecay = 0x3FF, kMaxResistance = 0xFF;
constexpr float kSmallCircle = 30.0f;  ///< 0x287552: an object that may move with a bounding circle below it stands on one cell
constexpr float kShapeLift = 10.0f;    ///< a shape that starts higher burns nothing

// x87: floor(v * 0.1f + 0.5), stored as a float, fistp
int cellOf(float v)
{
	return SimMath::fistp32((double)SimMath::fstpDword(SimMath::floorD(SimMath::pc24AddW(SimMath::pc24MulW((double)v, (double)0.1f), 0.5))));
}

// floor((v + 0.5f) * 0.1f)
int cellOfPoint(float v)
{
	return SimMath::fistp32(SimMath::floorD((double)SimMath::mulf32(SimMath::addf32(v, 0.5f), 0.1f)));
}

float cellCentre(int c)
{
	return SimMath::fstpDword(SimMath::pc24MulW(SimMath::pc24AddW((double)c, 0.5), 10.0));
}

// INI::parseUnsignedInt with the "value out of range, expected 0..%d" test of 0x33BC6A and the TerrainCellType table
void parseLimited(INI *ini, void *, void *store, const void *userData)
{
	std::uint32_t v = 0;
	INI::parseUnsignedInt(ini, nullptr, &v, nullptr);
	const std::uint32_t most = (std::uint32_t)(std::uintptr_t)userData;
	if (v > most)
	{
		throw INIException(3, "value out of range, expected 0..%u instead of %u", most, v);
	}
	*static_cast<std::uint32_t *>(store) = v;
}

struct Block ///< the block being read: the table's `instance`
{
	FireLogicSystem::Limits limits;
	bool hasBody = false;
	float bodyMaxHealth = 0.0f;
};

// 0x33B677: the fuel as a part of the body's MaxHealth (ftol: towards zero)
void parseFuelFactor(INI *ini, void *instance, void *, const void *)
{
	Block &b = *static_cast<Block *>(instance);
	if (!b.hasBody)
	{
		throw INIException(3, "Can't use FuelFactor without defining Body first");
	}
	float factor = 0.0f;
	INI::parseReal(ini, nullptr, &factor, nullptr);
	const int fuel = SimMath::ftol2Low32((double)SimMath::pc24Mul(factor, b.bodyMaxHealth));
	if ((std::uint32_t)fuel > kMaxFuel)
	{
		throw INIException(3, "value out of range, expected 0..%u instead of %u", kMaxFuel, (std::uint32_t)fuel);
	}
	b.limits.fuel = (std::uint32_t)fuel;
}

#define LIMIT(token, member, most) { token, parseLimited, (const void *)(std::uintptr_t)(most), (int)(offsetof(Block, limits) + offsetof(FireLogicSystem::Limits, member)) }
const FieldParse kFlammability[] = {
	LIMIT("Fuel", fuel, kMaxFuel),
	{ "FuelFactor", parseFuelFactor, nullptr, 0 },
	LIMIT("MaxBurnRate", maxBurnRate, kMaxRate),
	LIMIT("Decay", decay, kMaxDecay),
	LIMIT("Resistance", resistance, kMaxResistance),
	{ nullptr, nullptr, nullptr, 0 },
};
const FieldParse kTerrainCell[] = {
	{ "Color", INI::parseRGBColor, nullptr, (int)(offsetof(Block, limits) + offsetof(FireLogicSystem::Limits, color)) },
	{ "Name", INI::parseQuotedAsciiString, nullptr, (int)(offsetof(Block, limits) + offsetof(FireLogicSystem::Limits, name)) },
	LIMIT("Fuel", fuel, kMaxFuel),
	LIMIT("MaxBurnRate", maxBurnRate, kMaxRate),
	LIMIT("Decay", decay, kMaxDecay),
	LIMIT("Resistance", resistance, kMaxResistance),
	{ nullptr, nullptr, nullptr, 0 },
};
#undef LIMIT

void parseTerrainCellType(INI *ini, void *instance, void *, const void *)
{
	std::uint32_t type = 0;
	INI::parseUnsignedInt(ini, nullptr, &type, nullptr);
	if (type >= FireLogicSystem::TERRAIN_TYPES)
	{
		throw INIException(3, "TerrainCellType %u: the map knows the types 0 to 3", type);
	}
	Block b;
	ini->initFromINI(&b, kTerrainCell);
	static_cast<FireLogicSystem::Settings *>(instance)->types[type] = b.limits;
}

const FieldParse kSystem[] = {
	{ "MaxCellsBurning", INI::parseInt, nullptr, (int)offsetof(FireLogicSystem::Settings, maxCellsBurning) },
	{ "TerrainCellType", parseTerrainCellType, nullptr, 0 },
	{ nullptr, nullptr, nullptr, 0 },
};

bool readSettings(ArchiveFileSystem *fs, const std::string *text, FireLogicSystem::Settings &out, std::string *error)
{
	FireLogicSystem::Settings s;
	INIEnvironment env;
	env.fileSystem = fs;
	env.blocks.registerBlock("FireLogicSystem", [&s](INI *ini) {
		ini->initFromINI(&s, kSystem);
		s.loaded = true;
	});
	try
	{
		INI ini(env);
		if (text)
		{
			ini.loadMemory("firelogicsystem.ini", std::vector<std::uint8_t>(text->begin(), text->end()), INI_LOAD_OVERWRITE);
		}
		else
		{
			ini.load(kFile, INI_LOAD_OVERWRITE);
		}
	}
	catch (const std::exception &e)
	{
		if (error)
		{
			*error = std::string("fire logic: ") + e.what();
		}
		return false;
	}
	if (!s.loaded)
	{
		if (error)
		{
			*error = std::string("fire logic: no FireLogicSystem block in ") + kFile;
		}
		return false;
	}
	out = s;
	return true;
}

unsigned kindBit(const char *name)
{
	const int k = ObjectTemplateInfoBuilder::kindOfIndex(name);
	if (k < 0)
	{
		throw std::logic_error(std::string("fire logic: the KindOf name ") + name + " is not known");
	}
	return (unsigned)k;
}

bool immobile(const Object &obj)
{
	static const unsigned bit = kindBit("IMMOBILE"); // template + 0x108 bit 2
	return obj.isKindOf(bit);
}
} // namespace

FireLogicSystem::FireLogicSystem(GameLogic &logic)
	: m_logic(logic)
{
}

FireLogicSystem::~FireLogicSystem() = default;

bool FireLogicSystem::load(ArchiveFileSystem &fs, Settings &out, std::string *error)
{
	return readSettings(&fs, nullptr, out, error);
}

bool FireLogicSystem::scan(const std::string &text, Settings &out, std::string *error)
{
	return readSettings(nullptr, &text, out, error);
}

void FireLogicSystem::reset()
{
	m_terrain = nullptr;
	m_rows = m_cols = m_slice = 0;
	m_cells.clear();
	m_points.clear();
	m_nodes.clear();
	m_freeNode = -1;
	m_registered.clear();
	m_flammability.clear();
	m_env.reset();
	m_burning = m_regrowing = 0;
	m_everIgnited = false;
	m_burnt = m_consumed = 0;
	++m_revision;
}

// 0x287015
void FireLogicSystem::newMap(const PathfindTerrain &terrain, const INIMacroTable &macros)
{
	reset();
	if (!m_settings.loaded)
	{
		return; // a game without the FireLogicSystem block (a synthetic test, BFME1's data) has no fire grid
	}
	m_terrain = &terrain;
	m_env = std::make_unique<INIEnvironment>();
	m_env->macros = macros;
	float loX = 0.0f, loY = 0.0f, hiX = 0.0f, hiY = 0.0f;
	terrain.getMaximumPathfindExtent(loX, loY, hiX, hiY);
	m_rows = SimMath::fistp32(SimMath::floorD((double)SimMath::pc24Mul(hiX, 0.1f))) + 1;
	m_cols = SimMath::fistp32(SimMath::floorD((double)SimMath::pc24Mul(hiY, 0.1f))) + 1;
	if (m_rows < 1 || m_cols < 1)
	{
		m_rows = m_cols = 0;
		return;
	}
	m_cells.resize((size_t)m_rows * (size_t)m_cols);
	for (int x = 0; x < m_rows; ++x)
	{
		for (int y = 0; y < m_cols; ++y)
		{
			if (const int type = terrainType(x, y))
			{
				changeCellToTemplate(m_cells[index(x, y)], m_settings.types[type]);
			}
		}
	}
	standAll();
}

// PORT: the grid may be made after trees and objects exist (a test's order; a snapshot without the grid)
void FireLogicSystem::standAll()
{
	const std::vector<TerrainTrees::Record> &trees = m_logic.trees().records();
	for (size_t i = 0; i < trees.size(); ++i)
	{
		if (trees[i].clientId != 0 && trees[i].tmpl)
		{
			treeAdded(trees[i].clientId, (int)i, trees[i].position, *trees[i].tmpl);
		}
	}
	std::vector<const Object *> objects;
	for (const Object *o = m_logic.getFirstObject(); o; o = o->getNextObject())
	{
		if (o->isInWorld() && m_logic.hasPartitionEntry(*o))
		{
			objects.push_back(o);
		}
	}
	std::sort(objects.begin(), objects.end(), [](const Object *a, const Object *b) { return a->getID() < b->getID(); });
	for (const Object *o : objects)
	{
		objectEntered(*o);
	}
}

void FireLogicSystem::setRate(Cell &c, unsigned rate)
{
	const std::uint16_t r = (std::uint16_t)rate;
	if ((c.rate != 0) != (r != 0))
	{
		m_burning += r != 0 ? 1 : -1;
	}
	if (r != 0)
	{
		m_everIgnited = true;
	}
	c.rate = r;
}

void FireLogicSystem::setRegrows(Cell &c, bool on)
{
	if (c.regrows != on)
	{
		m_regrowing += on ? 1 : -1;
		c.regrows = on;
	}
}

void FireLogicSystem::setState(Cell &c, int state)
{
	if (c.state != (std::uint8_t)state)
	{
		c.state = (std::uint8_t)state;
		++m_revision; // + 0x9C, the client's cell callback
	}
}

// 0x6730B -> 0xAE234: the map's flammability byte at the cell's centre
int FireLogicSystem::terrainType(int x, int y) const
{
	const int type = m_terrain->fireTerrainType(cellCentre(x), cellCentre(y));
	if (type < 0 || type >= TERRAIN_TYPES)
	{
		// retail reads past its four records; no 1.06 map holds such a byte
		throw std::runtime_error("fire logic: the map's flammability byte " + std::to_string(type) + " at cell " + std::to_string(x) + ", " + std::to_string(y) +
		                         " is not one of the four terrain types");
	}
	return type;
}

bool FireLogicSystem::underwater(int x, int y) const
{
	return m_terrain->isUnderwater(cellCentre(x), cellCentre(y), nullptr, nullptr);
}

// 0x285778
void FireLogicSystem::resetCell(int x, int y)
{
	Cell &c = m_cells[index(x, y)];
	if (const int type = terrainType(x, y))
	{
		const Limits &l = m_settings.types[type];
		if (l.fuel < c.fuel)
		{
			c.fuel = (std::uint16_t)l.fuel;
		}
		if (l.maxBurnRate < c.maxRate)
		{
			c.maxRate = (std::uint16_t)l.maxBurnRate;
		}
		if (l.decay > c.decay)
		{
			c.decay = (std::uint16_t)l.decay;
		}
		if (l.resistance > c.resistance)
		{
			c.resistance = (std::uint8_t)l.resistance;
		}
	}
	else
	{
		c.fuel = 0;
		c.maxRate = 0;
		c.decay = 0;
		c.resistance = 0;
	}
	setRegrows(c, false);
}

// 0x285F43 (and the copy in NewMap)
void FireLogicSystem::changeCellToTemplate(Cell &c, const Limits &l)
{
	c.fuel = (std::uint16_t)l.fuel;
	c.decay = (std::uint16_t)l.decay;
	c.maxRate = (std::uint16_t)l.maxBurnRate;
	c.resistance = (std::uint8_t)l.resistance;
}

const FireLogicSystem::Limits &FireLogicSystem::flammabilityOf(const ThingTemplate &tt)
{
	const auto found = m_flammability.find(&tt);
	if (found != m_flammability.end())
	{
		return found->second;
	}
	std::string text;
	for (const RawBlock &b : tt.rawBlocks())
	{
		if (b.field != "Flammability")
		{
			continue;
		}
		for (const RawLine &l : b.lines)
		{
			text += l.text;
			text += '\n';
		}
	}
	Block block;
	if (!text.empty())
	{
		for (const auto &n : tt.behaviorModules().nuggets())
		{
			if (const ActiveBodyModuleData *body = dynamic_cast<const ActiveBodyModuleData *>(n.data.get()))
			{
				block.hasBody = true;
				block.bodyMaxHealth = body->m_maxHealth;
				break;
			}
		}
		m_env->blocks = INIBlockRegistry();
		m_env->blocks.registerBlock("Flammability", [&block](INI *ini) { ini->initFromINI(&block, kFlammability); });
		INI ini(*m_env);
		ini.loadMemory(tt.getName() + "#Flammability", std::vector<std::uint8_t>(text.begin(), text.end()), INI_LOAD_CHILD_OBJECT);
	}
	return m_flammability.emplace(&tt, block.limits).first->second;
}

std::int32_t FireLogicSystem::newNode(std::uint32_t id, std::int32_t record, std::int32_t next)
{
	std::int32_t n = m_freeNode;
	if (n >= 0)
	{
		m_freeNode = m_nodes[(size_t)n].next;
	}
	else
	{
		n = (std::int32_t)m_nodes.size();
		m_nodes.emplace_back();
	}
	m_nodes[(size_t)n] = Node{ id, record, next };
	return n;
}

void FireLogicSystem::freeNode(std::int32_t n)
{
	m_nodes[(size_t)n].next = m_freeNode;
	m_freeNode = n;
}

// 0x286D4E(add)
bool FireLogicSystem::addObjectNode(std::uint32_t id, int x, int y)
{
	Cell *c = cell(x, y);
	if (!c)
	{
		return false;
	}
	for (std::int32_t n = c->objects; n >= 0; n = m_nodes[(size_t)n].next)
	{
		if (m_nodes[(size_t)n].id == id)
		{
			return false;
		}
	}
	c->objects = newNode(id, -1, c->objects);
	return true;
}

// 0x286D4E(remove)
void FireLogicSystem::removeObjectNode(std::uint32_t id, int cellIndex)
{
	Cell &c = m_cells[(size_t)cellIndex];
	std::int32_t *link = &c.objects;
	while (*link >= 0 && m_nodes[(size_t)*link].id != id)
	{
		link = &m_nodes[(size_t)*link].next;
	}
	if (*link < 0)
	{
		return;
	}
	const std::int32_t n = *link;
	*link = m_nodes[(size_t)n].next;
	freeNode(n);
	if (c.objects < 0 && c.trees < 0)
	{
		// 0x286DFE: a deleted object is no longer found by its id
		const Object *obj = m_logic.findObjectByID(id);
		if (!obj || immobile(*obj))
		{
			resetCell(cellIndex / m_cols, cellIndex % m_cols);
		}
	}
}

// 0x2875F0 .. 0x28769C: an object that may move, small or with a bounding circle below 30, stands on the one cell of its position
bool FireLogicSystem::singleCell(const Object &obj, int &x, int &y) const
{
	if (immobile(obj))
	{
		return false;
	}
	const PathfindGeometry &g = m_logic.aiWorld()->adapterFor(const_cast<Object &>(obj)).getGeometry();
	if (!g.isSmall && !(g.boundingCircleRadius() < kSmallCircle))
	{
		return false;
	}
	x = cellOf(obj.getPosition()->x);
	y = cellOf(obj.getPosition()->y);
	return true;
}

// 0x287552
void FireLogicSystem::registerObject(const Object &obj, Registration &r)
{
	r.in = true;
	r.cells.clear();
	const Coord3D &pos = *obj.getPosition();
	if (pos.x == 0.0f && pos.y == 0.0f)
	{
		return; // not placed yet
	}
	const std::uint32_t id = obj.getID();
	int sx = 0, sy = 0;
	if (singleCell(obj, sx, sy))
	{
		if (addObjectNode(id, sx, sy))
		{
			r.cells.push_back((std::int32_t)index(sx, sy));
		}
		return;
	}
	const bool still = immobile(obj);
	const Limits *own = still ? &flammabilityOf(*obj.getTemplate()) : nullptr;
	const auto stand = [&](int x, int y) {
		if (addObjectNode(id, x, y))
		{
			r.cells.push_back((std::int32_t)index(x, y));
			if (own)
			{
				changeCellToTemplate(m_cells[index(x, y)], *own);
			}
		}
	};
	const float angle = obj.getOrientation();
	const float c = SimMath::cosDet(angle), s = SimMath::sinDet(angle);
	using SimMath::addf32;
	using SimMath::mulf32;
	using SimMath::subf32;
	for (const ObjectGeometry::Shape &shape : obj.geometryShapes())
	{
		if (!shape.active || shape.offsetZ > kShapeLift)
		{
			continue;
		}
		const float px = addf32(pos.x, subf32(mulf32(c, shape.offsetX), mulf32(s, shape.offsetY)));
		const float py = addf32(pos.y, addf32(mulf32(s, shape.offsetX), mulf32(c, shape.offsetY)));
		if (shape.type == ObjectGeometry::SHAPE_BOX)
		{
			const int nMajor = SimMath::ceilToInt(mulf32(shape.majorRadius, 0.4f)), nMinor = SimMath::ceilToInt(mulf32(shape.minorRadius, 0.4f));
			float rowX = subf32(subf32(px, mulf32(shape.majorRadius, c)), mulf32(shape.minorRadius, s));
			float rowY = subf32(addf32(py, mulf32(shape.minorRadius, c)), mulf32(shape.majorRadius, s));
			const float c5 = mulf32(c, 5.0f), s5 = mulf32(s, 5.0f);
			for (int i = 0; i < nMinor; ++i, rowX = addf32(rowX, s5), rowY = subf32(rowY, c5))
			{
				float x = rowX, y = rowY;
				for (int k = 0; k < nMajor; ++k, x = addf32(x, c5), y = addf32(y, s5))
				{
					stand(cellOfPoint(x), cellOfPoint(y));
				}
			}
			continue;
		}
		const float r1 = shape.majorRadius;
		const int x0 = cellOf(subf32(px, r1)) - 1, y0 = cellOf(subf32(py, r1)) - 1;
		const float reach = addf32(mulf32(r1, 0.1f), 0.4f);
		const float twice = addf32(mulf32(reach, 2.0f), 2.0f);
		const int x1 = SimMath::truncToInt32(addf32((float)x0, twice)), y1 = SimMath::truncToInt32(addf32((float)y0, twice));
		const float cx = mulf32(px, 0.1f), cy = mulf32(py, 0.1f), reach2 = mulf32(reach, reach);
		for (int y = y0; y < y1; ++y)
		{
			const float dy = subf32(addf32((float)y, 0.5f), cy);
			for (int x = x0; x < x1; ++x)
			{
				const float dx = subf32(addf32((float)x, 0.5f), cx);
				if (reach2 >= addf32(mulf32(dx, dx), mulf32(dy, dy)))
				{
					stand(x, y);
				}
			}
		}
	}
}

void FireLogicSystem::objectEntered(const Object &obj)
{
	if (!hasGrid() || !m_logic.aiWorld())
	{
		return;
	}
	const size_t id = (size_t)obj.getID();
	if (id >= m_registered.size())
	{
		m_registered.resize(id + 1 + id / 4);
	}
	Registration &r = m_registered[id];
	if (!r.in) // 0x287C21: count < 0
	{
		registerObject(obj, r);
	}
}

void FireLogicSystem::objectLeft(const Object &obj)
{
	const size_t id = (size_t)obj.getID();
	if (id >= m_registered.size() || !m_registered[id].in)
	{
		return; // 0x287C39: count >= 0
	}
	Registration &r = m_registered[id];
	r.in = false;
	std::vector<std::int32_t> cells;
	cells.swap(r.cells);
	for (std::int32_t c : cells)
	{
		removeObjectNode((std::uint32_t)id, c);
	}
}

void FireLogicSystem::objectMoved(const Object &obj, bool changed)
{
	const size_t id = (size_t)obj.getID();
	if (!changed || id >= m_registered.size() || !m_registered[id].in)
	{
		return;
	}
	// one that may move and stays on its one cell leaves and enters it without a trace (the cell is reset only behind an IMMOBILE or deleted object)
	const Registration &r = m_registered[id];
	int x = 0, y = 0;
	if (r.cells.size() == 1 && singleCell(obj, x, y) && cellAt(x, y) && (size_t)r.cells[0] == index(x, y))
	{
		return;
	}
	objectLeft(obj);
	objectEntered(obj);
}

int FireLogicSystem::registeredCells(const Object &obj) const
{
	const size_t id = (size_t)obj.getID();
	return id < m_registered.size() && m_registered[id].in ? (int)m_registered[id].cells.size() : -1;
}

// 0x286373
void FireLogicSystem::treeAdded(std::uint32_t treeId, int record, const Coord3D &position, const ThingTemplate &tmpl)
{
	Cell *c = cell(cellOf(position.x), cellOf(position.y));
	if (!c)
	{
		return;
	}
	c->trees = newNode(treeId, record, c->trees);
	changeCellToTemplate(*c, flammabilityOf(tmpl));
}

// 0x28641F
void FireLogicSystem::treeRemoved(std::uint32_t treeId, const Coord3D &position)
{
	const int x = cellOf(position.x), y = cellOf(position.y);
	Cell *c = cell(x, y);
	if (!c)
	{
		return;
	}
	std::int32_t *link = &c->trees;
	while (*link >= 0 && m_nodes[(size_t)*link].id != treeId)
	{
		link = &m_nodes[(size_t)*link].next;
	}
	if (*link < 0)
	{
		return;
	}
	const std::int32_t n = *link;
	*link = m_nodes[(size_t)n].next;
	freeNode(n);
	if (c->objects < 0 && c->trees < 0)
	{
		resetCell(x, y);
	}
}

// the midpoint circle the area functions share (0x2864E6, 0x2871A4, 0x2873DF): row(y, left, right)
template <class Row> void FireLogicSystem::circle(const Coord3D &pos, float radius, Row row)
{
	const int cx = cellOf(pos.x), cy = cellOf(pos.y);
	const int rad = SimMath::fistp32((double)SimMath::fstpDword(SimMath::ceilD(SimMath::pc24MulW((double)radius, (double)0.1f))));
	int y = rad, distance = 0, err = 2 - 2 * rad, left = cx, right = cx;
	for (;;)
	{
		if (err + y > 0)
		{
			if (y == 0 && rad == 1)
			{
				++distance;
				++right;
				--left;
			}
			row(cy + y, left, right);
			if (y == 0)
			{
				break;
			}
			row(cy - y, left, right);
			--y;
			err += 1 - 2 * y;
		}
		if (distance <= err)
		{
			continue;
		}
		++distance;
		++right;
		--left;
		err += 2 * distance + 1;
	}
}

// 0x285DC5
void FireLogicSystem::changeFuelRow(int left, int right, int y, int fuel, int maxBurnRate, int decay, int resistance, bool onlyBurning)
{
	if (y < 0 || y >= m_cols || right < 0 || left >= m_rows)
	{
		return;
	}
	left = std::max(left, 0);
	right = std::min(right, m_rows - 1);
	maxBurnRate = std::min(maxBurnRate, (int)kMaxRate);
	decay = std::min(decay, (int)kMaxDecay);
	resistance = std::max(resistance, 0);
	for (int x = left; x <= right; ++x)
	{
		Cell &c = m_cells[index(x, y)];
		if (underwater(x, y) || (onlyBurning && c.rate < 1))
		{
			continue;
		}
		const long long sum = (long long)c.fuel + fuel;
		c.fuel = (std::uint16_t)std::clamp(sum, 0ll, (long long)kMaxFuel);
		c.maxRate = (std::uint16_t)std::max((int)c.maxRate, maxBurnRate);
		c.decay = (std::uint16_t)std::max((int)c.decay, decay);
		c.resistance = (std::uint8_t)std::min((int)c.resistance, resistance);
		setState(c, STATE_NONE);
	}
}

void FireLogicSystem::changeFuelInArea(const Coord3D &pos, float radius, int fuel, int maxBurnRate, int decay, int resistance, bool onlyBurning)
{
	if (radius <= 0.0f || fuel == 0 || !hasGrid())
	{
		return;
	}
	circle(pos, radius, [&](int y, int left, int right) { changeFuelRow(left, right, y, fuel, maxBurnRate, decay, resistance, onlyBurning); });
}

// the cell's part of 0x286926 and 0x286AB4
void FireLogicSystem::changeRateCell(int x, int y, int amount, bool onlyBurning)
{
	Cell &c = m_cells[index(x, y)];
	if (onlyBurning && c.rate < 1)
	{
		return;
	}
	if (underwater(x, y))
	{
		setRate(c, 0);
		return;
	}
	if (amount > 0)
	{
		if (c.rate == 0)
		{
			c.ignited = true;
		}
		setRate(c, (unsigned)std::min((long long)c.rate + amount, 0xFFFFll));
	}
	else if (c.rate > 0)
	{
		const long long less = -(long long)amount;
		if ((long long)c.rate <= less)
		{
			if (!c.ignited)
			{
				m_points.erase({ x, y });
			}
			c.ignited = false;
			setRate(c, 0);
		}
		else
		{
			setRate(c, (unsigned)(c.rate - less));
		}
	}
}

void FireLogicSystem::changeBurnRateInArea(const Coord3D &pos, float radius, int amount, bool onlyBurning)
{
	if (radius <= 0.0f || amount == 0 || !hasGrid())
	{
		return;
	}
	circle(pos, radius, [&](int y, int left, int right) {
		if (y < 0 || y >= m_cols)
		{
			return;
		}
		for (int x = std::max(left, 0); x <= std::min(right, m_rows - 1); ++x)
		{
			changeRateCell(x, y, amount, onlyBurning);
		}
	});
}

void FireLogicSystem::changeBurnRateInArea(const Coord3D &pos, float radius, const Coord3D &dir, float threshold, int amount, bool onlyBurning)
{
	if (radius <= 0.0f || amount == 0 || !hasGrid())
	{
		return;
	}
	using SimMath::addf32;
	using SimMath::mulf32;
	using SimMath::subf32;
	circle(pos, radius, [&](int y, int left, int right) {
		if (y < 0 || y >= m_cols)
		{
			return;
		}
		left = std::max(left, 0);
		right = std::min(right, m_rows - 1);
		float dx = subf32(cellCentre(left), pos.x);
		const float dy = subf32(cellCentre(y), pos.y), dz = subf32(0.0f, pos.z);
		for (int x = left; x <= right; ++x, dx = addf32(dx, 10.0f))
		{
			const float dot = addf32(addf32(mulf32(dir.z, dz), mulf32(dir.y, dy)), mulf32(dir.x, dx));
			if (!(threshold > dot))
			{
				changeRateCell(x, y, amount, onlyBurning);
			}
		}
	});
}

void FireLogicSystem::changeBurnRateEverywhere(int amount)
{
	if (amount == 0)
	{
		return;
	}
	for (int x = 0; x < m_rows; ++x)
	{
		for (int y = 0; y < m_cols; ++y)
		{
			changeRateCell(x, y, amount, false);
		}
	}
}

// 0x287FAD
void FireLogicSystem::update()
{
	if (!hasGrid())
	{
		return;
	}
	const int slice = m_slice;
	m_slice = m_slice + 1 >= SLICES ? 0 : m_slice + 1;
	if (m_burning == 0 && m_regrowing == 0)
	{
		return; // PORT: nothing below changes a cell then
	}
	const int lo = slice * m_rows / SLICES, hi = (slice + 1) * m_rows / SLICES;
	const std::uint16_t weather = (std::uint16_t)m_logic.weather().burnDecay();
	const unsigned most = (unsigned)m_settings.maxCellsBurning;

	// (1) the burning
	for (int x = lo; x < hi; ++x)
	{
		for (int y = m_cols - 1; y >= 0; --y)
		{
			Cell &c = m_cells[index(x, y)];
			if (c.rate == 0)
			{
				continue;
			}
			if ((unsigned)c.rate <= (unsigned)c.decay + weather)
			{
				if (!c.ignited)
				{
					m_points.erase({ x, y });
				}
				c.ignited = false;
				setRate(c, 0);
				if (c.fuel > 0)
				{
					setState(c, STATE_BURNT);
				}
				continue;
			}
			if (c.ignited)
			{
				c.ignited = false;
				if (m_points.size() >= most)
				{
					setRate(c, 0);
					continue;
				}
				m_points.insert({ x, y });
			}
			setRate(c, (std::uint16_t)(c.rate - (std::uint16_t)(c.decay + weather)));
			std::uint16_t burn = c.rate;
			if (c.fuel <= c.rate)
			{
				burn = c.fuel;
				m_points.erase({ x, y });
				setRate(c, 0);
				setRegrows(c, true);
				if (c.fuel > 0)
				{
					setState(c, STATE_BURNT);
				}
				++m_burnt;
			}
			else
			{
				setState(c, STATE_BURNING);
			}
			c.fuel = (std::uint16_t)(c.fuel - burn);
			m_consumed += burn;
			for (std::int32_t n = c.trees; n >= 0; n = m_nodes[(size_t)n].next)
			{
				m_logic.trees().burnTree(m_nodes[(size_t)n].id, m_nodes[(size_t)n].record, burn); // 0x27F09F
			}
		}
	}

	// (2) the damage, every update for the whole burning set
	std::map<std::uint32_t, int> damage;
	for (const std::pair<int, int> &p : m_points)
	{
		const Cell &c = m_cells[index(p.first, p.second)];
		if (c.rate == 0)
		{
			continue;
		}
		for (std::int32_t n = c.objects; n >= 0; n = m_nodes[(size_t)n].next)
		{
			damage[m_nodes[(size_t)n].id] += c.rate;
		}
	}
	for (const auto &d : damage)
	{
		Object *obj = m_logic.findObjectByID(d.first);
		if (!obj || (m_logic.aiWorld() && m_logic.aiWorld()->adapterFor(*obj).isSignificantlyAboveTerrain()))
		{
			continue;
		}
		DamageInfo info;
		info.m_input.m_damageType = DAMAGE_LOGICAL_FIRE;
		info.m_input.m_deathType = DEATH_BURNED;
		info.m_input.m_amount = (float)d.second;
		obj->attemptDamage(info);
	}

	// (3) the spread: the new rates are given after the whole slice was looked at
	const int from = lo > 0 ? lo - 1 : lo, to = hi + 1 < m_rows ? hi - 1 : hi;
	std::vector<std::pair<Cell *, std::uint16_t>> spread;
	for (int x = from; x < to; ++x)
	{
		for (int y = 0; y < m_cols; ++y)
		{
			Cell &c = m_cells[index(x, y)];
			if (c.fuel == 0)
			{
				if (!c.regrows)
				{
					continue;
				}
				const int type = terrainType(x, y);
				const std::uint32_t limit = type != 0 ? m_settings.types[type].fuel : 0u;
				if (type != 0 && c.fuel < limit)
				{
					c.fuel = (std::uint16_t)(c.fuel + m_regrow);
					if (c.fuel >= limit)
					{
						c.fuel = (std::uint16_t)limit;
					}
				}
				if (type == 0 || c.fuel >= limit)
				{
					setRegrows(c, false);
				}
				continue;
			}
			int sum = 0;
			const int resistance = c.resistance;
			const auto take = [&](int nx, int ny) {
				const Cell *n = cellAt(nx, ny);
				if (n && (int)n->rate > resistance)
				{
					sum += (int)n->rate - resistance;
				}
			};
			take(x - 1, y);
			take(x + 1, y);
			take(x, y - 1);
			take(x, y + 1);
			if (sum <= 0)
			{
				continue;
			}
			if (c.rate == 0)
			{
				if (m_points.size() >= most)
				{
					continue;
				}
				c.ignited = false;
				m_points.insert({ x, y });
			}
			spread.emplace_back(&c, (std::uint16_t)std::min((unsigned)c.rate + (unsigned)sum, (unsigned)c.maxRate));
		}
	}
	for (const auto &s : spread)
	{
		setRate(*s.first, s.second);
	}
}

bool FireLogicSystem::isBurningAt(float worldX, float worldY) const
{
	return isBurning(cellOfPoint(worldX), cellOfPoint(worldY));
}

int FireLogicSystem::stateAt(int worldX, int worldY) const
{
	const Cell *c = cellAt(SimMath::fistp32(SimMath::floorD(SimMath::sseAddD((double)(worldX / 10), 0.5))),
	                       SimMath::fistp32(SimMath::floorD(SimMath::sseAddD((double)(worldY / 10), 0.5))));
	return c ? c->state : STATE_NONE;
}

void FireLogicSystem::crc(StateHasher &h) const
{
	h.addI32(m_slice);
	h.addU32(m_burnt);
	h.addU32(m_consumed);
	h.addI32(m_burning);
	h.addI32(m_regrowing);
	for (const std::pair<int, int> &p : m_points)
	{
		const Cell &c = m_cells[index(p.first, p.second)];
		h.addI32(p.first);
		h.addI32(p.second);
		h.addU32((std::uint32_t)c.fuel | (std::uint32_t)c.rate << 16);
		h.addU32((std::uint32_t)c.decay | (std::uint32_t)c.maxRate << 16);
		h.addU32((std::uint32_t)c.resistance | (std::uint32_t)c.state << 8 | (c.ignited ? 1u << 16 : 0u) | (c.regrows ? 1u << 17 : 0u));
	}
}

void FireLogicSystem::xfer(Xfer &x, Staged *staged)
{
	const bool loading = x.isLoading();
	if (loading && !staged)
	{
		throw XferException("fire logic: a load needs a staging grid");
	}
	XferVersion v{ 1, 1 };
	x.xferVersion(v);
	std::int32_t rows = loading ? 0 : m_rows, cols = loading ? 0 : m_cols, slice = loading ? 0 : m_slice;
	bool ever = loading ? false : m_everIgnited;
	std::uint32_t burnt = loading ? 0 : m_burnt, consumed = loading ? 0 : m_consumed;
	x.xferInt(&rows);
	x.xferInt(&cols);
	x.xferInt(&slice);
	x.xferBool(&ever);
	x.xferUnsignedInt(&burnt);
	x.xferUnsignedInt(&consumed);
	if (loading && (rows != m_rows || cols != m_cols))
	{
		throw XferException("fire logic: the snapshot's grid (" + std::to_string(rows) + " x " + std::to_string(cols) + ") is not this map's (" + std::to_string(m_rows) +
		                    " x " + std::to_string(m_cols) + ")");
	}
	if (loading && (slice < 0 || slice >= SLICES))
	{
		throw XferException("fire logic: slice " + std::to_string(slice));
	}
	const size_t total = m_cells.size();
	const auto same = [](const Cell &a, const Cell &b) {
		return a.fuel == b.fuel && a.rate == b.rate && a.decay == b.decay && a.maxRate == b.maxRate && a.resistance == b.resistance && a.state == b.state &&
		       a.ignited == b.ignited && a.regrows == b.regrows;
	};
	std::vector<Cell> cells;
	cells.reserve(loading ? total : 0);
	for (size_t i = 0; i < total;)
	{
		std::uint32_t run = 0;
		Cell c;
		if (!loading)
		{
			c = m_cells[i];
			while (i + run < total && same(m_cells[i + run], c))
			{
				++run;
			}
		}
		std::uint8_t flags = (std::uint8_t)((c.ignited ? 1 : 0) | (c.regrows ? 2 : 0));
		x.xferUnsignedInt(&run);
		x.xferUnsignedShort(&c.fuel);
		x.xferUnsignedShort(&c.rate);
		x.xferUnsignedShort(&c.decay);
		x.xferUnsignedShort(&c.maxRate);
		x.xferUnsignedByte(&c.resistance);
		x.xferUnsignedByte(&c.state);
		x.xferUnsignedByte(&flags);
		if (loading)
		{
			if (run == 0 || run > total - i || c.state > STATE_BURNT || c.decay > kMaxDecay || c.maxRate > kMaxRate || flags > 3)
			{
				throw XferException("fire logic: a run of " + std::to_string(run) + " cells at " + std::to_string(i) + " that this grid cannot hold");
			}
			c.ignited = (flags & 1) != 0;
			c.regrows = (flags & 2) != 0;
			cells.insert(cells.end(), run, c);
		}
		i += run;
	}
	std::uint32_t points = loading ? 0 : (std::uint32_t)m_points.size();
	x.xferUnsignedInt(&points);
	if (points > total)
	{
		throw XferException("fire logic: " + std::to_string(points) + " burning cells on a grid of " + std::to_string(total));
	}
	std::set<std::pair<int, int>> set;
	auto it = m_points.begin();
	for (std::uint32_t i = 0; i < points; ++i)
	{
		std::int32_t px = loading ? 0 : it->first, py = loading ? 0 : it->second;
		x.xferInt(&px);
		x.xferInt(&py);
		if (loading)
		{
			if (px < 0 || py < 0 || px >= rows || py >= cols || !set.insert({ px, py }).second)
			{
				throw XferException("fire logic: a burning cell " + std::to_string(px) + ", " + std::to_string(py));
			}
		}
		else
		{
			++it;
		}
	}
	// a tree that lost its lumber is no record any more but keeps its cell from being reset (only 0x28641F takes a node)
	std::vector<std::pair<std::int32_t, std::uint32_t>> stale;
	if (!loading)
	{
		const std::vector<TerrainTrees::Record> &trees = m_logic.trees().records();
		for (size_t i = 0; i < total; ++i)
		{
			for (std::int32_t n = m_cells[i].trees; n >= 0; n = m_nodes[(size_t)n].next)
			{
				const Node &node = m_nodes[(size_t)n];
				if (node.record < 0 || (size_t)node.record >= trees.size() || trees[(size_t)node.record].clientId != node.id)
				{
					stale.emplace_back((std::int32_t)i, node.id);
				}
			}
		}
	}
	std::uint32_t staleCount = (std::uint32_t)stale.size();
	x.xferUnsignedInt(&staleCount);
	x.checkLoadedCount(staleCount, 8, sizeof(stale[0]));
	stale.resize(staleCount);
	for (auto &s : stale)
	{
		x.xferInt(&s.first);
		x.xferUnsignedInt(&s.second);
		if (loading && (s.first < 0 || (size_t)s.first >= total))
		{
			throw XferException("fire logic: a tree on cell " + std::to_string(s.first));
		}
	}
	if (loading)
	{
		staged->stale = std::move(stale);
		staged->rows = rows;
		staged->cols = cols;
		staged->slice = slice;
		staged->everIgnited = ever;
		staged->burnt = burnt;
		staged->consumed = consumed;
		staged->cells = std::move(cells);
		staged->points = std::move(set);
	}
}

void FireLogicSystem::commit(Staged &&staged)
{
	rebuild(); // the loaded objects and trees on their cells
	if (staged.cells.size() != m_cells.size())
	{
		throw XferException("fire logic: the staged grid is not this map's");
	}
	for (const auto &s : staged.stale)
	{
		m_cells[(size_t)s.first].trees = newNode(s.second, -1, m_cells[(size_t)s.first].trees);
	}
	m_burning = m_regrowing = 0;
	for (size_t i = 0; i < m_cells.size(); ++i)
	{
		Cell c = staged.cells[i];
		c.objects = m_cells[i].objects;
		c.trees = m_cells[i].trees;
		m_cells[i] = c;
		m_burning += c.rate != 0 ? 1 : 0;
		m_regrowing += c.regrows ? 1 : 0;
	}
	m_points = std::move(staged.points);
	m_slice = staged.slice;
	m_everIgnited = staged.everIgnited;
	m_burnt = staged.burnt;
	m_consumed = staged.consumed;
	++m_revision;
}

void FireLogicSystem::rebuild()
{
	if (m_terrain && m_env)
	{
		const PathfindTerrain &terrain = *m_terrain;
		const INIMacroTable macros = m_env->macros;
		newMap(terrain, macros);
	}
}

std::string FireLogicSystem::stopLine()
{
	return "[S-7777] fire logic (OpenBFME's own): the burning ground's snapshot is run-length cells in the obfme:Weather trailer (retail: CHUNK_FireLogicSystem, every "
	       "cell), and the state hash holds the burning cells and the running totals, only once a cell was ignited; a snapshot from before it starts the grid anew";
}
