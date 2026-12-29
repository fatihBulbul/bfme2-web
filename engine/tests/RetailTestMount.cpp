// OpenBFME unit tests. GPL-3.0.

#include "RetailTestMount.h"

#include "Common/RetailArchivePolicy.h"
#include "GameEngineDevice/Win32Device/Common/Win32BIGFileSystem.h"
#include "BigTestUtil.h"
#include "Common/ArchiveFile.h"

#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <fstream>

#ifndef OPENBFME_TEST_DATA_DIR
#define OPENBFME_TEST_DATA_DIR "tests/data"
#endif

namespace retailtest
{

namespace
{

std::string envOrEmpty(const char *name)
{
	const char *v = std::getenv(name);
	return v ? std::string(v) : std::string();
}

std::unique_ptr<Mount> build(const std::vector<std::pair<std::string, std::string>> &installsWanted)
{
	std::unique_ptr<Mount> m = std::make_unique<Mount>();
	std::vector<RetailInstall> installs;
	for (const auto &want : installsWanted)
	{
		RetailInstall inst;
		inst.label = want.first;
		inst.root = want.second;
		std::string policyId = (want.first == "rotwk") ? "rotwk-201" : "bfme2-106";
		if (!RetailArchivePolicy::loadBuiltin(policyId, inst.policy, &m->error))
		{
			return m;
		}
		installs.push_back(inst);
	}
	m->fs = std::make_unique<Win32BIGFileSystem>();
	RetailMountOptions options; // md5 verification is the smoke test's job; the size/name policy still runs
	RetailMountReport report = MountRetailArchives(*m->fs, installs, options);
	if (!report.ok)
	{
		for (const std::string &e : report.errors)
		{
			m->error += e + "\n";
		}
		m->fs.reset();
		return m;
	}
	for (const MountedArchive &a : report.mounted)
	{
		m->archives.push_back(a.install + ":" + a.canonicalPath);
	}
	m->identityArchives = report.mounted;
	return m;
}

} // namespace

bool bfme2Only()
{
	const char *v = std::getenv("OPENBFME_TESTS_BFME2");
	return v && *v;
}

const char *peerFourPlayerMap()
{
	return bfme2Only() ? "maps/map mp tournament udun/map mp tournament udun.map" : "maps/map mp fall back 4p/map mp fall back 4p.map";
}

// Most retail tests play on "map mp fall back 4p", which only RotWK has. Under OPENBFME_TESTS_BFME2 BFME2 1.06's own four player map Tournament Udun
// answers to that name (its files and its map cache record), so the tests that only need a map run; one that pins Fall Back's positions still fails.
static void addFallBackStandIn(Mount &m)
{
	if (!m.fs)
	{
		return;
	}
	const std::string from = "map mp tournament udun", to = "map mp fall back 4p";
	const std::string fromKey = "maps_5Cmap_20mp_20tournament_20udun_5Cmap_20mp_20tournament_20udun_2Emap", toKey = "maps_5Cmap_20mp_20fall_20back_204p_5Cmap_20mp_20fall_20back_204p_2Emap";
	std::vector<std::pair<std::string, std::string>> files;
	std::string error;
	for (const char *tail : { ".map", "_art.tga", "_pic.tga", "/map.ini", "/map.str" })
	{
		const bool own = tail[0] == '/';
		std::vector<unsigned char> bytes;
		if (m.fs->readFile("maps\\" + from + "\\" + (own ? std::string(tail + 1) : from + tail), bytes, &error))
		{
			files.push_back({ "maps\\" + to + "\\" + (own ? std::string(tail + 1) : to + tail), std::string(bytes.begin(), bytes.end()) });
		}
	}
	std::vector<unsigned char> cache;
	if (files.empty() || !m.fs->readFile("maps\\mapcache.ini", cache, &error))
	{
		m.error += "OPENBFME_TESTS_BFME2: no stand-in map: " + error + "\n";
		return;
	}
	std::string text(cache.begin(), cache.end());
	const std::size_t at = text.find(fromKey), end = at == std::string::npos ? at : text.find("\nEND", at);
	if (end == std::string::npos)
	{
		m.error += "OPENBFME_TESTS_BFME2: the map cache has no " + from + "\n";
		return;
	}
	text += "\r\nMapCache " + toKey + text.substr(at + fromKey.size(), end - at - fromKey.size()) + "\nEND\r\n";
	files.push_back({ "maps\\mapcache.ini", text });
	auto archive = m.fs->openArchiveFromMemory("stand-in-map", std::make_shared<const std::vector<std::uint8_t>>(bigtest::makeBig("BIGF", files)), &error);
	if (!archive)
	{
		m.error += "OPENBFME_TESTS_BFME2: " + error + "\n";
		return;
	}
	m.fs->mountArchive(std::move(archive), "stand-in-map", true);
}

static std::unique_ptr<Mount> bfme2TestMount()
{
	std::unique_ptr<Mount> m = build({ { "bfme2", envOrEmpty("BFME2_INSTALL") } });
	addFallBackStandIn(*m);
	return m;
}

Mount *pureMount()
{
	if (bfme2Only())
	{
		static std::unique_ptr<Mount> only = bfme2TestMount();
		return only.get();
	}
	static std::unique_ptr<Mount> mount;
	static bool tried = false;
	std::string rotwk = envOrEmpty("ROTWK_INSTALL");
	std::string bfme2 = envOrEmpty("BFME2_INSTALL");
	if (rotwk.empty() || bfme2.empty())
	{
		return nullptr;
	}
	if (!tried)
	{
		tried = true;
		mount = build({ { "rotwk", rotwk }, { "bfme2", bfme2 } });
	}
	return mount.get();
}

std::unique_ptr<Mount> freshPureMount()
{
	if (bfme2Only())
	{
		return bfme2TestMount();
	}
	std::string rotwk = envOrEmpty("ROTWK_INSTALL");
	std::string bfme2 = envOrEmpty("BFME2_INSTALL");
	if (rotwk.empty() || bfme2.empty())
	{
		return nullptr;
	}
	return build({ { "rotwk", rotwk }, { "bfme2", bfme2 } });
}

Mount *bfme2Mount()
{
	static std::unique_ptr<Mount> mount;
	static bool tried = false;
	std::string bfme2 = envOrEmpty("BFME2_INSTALL");
	if (bfme2.empty())
	{
		return nullptr;
	}
	if (!tried)
	{
		tried = true;
		mount = build({ { "bfme2", bfme2 } });
	}
	return mount.get();
}

std::string bfme2Install()
{
	return envOrEmpty("BFME2_INSTALL");
}

std::string dataDir()
{
	return OPENBFME_TEST_DATA_DIR;
}

bool readLocalFile(const std::string &path, std::vector<unsigned char> &out, std::string *error)
{
	std::ifstream in(path, std::ios::binary);
	if (!in)
	{
		if (error)
		{
			*error = "cannot open " + path;
		}
		return false;
	}
	out.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
	return true;
}

std::string installLanguage()
{
	const std::string rotwk = envOrEmpty("ROTWK_INSTALL");
	return rotwk.empty() ? std::string() : DetectRetailLanguageOfInstall(rotwk);
}

bool skipUnlessEnglish(const char *what)
{
	std::string language = installLanguage();
	const std::string rotwk = envOrEmpty("ROTWK_INSTALL");
	const std::string voice = rotwk.empty() ? std::string() : DetectRetailVoiceLanguageOfInstall(rotwk);
	if (language == "English" && (voice.empty() || voice == "English"))
	{
		return false;
	}
	if (!voice.empty() && voice != language)
	{
		language += " with " + voice + " voices";
	}
	std::printf("SKIP: %s is pinned to the English retail data; the install is %s: not run\n", what, language.empty() ? "of no known language" : language.c_str());
	std::fflush(stdout);
	return true;
}

void printSkip(const char *testName)
{
	// lane CONTRIB-1 (GitHub #23): the binary-fact tests need RW_GAME_DAT (the RotWK game.dat) and name it in their test name; the install
	// variables were named for them too, which read as wrong when both installs were set
	if (std::strstr(testName, "RW_GAME_DAT") != nullptr)
	{
		std::printf("SKIP: %s: needs the variables it names (RW_GAME_DAT = the path of RotWK's game.dat); not run\n", testName);
	}
	else
	{
		std::printf("SKIP: %s needs ROTWK_INSTALL and BFME2_INSTALL (retail files); not run\n", testName);
	}
	std::fflush(stdout);
}

} // namespace retailtest
