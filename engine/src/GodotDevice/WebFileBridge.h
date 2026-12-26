// OpenBFME. GPL-3.0.
//
// Platform/Port layer (WebAssembly): bridges the browser's BFME2WebFS (File System Access API /
// webkitdirectory / HTTP Range dev server backed by a dedicated I/O Web Worker + SharedArrayBuffer)
// into Emscripten's POSIX virtual filesystem at /bfme2, without modifying the Godot Web export template.
#pragma once

#include <string>

#ifdef __EMSCRIPTEN__
#include <emscripten/emscripten.h>
#endif

namespace WebFileBridge
{

inline constexpr const char *kWebMountPoint = "/bfme2";

// Ensures Emscripten's FS + ERRNO_CODES are handed to window.BFME2WebFS and mounts /bfme2 if the
// browser has a selected folder or HTTP Range dev manifest ready. Returns true if /bfme2 is mounted.
inline bool ensureMounted()
{
#ifdef __EMSCRIPTEN__
	return emscripten_run_script_int(
		"(function(){"
		"if (typeof window === 'undefined') return 0;"
		"if (!window.__bfme2Emscripten) { window.__bfme2Emscripten = { FS: FS, ERRNO_CODES: ERRNO_CODES, Module: Module }; }"
		"if (window.BFME2WebFS && typeof window.BFME2WebFS.ensureMounted === 'function') {"
		"  return window.BFME2WebFS.ensureMounted(FS, ERRNO_CODES) ? 1 : 0;"
		"}"
		"return 0;"
		"})()"
	) != 0;
#else
	return false;
#endif
}

// Flushes Emscripten's /userfs IDBFS to IndexedDB (so user://retail-md5-cache.tsv written by C++
// std::ofstream persists immediately across browser reloads).
inline void syncUserFs()
{
#ifdef __EMSCRIPTEN__
	emscripten_run_script(
		"(function(){"
		"try {"
		"  if (typeof FS !== 'undefined' && typeof FS.syncfs === 'function') {"
		"    FS.syncfs(false, function(err) { if (err) console.warn('BFME2WebFS syncfs:', err); });"
		"  }"
		"} catch (e) { console.warn('BFME2WebFS syncfs error:', e); }"
		"})()"
	);
#endif
}

// Returns true when BFME2WebFS is still streaming large playable .big archives over remote HTTP
// (e.g. Incognito/InPrivate mode or Instant Play before background OPFS completion). Used solely
// to skip optional speculative client mesh/particle prewarms during synchronous map load so the
// browser main thread never blocks past Chromium's 15s "Page Unresponsive" watchdog.
inline bool isRemoteStreaming()
{
#ifdef __EMSCRIPTEN__
	return emscripten_run_script_int(
		"(function(){"
		"if (typeof window === 'undefined') return 0;"
		"if (window.BFME2WebFS && typeof window.BFME2WebFS.isSparseStreaming === 'function') {"
		"  return window.BFME2WebFS.isSparseStreaming() ? 1 : 0;"
		"}"
		"return 0;"
		"})()"
	) != 0;
#else
	return false;
#endif
}

// True when these bytes of a mounted archive can be read without a network request. When false the browser starts to download them in
// its I/O worker, so the caller can ask again in a later frame instead of blocking the main thread for the whole transfer.
inline bool rangeReady(const std::string &archivePath, unsigned offset, unsigned size, bool request = true)
{
#ifdef __EMSCRIPTEN__
	std::string path;
	for (const char c : archivePath)
	{
		if (c == '\\') path += '/';
		else if (c != '"' && (unsigned char)c >= 0x20) path += c;
	}
	const std::string js = "(function(){var w=typeof window==='undefined'?null:window.BFME2WebFS;"
		"return (w&&w.rangeReady&&!w.rangeReady(\"" + path + "\"," + std::to_string(offset) + "," + std::to_string(size) + (request ? ",true" : ",false") + "))?0:1;})()";
	return emscripten_run_script_int(js.c_str()) != 0;
#else
	(void)archivePath;
	(void)offset;
	(void)size;
	(void)request;
	return true;
#endif
}

} // namespace WebFileBridge
