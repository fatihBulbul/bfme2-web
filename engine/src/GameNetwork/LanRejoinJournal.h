// OpenBFME / BFME2-Web (Platform/Port layer: WebRTC LAN live rejoin journal). GPL-3.0.
//
// Compact in-memory & serializable command journal for LAN/WebRTC matches so a browser that reloads
// (Cmd+R / tab refresh) can catch up deterministically from frame 0 to the live edge using the
// existing CommandLogCatchUp + Network::beginLive machinery (GameNetwork/Rejoin.h), either from a
// live WebRTC peer or (in a 1-human + AI LAN game) from its own locally persisted journal.
//
// Not simulation code: records already-committed lockstep batches and reconstructs RelayLog::Assembled
// for CommandLogCatchUp; never writes simulation state.

#pragma once

#include "GameNetwork/Network.h"
#include "GameNetwork/RelayLog.h"

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

class LanRejoinJournal
{
public:
	// Record one committed lockstep batch (called from LockstepDriver::acquire on the protocol owner).
	void recordBatch(UnsignedInt frame, const CommandList &commands);

	// Record one verified CRC frame hash (called from LockstepDriver::completed when c.breakdown is true).
	void recordCrc(UnsignedInt frame, std::uint32_t hash);

	// Seed journal from a previously decoded RelayLog::Assembled up to `maxFrame` (inclusive) so a
	// rejoined peer keeps only frames it has executed and continues appending cleanly from live lockstep.
	void seedFromAssembled(const RelayLog::Assembled &a, UnsignedInt maxFrame);

	bool anyComplete() const { return m_anyComplete; }
	UnsignedInt lastCompleteFrame() const { return m_lastCompleteFrame; }

	// Encode full journal + live Network membership / runAhead / tail slot frames into compact binary.
	bool encode(const Network &network, std::vector<std::uint8_t> &out, std::string *error = nullptr) const;

	// Decode binary journal directly into RelayLog::Assembled for CommandLogCatchUp & Network::beginLive.
	static bool decode(const std::vector<std::uint8_t> &bytes, RelayLog::Assembled &out, std::string *error = nullptr);

private:
	bool m_anyComplete = false;
	UnsignedInt m_lastCompleteFrame = 0;
	std::map<UnsignedInt, std::vector<GameMessage>> m_frames; ///< only frames with >= 1 command
	std::map<UnsignedInt, std::uint32_t> m_hashes;
	std::map<UnsignedInt, int> m_seededRunAheadChanges;
};
