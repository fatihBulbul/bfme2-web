// The value every scalar and string field of a module has when its ini block leaves it out: tests/data/module_defaults_106.tsv holds what the BFME2 1.06
// module data constructors were seen to leave in them (each constructor run on its own in an emulator, then read at the offsets of its field table).
// A row's value is the field's bytes in hex (bool / b 1, s 2, i / u / f 4, c2 8, c3 12 bytes, little endian), or the quoted text of a string field.
// Not in the table: classes that are only parsed as raw blocks, fields the constructor leaves uninitialised, and fields whose types are not plain values
// (object filters, names resolved to other objects, bit masks).
#include "doctest.h"

#include "GameEngineDevice/W3DDevice/GameClient/Drawable/Draw/W3DDrawModules.h"
#include "GameClient/MapHordeSpawn.h"
#include "GameLogic/Module/LogicModules.h"
#include "ObjectTestUtil.h"
#include "RetailTestMount.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>
#include <map>
#include <string>

namespace
{
struct DefaultsWorld : objtest::World
{
	DefaultsWorld()
	{
		W3DDrawModules::registerTypedDrawModuleData(modules);
		MapHordeSpawn::bindHordeContainData(modules);
		LogicModules::registerAll(modules);
	}
};

std::string lower(std::string s)
{
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return s;
}

int sizeOfKind(const std::string &kind)
{
	static const std::map<std::string, int> sizes = { { "bool", 1 }, { "b", 1 }, { "s", 2 }, { "i", 4 }, { "u", 4 }, { "f", 4 }, { "c2", 8 }, { "c3", 12 } };
	const auto it = sizes.find(kind);
	return it == sizes.end() ? 0 : it->second;
}

std::string valueOf(const char *at, const std::string &kind)
{
	if (kind == "str")
	{
		return '"' + *reinterpret_cast<const std::string *>(at) + '"';
	}
	static const char hex[] = "0123456789abcdef";
	std::string out;
	for (int i = 0; i < sizeOfKind(kind); ++i)
	{
		out += hex[(at[i] >> 4) & 15];
		out += hex[at[i] & 15];
	}
	return out;
}
}

TEST_CASE("module defaults: a field its ini block leaves out has the value the 1.06 module data constructor gives it")
{
	DefaultsWorld w;
	std::map<std::string, std::map<std::string, std::pair<std::string, std::string>>> rows; // class -> field -> (kind, value)
	std::ifstream in(retailtest::dataDir() + "/module_defaults_106.tsv", std::ios::binary);
	REQUIRE(in);
	for (std::string line; std::getline(in, line);)
	{
		if (line.empty() || line[0] == '#')
		{
			continue;
		}
		const size_t a = line.find('\t'), b = line.find('\t', a + 1), c = line.find('\t', b + 1);
		REQUIRE(c != std::string::npos);
		rows[line.substr(0, a)][lower(line.substr(a + 1, b - a - 1))] = { line.substr(b + 1, c - b - 1), line.substr(c + 1) };
	}
	int compared = 0;
	for (const RwClass &cls : RwBinaryData::embedded().classes)
	{
		const auto want = rows.find(cls.name);
		if (want == rows.end())
		{
			continue;
		}
		const ModuleFactory::ModuleTemplate *mt = w.modules.findModuleTemplate(cls.name, static_cast<ModuleType>(cls.type));
		REQUIRE(mt);
		REQUIRE_MESSAGE(mt->buildFieldParse, cls.name);
		const std::shared_ptr<ModuleData> data = mt->newModuleData(nullptr);
		const char *base = static_cast<const char *>(dynamic_cast<const void *>(data.get()));
		MultiIniFieldParse tables;
		mt->buildFieldParse(tables);
		std::map<std::string, const char *> fields; // the first table that has a name wins, as in MultiIniFieldParse's lookup
		for (int i = 0; i < tables.getCount(); ++i)
		{
			for (const FieldParse *f = tables.getNthFieldParse(i); f->token; ++f)
			{
				fields.emplace(lower(f->token), base + tables.getNthExtraOffset(i) + f->offset);
			}
		}
		for (const auto &row : want->second)
		{
			const auto field = fields.find(row.first);
			REQUIRE_MESSAGE(field != fields.end(), cls.name << "." << row.first);
			CHECK_MESSAGE(valueOf(field->second, row.second.first) == row.second.second, cls.name << "." << row.first);
			++compared;
		}
	}
	CHECK(compared == 3276);
}
