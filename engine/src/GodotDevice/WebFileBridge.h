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

} // namespace WebFileBridge
