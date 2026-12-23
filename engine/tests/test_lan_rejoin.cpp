// OpenBFME / BFME2-Web: Unit tests for WebRTC LAN live rejoin journal & peer-restart state machine.
#include "doctest.h"

#include "GameNetwork/LanRejoinJournal.h"
#include "GameNetwork/Network.h"

#include <deque>
#include <map>
#include <set>
#include <vector>

namespace
{
class MemTransport : public NetTransport
{
public:
	int selfSlot = 0;
	std::map<int, MemTransport *> peers;
	std::deque<std::pair<int, std::vector<std::uint8_t>>> inbox;
	std::array<int, MAX_SLOTS> gen{};
	std::array<std::uint64_t, MAX_SLOTS> heard{};
	std::uint64_t *clockMs = nullptr;

	bool sendTo(int slot, const std::vector<std::uint8_t> &bytes, std::string * /*error*/) override
	{
		auto it = peers.find(slot);
		if (it != peers.end() && it->second)
		{
			it->second->inbox.push_back({ selfSlot, bytes });
			if (clockMs) it->second->heard[(size_t)selfSlot] = *clockMs;
		}
		return true;
	}
	void service() override {}
	bool receive(int &fromSlot, std::vector<std::uint8_t> &bytes) override
	{
		if (inbox.empty()) return false;
		fromSlot = inbox.front().first;
		bytes = std::move(inbox.front().second);
		inbox.pop_front();
		return true;
	}
	void retire(int slot) override { retired.insert(slot); }
	void resetPeer(int slot) override { retired.erase(slot); }
	std::set<int> retired;
	std::uint64_t lastHeardFrom(int slot) const override { return slot >= 0 && slot < MAX_SLOTS ? heard[(size_t)slot] : 0; }
	int peerGeneration(int slot) const override { return slot >= 0 && slot < MAX_SLOTS ? gen[(size_t)slot] : 0; }
};

NetworkConfig makeConfig(int localSlot, int numSlots)
{
	NetworkConfig cfg;
	cfg.localSlot = localSlot;
	cfg.runAhead = 1;
	cfg.crcInterval = 20;
	cfg.holdForRejoin = true;
	cfg.rejoinWindowMs = 300000;
	cfg.settings.disconnectTime = 15000;
	cfg.settings.playerTimeoutTime = 30000;
	for (int s = 0; s < numSlots; ++s)
	{
		cfg.slotPlayerIndex[(size_t)s] = s + 2;
		cfg.slotNames[(size_t)s] = s == 0 ? u"Host" : u"Joiner";
	}
	return cfg;
}
} // namespace

TEST_CASE("lan_rejoin: journal encode/decode round-trip and 2-peer live rejoin handshake")
{
	std::uint64_t nowMs = 1000;
	MemTransport t0, t1;
	t0.selfSlot = 0;
	t1.selfSlot = 1;
	t0.clockMs = &nowMs;
	t1.clockMs = &nowMs;
	t0.peers[1] = &t1;
	t1.peers[0] = &t0;

	Network n0(makeConfig(0, 2), t0);
	Network n1(makeConfig(1, 2), t1);
	n0.setClock([&]() { return nowMs; });
	n1.setClock([&]() { return nowMs; });

	n0.sendLoadComplete();
	n1.sendLoadComplete();

	LanRejoinJournal j0;
	CommandList empty;

	// Run frames 0..19 together (with an order on frame 5)
	for (UnsignedInt f = 0; f < 20; ++f)
	{
		nowMs += 200;
		CommandList p0, p1;
		if (f == 5)
		{
			GameMessage m(MSG_DO_MOVETO, 2);
			m.appendLocationArgument(Coord3D{ 123.0f, 456.0f, 0.0f });
			p0.append(m);
		}
		n0.update(f, p0);
		n1.update(f, p1);
		n0.update(f, empty);
		n1.update(f, empty);
		REQUIRE(n0.allLoaded());
		REQUIRE(n1.allLoaded());
		REQUIRE(n0.isFrameReady(f));
		REQUIRE(n1.isFrameReady(f));

		CommandList out0, out1;
		n0.relayCommands(f, out0);
		n1.relayCommands(f, out1);
		CHECK(out0.messages().size() == out1.messages().size());
		j0.recordBatch(f, out0);
		if (f == 19)
		{
			j0.recordCrc(20, 0xCAFEBABEu);
		}
	}

	// Simulate Joiner (slot 1) refreshing browser:
	// Disconnect old t1 and create a brand-new Network n1New + transport t1New with generation 2.
	t0.peers.erase(1);
	MemTransport t1New;
	t1New.selfSlot = 1;
	t1New.clockMs = &nowMs;
	t0.peers[1] = &t1New;
	t1New.peers[0] = &t0;

	// Host gets WebRTC rejoin-probe(slot=1, gen=2): marks peer restarted immediately
	t0.gen[1] = 2;
	n0.notifyLanPeerRestarted(1, 2);

	// Advance Host a couple of ticks so DisconnectManager drops old slot 1 into `held` WITHOUT waiting 15s!
	bool held = false;
	for (int tick = 0; tick < 10 && !held; ++tick)
	{
		nowMs += 50;
		n0.update(20, empty);
		held = n0.isHeld(1);
	}
	REQUIRE(held);

	// Host runs 5 more frames (20..24) while slot 1 is held
	for (UnsignedInt f = 20; f < 25; ++f)
	{
		nowMs += 200;
		n0.update(f, empty);
		REQUIRE(n0.isFrameReady(f));
		CommandList out0;
		n0.relayCommands(f, out0);
		j0.recordBatch(f, out0);
	}

	// Verify journal encodes & decodes cleanly
	std::vector<std::uint8_t> encoded;
	std::string err;
	REQUIRE_MESSAGE(j0.encode(n0, encoded, &err), err);
	RelayLog::Assembled assembled;
	REQUIRE_MESSAGE(LanRejoinJournal::decode(encoded, assembled, &err), err);
	CHECK(assembled.anyComplete);
	CHECK(assembled.lastCompleteFrame == 24);
	CHECK(assembled.hashes.at(20) == 0xCAFEBABEu);
	CHECK(assembled.incarnations[1] == 2);
	CHECK(assembled.joinFrame[1] == 0xFFFFFFFFu); // not rejoined yet

	// Rejoining Joiner (n1New, gen=2) sets rejoining + ready -> sends NETCOMMANDTYPE_REJOINREQUEST
	Network n1New(makeConfig(1, 2), t1New);
	n1New.setClock([&]() { return nowMs; });
	n1New.setRejoining(2);
	n1New.setRejoinReady();
	n1New.update(25, empty);

	// Host receives REJOINREQUEST, packet router emits NETCOMMANDTYPE_REJOIN, executes it!
	UnsignedInt f = 25;
	bool slot1Rejoined = false;
	for (int step = 0; step < 6 && !slot1Rejoined; ++step)
	{
		nowMs += 200;
		n0.update(f, empty);
		if (n0.isFrameReady(f))
		{
			CommandList out0;
			n0.relayCommands(f, out0);
			j0.recordBatch(f, out0);
			++f;
		}
		if (!n0.isHeld(1) && n0.slotJoinFrame(1) != 0xFFFFFFFFu)
		{
			slot1Rejoined = true;
		}
	}
	REQUIRE(slot1Rejoined);
	const UnsignedInt joinFrame = n0.slotJoinFrame(1);
	CHECK(joinFrame > 25);

	// Host sends updated journal -> Joiner decodes and switches to beginLive(joinFrame)
	encoded.clear();
	REQUIRE_MESSAGE(j0.encode(n0, encoded, &err), err);
	REQUIRE_MESSAGE(LanRejoinJournal::decode(encoded, assembled, &err), err);
	CHECK(assembled.joinFrame[1] == joinFrame);

	Network::LiveStart ls;
	ls.frame = joinFrame;
	ls.runAhead = assembled.runAheadAfter(joinFrame - 1, 1);
	ls.membership = assembled.membership;
	n1New.beginLive(ls);
	for (const auto &kv : assembled.latestFrames[0])
	{
		if (kv.first >= joinFrame)
		{
			n1New.fillFromLog(0, kv.first, kv.second.commands, kv.second.runAheadChange, kv.second.rejoins);
		}
	}

	// Now BOTH peers run 10 more live lockstep frames together after rejoin!
	for (UnsignedInt lf = joinFrame; lf < joinFrame + 10; ++lf)
	{
		nowMs += 200;
		CommandList p0, p1;
		if (lf == joinFrame + 2)
		{
			GameMessage m(MSG_DO_MOVETO, 3);
			m.appendLocationArgument(Coord3D{ 777.0f, 888.0f, 0.0f });
			p1.append(m);
		}
		n0.update(lf, p0);
		n1New.update(lf, p1);
		n0.update(lf, empty);
		n1New.update(lf, empty);
		REQUIRE(n0.isFrameReady(lf));
		REQUIRE(n1New.isFrameReady(lf));
		CommandList out0, out1;
		n0.relayCommands(lf, out0);
		n1New.relayCommands(lf, out1);
		CHECK(out0.messages().size() == out1.messages().size());
	}
	CHECK(n0.errors().empty());
	CHECK(n1New.errors().empty());
}
