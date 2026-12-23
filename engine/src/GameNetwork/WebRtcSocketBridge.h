// OpenBFME. GPL-3.0.
//
// Platform/Port layer (WebAssembly, Faz 4): the browser has no UDP/Winsock. The LAN lobby (LANAPI: the lobby ports 8086 .. 8093 and the
// IPv4 broadcast of BFME2 v1.06's LANAPI::init / LANAPI::sendMessage) and the lockstep Transport keep speaking datagrams; under them, the
// UDP class of Transport.h is backed in a browser build by window.BFME2Net (bfme2-web/godot/web/shell.html): a "virtual LAN" of the players
// in one room, one WebRTC DataChannel per peer (unordered, no retransmits: datagram semantics; reliability stays Transport's own, as on UDP).
// Every player of the room has a virtual IPv4 address (10.77.0.N, N its room index); 255.255.255.255 goes to every peer and to this page's own
// sockets, 127.0.0.1 and the own address to this page's own sockets. No game rule, timing or message changes: only the bytes' carrier.
//
// The calls go through emscripten_run_script_int (the GDExtension is a SIDE_MODULE; the eval runs in the main module's scope, as
// GodotDevice/WebFileBridge.h does): the transport is serviced on the protocol owner, the browser's main thread (LiveGame::advanceWithDriver),
// where RTCPeerConnection lives. Called from any other thread, BFME2Net refuses (-3) instead of touching a worker's empty global scope.
#pragma once

#ifdef __EMSCRIPTEN__

#include <cstdint>
#include <cstdio>
#include <emscripten/emscripten.h>

namespace WebRtcSocketBridge
{

// installs the heap accessor BFME2Net reads and writes the datagrams through (once); false: the shell has no BFME2Net
inline bool ready()
{
	static int state = 0; // 0 unknown, 1 ready, -1 missing
	if (state == 0)
	{
		state = emscripten_run_script_int(
					"(function(){"
					"if (typeof window === 'undefined' || !window.BFME2Net) return 0;"
					"window.BFME2Net.installHeap(function(){"
					"  if (typeof wasmMemory !== 'undefined' && HEAPU8.buffer !== wasmMemory.buffer && typeof updateMemoryViews === 'function') updateMemoryViews();"
					"  return HEAPU8;"
					"});"
					"return 1;"
					"})()") == 1
			? 1
			: -1;
	}
	return state == 1;
}

// the socket id (>= 1); -1 the port is taken (as a failed bind), -2 no bridge
inline int bind(std::uint16_t port)
{
	if (!ready())
	{
		return -2;
	}
	char script[96];
	std::snprintf(script, sizeof script, "window.BFME2Net.bind(%u)", (unsigned)port);
	return emscripten_run_script_int(script);
}

inline void close(int id)
{
	if (!ready())
	{
		return;
	}
	char script[96];
	std::snprintf(script, sizeof script, "window.BFME2Net.close(%d)", id);
	emscripten_run_script(script);
}

inline std::uint16_t port(int id)
{
	if (!ready())
	{
		return 0;
	}
	char script[96];
	std::snprintf(script, sizeof script, "window.BFME2Net.port(%d)", id);
	return (std::uint16_t)emscripten_run_script_int(script);
}

// this player's virtual IPv4 address in the room (host order), 0 outside a room
inline std::uint32_t localIp()
{
	if (!ready())
	{
		return 0;
	}
	return (std::uint32_t)emscripten_run_script_int("window.BFME2Net.localIp()|0");
}

inline bool sendTo(int id, std::uint32_t ip, std::uint16_t toPort, const std::uint8_t *data, size_t size)
{
	if (!ready())
	{
		return false;
	}
	char script[160];
	std::snprintf(script, sizeof script, "window.BFME2Net.send(%d,%u,%u,%lu,%lu)", id, (unsigned)ip, (unsigned)toPort, (unsigned long)(std::uintptr_t)data,
		(unsigned long)size);
	return emscripten_run_script_int(script) == 1;
}

// one waiting datagram into data[0 .. capacity): its length, -1 none; meta[0] = the sender's IPv4 (host order), meta[1] = its port
inline int receive(int id, std::uint8_t *data, size_t capacity, std::uint32_t *meta)
{
	if (!ready())
	{
		return -1;
	}
	char script[160];
	std::snprintf(script, sizeof script, "window.BFME2Net.recv(%d,%lu,%lu,%lu)", id, (unsigned long)(std::uintptr_t)data, (unsigned long)capacity,
		(unsigned long)(std::uintptr_t)meta);
	return emscripten_run_script_int(script);
}

} // namespace WebRtcSocketBridge

#endif
