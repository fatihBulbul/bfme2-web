// OpenBFME. GPL-3.0. See GodotDeferredAssets.h.

#include "GodotDevice/GodotDeferredAssets.h"

#ifdef __EMSCRIPTEN__

#include "Common/ArchiveFileSystem.h"
#include "Common/AsciiString.h"
#include "Common/BfmeGame.h"
#include "GameClient/LiveGame.h"
#include "GameEngineDevice/W3DDevice/GameClient/HouseColor.h"
#include "GodotDevice/WebFileBridge.h"
#include "Libraries/WWVegas/WW3D2/assetmgr.h"
#include "Libraries/WWVegas/WW3D2/textureloader.h"

#include "GameEngineDevice/Win32Device/Common/ArchiveHandle.h"

#include <atomic>
#include <chrono>
#include <emscripten/emscripten.h>
#include <emscripten/proxying.h>
#include <emscripten/threading.h>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace
{
std::unordered_set<std::string> g_ready;           // paths found ready in this match
std::unordered_map<std::string, double> g_askAgain; // the others: not before this time (a call into the page each)
std::unordered_map<std::string, std::vector<std::string>> g_texturePaths;
HouseColorTable g_houseColors;
bool g_houseColorsLoaded = false;

bool fileReady(ArchiveFileSystem &fs, const std::string &path)
{
	const std::string key = AsciiStringUtil::lowered(path);
	if (g_ready.count(key) != 0)
	{
		return true;
	}
	const double now = emscripten_get_now();
	double &again = g_askAgain[key];
	if (now < again)
	{
		return false;
	}
	ArchivedFileInfo info;
	if (!fs.locateFile(path, info) || info.m_size == 0 || WebFileBridge::rangeReady(info.m_archiveFilename, info.m_offset, info.m_size))
	{
		g_askAgain.erase(key);
		g_ready.insert(key);
		return true;
	}
	again = now + 30.0;
	return false;
}

// The files the material factory reads for a texture name: the texture itself and its housecolor.ini texture.
bool textureReady(ArchiveFileSystem &fs, const std::string &name)
{
	const std::string key = AsciiStringUtil::lowered(name);
	auto it = g_texturePaths.find(key);
	if (it == g_texturePaths.end())
	{
		if (!g_houseColorsLoaded)
		{
			g_houseColorsLoaded = true;
			std::vector<std::uint8_t> bytes;
			std::string error;
			if (fs.readFile("data\\ini\\housecolor.ini", bytes, &error))
			{
				g_houseColors.Parse(std::string(bytes.begin(), bytes.end()), &error);
			}
		}
		std::vector<std::string> paths;
		const auto exists = [&](const std::string &p) { return fs.doesFileExist(p); };
		const TextureResolution res = Resolve_Packed_W3D_Texture(name, exists, isBfme1Data(fs));
		if (res.Found)
		{
			paths.push_back(res.Path);
		}
		if (const std::string *house = g_houseColors.Find(name))
		{
			const TextureResolution hres = Resolve_House_Texture(*house, exists, isBfme1Data(fs));
			if (hres.Found)
			{
				paths.push_back(hres.Path);
			}
		}
		it = g_texturePaths.emplace(key, std::move(paths)).first;
	}
	bool ready = true;
	for (const std::string &p : it->second)
	{
		ready = fileReady(fs, p) && ready;
	}
	return ready;
}

std::atomic<unsigned> g_mainFrames{ 0 };

struct ReadyRequest
{
	const std::string *path;
	unsigned offset;
	unsigned size;
	bool ready;
};

void askReady(void *arg)
{
	ReadyRequest &r = *static_cast<ReadyRequest *>(arg);
	r.ready = WebFileBridge::rangeReady(*r.path, r.offset, r.size);
}

// The logic thread, before a read. Gives up (the read then fetches the bytes itself, as before) when another thread waits for the logic or the main
// thread stops drawing: the page then hears of no finished download.
void waitForDownload(const std::string &path, std::uint64_t offset, size_t n)
{
	if (emscripten_is_main_runtime_thread() || n == 0)
	{
		return;
	}
	using Clock = std::chrono::steady_clock;
	const Clock::time_point start = Clock::now();
	Clock::time_point drawn = start;
	unsigned frames = g_mainFrames.load();
	for (;;)
	{
		ReadyRequest r{ &path, (unsigned)offset, (unsigned)n, true };
		if (LiveGame::someoneWaitsForLogic())
		{
			return;
		}
		if (!emscripten_proxy_sync(emscripten_proxy_get_system_queue(), emscripten_main_runtime_thread_id(), &askReady, &r) || r.ready)
		{
			return;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(4));
		const Clock::time_point now = Clock::now();
		if (g_mainFrames.load() != frames)
		{
			frames = g_mainFrames.load();
			drawn = now;
		}
		if (now - drawn > std::chrono::milliseconds(200) || now - start > std::chrono::seconds(20))
		{
			return;
		}
	}
}

const W3DAssetReadyHooks g_hooks{ &fileReady, &textureReady };
} // namespace

DeferredAssetsScope::DeferredAssetsScope() { W3DSetAssetReadyHooks(&g_hooks); }
DeferredAssetsScope::~DeferredAssetsScope() { W3DSetAssetReadyHooks(nullptr); }

void DeferredAssetsScope::mainFrameTick()
{
	if (g_mainFrames.fetch_add(1) == 0)
	{
		ArchiveHandle::setBeforeRead(&waitForDownload);
	}
}

void DeferredAssetsScope::reset()
{
	g_ready.clear();
	g_askAgain.clear();
	g_texturePaths.clear();
	g_houseColors = HouseColorTable();
	g_houseColorsLoaded = false;
}

#else

DeferredAssetsScope::DeferredAssetsScope() {}
DeferredAssetsScope::~DeferredAssetsScope() {}
void DeferredAssetsScope::mainFrameTick() {}
void DeferredAssetsScope::reset() {}

#endif
