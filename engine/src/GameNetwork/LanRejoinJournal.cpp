// OpenBFME / BFME2-Web. GPL-3.0.
// See GameNetwork/LanRejoinJournal.h.

#include "GameNetwork/LanRejoinJournal.h"

#include "GameNetwork/NetPacket.h"

#include <algorithm>
#include <cstring>

namespace
{
constexpr std::uint32_t kMagic = 0x4A524C42u; // "BLRJ"
constexpr std::uint8_t kVersion = 1;
constexpr UnsignedInt kTailFrames = 64;
} // namespace

void LanRejoinJournal::recordBatch(UnsignedInt frame, const CommandList &commands)
{
	if (!m_anyComplete || frame > m_lastCompleteFrame)
	{
		m_anyComplete = true;
		m_lastCompleteFrame = frame;
	}
	if (!commands.messages().empty())
	{
		m_frames[frame] = commands.messages();
	}
}

void LanRejoinJournal::recordCrc(UnsignedInt frame, std::uint32_t hash)
{
	m_hashes[frame] = hash;
}

void LanRejoinJournal::seedFromAssembled(const RelayLog::Assembled &a, UnsignedInt maxFrame)
{
	m_anyComplete = a.anyComplete;
	m_lastCompleteFrame = a.anyComplete ? std::min(a.lastCompleteFrame, maxFrame) : 0;
	m_frames.clear();
	for (const auto &kv : a.frames)
	{
		if (kv.first <= maxFrame && !kv.second.messages().empty())
		{
			m_frames[kv.first] = kv.second.messages();
		}
	}
	m_hashes.clear();
	for (const auto &kv : a.hashes)
	{
		if (kv.first <= maxFrame + 1)
		{
			m_hashes[kv.first] = kv.second;
		}
	}
	m_seededRunAheadChanges.clear();
	for (const auto &kv : a.runAheadChanges)
	{
		if (kv.first <= maxFrame)
		{
			m_seededRunAheadChanges[kv.first] = kv.second;
		}
	}
}

bool LanRejoinJournal::encode(const Network &network, std::vector<std::uint8_t> &out, std::string *error) const
{
	NetByteWriter w;
	w.u32(kMagic);
	w.u8(kVersion);
	w.u8(m_anyComplete ? 1 : 0);
	w.u32(m_lastCompleteFrame);

	// 1. Committed frame batches (only non-empty frames)
	w.u32((std::uint32_t)m_frames.size());
	for (const auto &kv : m_frames)
	{
		w.u32(kv.first);
		w.u32((std::uint32_t)kv.second.size());
		for (const GameMessage &m : kv.second)
		{
			if (!NetPacket::writeGameMessage(w, m, error, network.config().messages))
			{
				return false;
			}
		}
	}

	// 2. CRC hashes
	w.u32((std::uint32_t)m_hashes.size());
	for (const auto &kv : m_hashes)
	{
		w.u32(kv.first);
		w.u32(kv.second);
	}

	// 3. Run-ahead changes (seeded + live)
	std::map<UnsignedInt, int> ra = m_seededRunAheadChanges;
	for (const auto &kv : network.allRunAheadChanges())
	{
		ra[kv.first] = kv.second;
	}
	w.u32((std::uint32_t)ra.size());
	for (const auto &kv : ra)
	{
		w.u32(kv.first);
		w.i32(kv.second);
	}

	// 4. Membership history (DROP / LEAVE / REJOIN / DESTROY)
	const std::vector<Network::MembershipEvent> &mem = network.membershipHistory();
	w.u32((std::uint32_t)mem.size());
	for (const Network::MembershipEvent &e : mem)
	{
		w.u8((std::uint8_t)e.kind);
		w.i32(e.slot);
		w.u32(e.frame);
		w.i32(e.generation);
	}

	// 5. Per-slot incarnations, joinFrame, leaveFrame
	w.u8((std::uint8_t)MAX_SLOTS);
	for (int s = 0; s < MAX_SLOTS; ++s)
	{
		const int gen = network.slotSeenGeneration(s);
		w.i32(gen > 0 ? gen : 1);
		w.u32(network.slotJoinFrame(s));
		w.u32(network.slotLeaveFrame(s));
	}

	// 6. Tail per-slot frames (for fillFromLog after switch to live lockstep)
	const UnsignedInt minTail = m_lastCompleteFrame > kTailFrames ? (m_lastCompleteFrame - kTailFrames) : 0;
	std::array<std::map<UnsignedInt, Network::TailSlotFrame>, MAX_SLOTS> tail;
	network.exportTailSlotFrames(minTail, tail);
	std::uint32_t tailSlotCount = 0;
	for (int s = 0; s < MAX_SLOTS; ++s)
	{
		if (!tail[(size_t)s].empty())
		{
			++tailSlotCount;
		}
	}
	w.u32(tailSlotCount);
	for (int s = 0; s < MAX_SLOTS; ++s)
	{
		if (tail[(size_t)s].empty())
		{
			continue;
		}
		w.u8((std::uint8_t)s);
		w.u32((std::uint32_t)tail[(size_t)s].size());
		for (const auto &fkv : tail[(size_t)s])
		{
			const Network::TailSlotFrame &sf = fkv.second;
			w.u32(fkv.first);
			w.i32(sf.runAheadChange);
			w.u16((std::uint16_t)sf.rejoins.size());
			for (int t : sf.rejoins)
			{
				w.u8((std::uint8_t)t);
			}
			w.u32((std::uint32_t)sf.commands.size());
			for (const std::shared_ptr<GameMessage> &gm : sf.commands)
			{
				if (!gm || !NetPacket::writeGameMessage(w, *gm, error, network.config().messages))
				{
					return false;
				}
			}
		}
	}

	out = w.take();
	return true;
}

bool LanRejoinJournal::decode(const std::vector<std::uint8_t> &bytes, RelayLog::Assembled &out, std::string *error)
{
	out = RelayLog::Assembled();
	out.leaveFrame.fill(0xFFFFFFFFu);
	out.joinFrame.fill(0xFFFFFFFFu);
	out.incarnations.fill(1);

	NetByteReader r(bytes);
	if (r.u32() != kMagic)
	{
		if (error) *error = "invalid LAN rejoin journal magic";
		return false;
	}
	const std::uint8_t ver = r.u8();
	if (ver != kVersion)
	{
		if (error) *error = "unsupported LAN rejoin journal version " + std::to_string(ver);
		return false;
	}
	out.anyComplete = r.flag();
	out.lastCompleteFrame = r.u32();

	// 1. Committed frames
	const std::uint32_t frameCount = r.u32();
	for (std::uint32_t i = 0; i < frameCount; ++i)
	{
		const UnsignedInt f = r.u32();
		const std::uint32_t msgCount = r.u32();
		if (r.failed())
		{
			if (error) *error = "truncated frame header in LAN rejoin journal";
			return false;
		}
		CommandList &cl = out.frames[f];
		for (std::uint32_t j = 0; j < msgCount; ++j)
		{
			std::unique_ptr<GameMessage> m = NetPacket::readGameMessage(r, error);
			if (!m)
			{
				return false;
			}
			cl.append(*m);
		}
	}

	// 2. CRC hashes
	const std::uint32_t hashCount = r.u32();
	for (std::uint32_t i = 0; i < hashCount; ++i)
	{
		const UnsignedInt f = r.u32();
		const std::uint32_t h = r.u32();
		if (r.failed())
		{
			if (error) *error = "truncated CRC table in LAN rejoin journal";
			return false;
		}
		out.hashes[f] = h;
		++out.crcFrames;
	}

	// 3. Run-ahead changes
	const std::uint32_t raCount = r.u32();
	for (std::uint32_t i = 0; i < raCount; ++i)
	{
		const UnsignedInt f = r.u32();
		const int ra = r.i32();
		if (r.failed())
		{
			if (error) *error = "truncated run-ahead table in LAN rejoin journal";
			return false;
		}
		out.runAheadChanges[f] = ra;
	}

	// 4. Membership events
	const std::uint32_t memCount = r.u32();
	out.membership.reserve(memCount);
	for (std::uint32_t i = 0; i < memCount; ++i)
	{
		const std::uint8_t kind = r.u8();
		const int slot = r.i32();
		const UnsignedInt frame = r.u32();
		const int gen = r.i32();
		if (r.failed() || kind > (std::uint8_t)Network::MembershipEvent::DESTROY)
		{
			if (error) *error = "malformed membership event in LAN rejoin journal";
			return false;
		}
		out.membership.push_back({ (Network::MembershipEvent::Kind)kind, slot, frame, gen });
	}

	// 5. Per-slot incarnations, joinFrame, leaveFrame
	const std::uint8_t slotCount = r.u8();
	for (std::uint8_t s = 0; s < slotCount; ++s)
	{
		const int inc = r.i32();
		const UnsignedInt jf = r.u32();
		const UnsignedInt lf = r.u32();
		if (r.failed())
		{
			if (error) *error = "truncated slot state in LAN rejoin journal";
			return false;
		}
		if (s < RelayProtocol::kMaxSlots)
		{
			out.incarnations[(size_t)s] = inc;
			out.joinFrame[(size_t)s] = jf;
			out.leaveFrame[(size_t)s] = lf;
		}
	}

	// 6. Tail per-slot frames
	const std::uint32_t tailSlotCount = r.u32();
	for (std::uint32_t i = 0; i < tailSlotCount; ++i)
	{
		const std::uint8_t s = r.u8();
		const std::uint32_t fCount = r.u32();
		if (r.failed() || s >= RelayProtocol::kMaxSlots)
		{
			if (error) *error = "malformed tail slot in LAN rejoin journal";
			return false;
		}
		auto &slotMap = out.latestFrames[(size_t)s];
		for (std::uint32_t j = 0; j < fCount; ++j)
		{
			const UnsignedInt f = r.u32();
			RelayLog::Assembled::SlotFrame sf;
			sf.runAheadChange = r.i32();
			const std::uint16_t rCount = r.u16();
			for (std::uint16_t k = 0; k < rCount; ++k)
			{
				sf.rejoins.push_back((int)r.u8());
			}
			const std::uint32_t mCount = r.u32();
			if (r.failed())
			{
				if (error) *error = "truncated tail frame in LAN rejoin journal";
				return false;
			}
			for (std::uint32_t k = 0; k < mCount; ++k)
			{
				std::unique_ptr<GameMessage> m = NetPacket::readGameMessage(r, error);
				if (!m)
				{
					return false;
				}
				sf.commands.push_back(std::shared_ptr<GameMessage>(std::move(m)));
			}
			slotMap[f] = std::move(sf);
		}
	}

	if (r.failed() || !r.atEnd())
	{
		if (error) *error = "trailing or truncated bytes in LAN rejoin journal";
		return false;
	}
	return true;
}
