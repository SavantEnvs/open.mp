// Fuzz harness: open.mp's SA-MP RakNet receive path (lib/RakNet), the code every UDP datagram
// sent to the server reaches before any authentication: SocketLayer::RecvFrom hands "SAMP" query
// packets to SAMPRakNet::HandleQuery (-> Query::handleQuery, Server/Components/LegacyNetwork/Query)
// and everything else to SAMPRakNet::Decrypt (SA-MP packet obfuscation + checksum) and then
// ProcessNetworkPacket (offline connection-request/cookie/ban handling, then the
// ReliabilityLayer of a connected peer: acks, split packets, ordering channels) and
// RakPeer::RunUpdateCycle, which turns the received messages into packets and RPCs.
//
// The peer is a real RakPeer bound to an ephemeral loopback port. RakNet runs its update loop on
// its own thread; the harness stops that thread right after Initialize and drives the same
// functions from the fuzzing thread, so each input is processed deterministically.
// build.sh compiles lib/RakNet and query.cpp with -fno-sanitize=alignment: both read and write
// packet fields through casted pointers at odd offsets (SAMPRakNet.cpp:719 on every connection
// request, query.cpp:21 on every reply buffer), which would otherwise end every run.
//
// Input: byte0 bit0 = feed datagrams as plaintext (skip Decrypt, i.e. a datagram the attacker has
// already obfuscated correctly), byte0 bit1 = from a second source address. Then datagrams,
// each prefixed by a little-endian uint16 length. A connection lives within one input: after it
// the harness closes both remote systems and clears the ban list, so inputs do not accumulate state.
#include <cstdint>
#include <cstring>
#include <unistd.h>
#include <arpa/inet.h>
#include <RakPeer.h>
#include <PacketEnumerations.h>
#include "SAMPRakNet.hpp"
#include "log_core.h"

namespace RakNet {
void ProcessNetworkPacket(const unsigned int binaryAddress, const unsigned short port, const char* data, const int length, RakPeer* rakPeer);
}

namespace {
struct FuzzPeer : public RakNet::RakPeer {
	void stopUpdateThread()
	{
		endThreads = true;
		while (isMainLoopThreadActive)
			usleep(1000);
		endThreads = false;
	}
	void cycle() { RunUpdateCycle(); }
	// Drop every trace of a remote system so each input starts from a fresh server state.
	void forget(uint32_t addr, uint16_t port)
	{
		RakNet::PlayerID id;
		id.binaryAddress = addr;
		id.port = port;
		CloseConnectionInternal(id, false, true, 0);
		SAMPRakNet::SetRequestingConnection(addr, false);
	}
	SOCKET sock() const { return connectionSocket; }
};

LogCore g_core;
Query g_query;
FuzzPeer* g_peer;
}

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
	SAMPRakNet::Init(&g_core);
	SAMPRakNet::SeedCookie();
	g_query.setCore(&g_core);
	g_query.setServerName("fuzz");
	g_query.setMaxPlayers(32);
	// Server info / player list replies need the player pool and are not built; rules are.
	g_query.setRuleValue<false>("version", "omp", "weburl", "open.mp");
	g_query.buildRulesBuffer();
	SAMPRakNet::SetQuery(&g_query);
	g_peer = new FuzzPeer;
	if (!g_peer->Initialize(32, 0, 0, "127.0.0.1"))
		abort();
	g_peer->SetMaximumIncomingConnections(32);
	g_peer->stopUpdateThread();
	return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	if (!g_peer)
		LLVMFuzzerInitialize(nullptr, nullptr);
	if (size < 1)
		return 0;
	const bool plain = data[0] & 1;
	const uint32_t addr = (data[0] & 2) ? inet_addr("127.0.0.3") : inet_addr("127.0.0.2");
	const uint16_t port = 7778;
	sockaddr_in sa;
	memset(&sa, 0, sizeof sa);
	sa.sin_family = AF_INET;
	sa.sin_addr.s_addr = addr;
	sa.sin_port = htons(port);
	size_t off = 1;
	static char buf[MAXIMUM_MTU_SIZE + 2];
	while (off + 2 <= size) {
		size_t len = data[off] | (size_t(data[off + 1]) << 8);
		off += 2;
		if (len > size - off)
			len = size - off;
		if (len > MAXIMUM_MTU_SIZE)
			len = MAXIMUM_MTU_SIZE;
		memcpy(buf, data + off, len);
		off += len;
		if (len < 1)
			continue;
		// Same dispatch as SocketLayer::RecvFrom.
		if (len > 10 && buf[0] == 'S' && buf[1] == 'A' && buf[2] == 'M' && buf[3] == 'P') {
			SAMPRakNet::HandleQuery(g_peer->sock(), sizeof sa, sa, buf, int(len));
			continue;
		}
		char* pkt = buf;
		int pktLen = int(len);
		if (!plain) {
			uint8_t* dec = SAMPRakNet::Decrypt(reinterpret_cast<uint8_t*>(buf), int(len));
			if (!dec)
				continue;
			pkt = reinterpret_cast<char*>(dec);
			pktLen = int(len) - 1;
		}
		// A client learns its connection cookie from the server's ID_OPEN_CONNECTION_COOKIE reply
		// and echoes it (xor'd with the SA-MP constant) in ID_OPEN_CONNECTION_REQUEST; the harness
		// plays that client, so a well-formed request carries the right cookie.
		if (pktLen >= 3 && uint8_t(pkt[0]) == RakNet::ID_OPEN_CONNECTION_REQUEST) {
			const uint16_t c = uint16_t(SAMPRakNet::GetCookie(addr) ^ SAMPRakNet::SAMP_PETARDED);
			memcpy(pkt + 1, &c, sizeof c);
		}
		RakNet::ProcessNetworkPacket(addr, port, pkt, pktLen, g_peer);
		g_peer->cycle();
	}
	g_peer->cycle();
	while (RakNet::Packet* p = g_peer->Receive())
		g_peer->DeallocatePacket(p);
	g_peer->forget(inet_addr("127.0.0.2"), port);
	g_peer->forget(inet_addr("127.0.0.3"), port);
	g_peer->ClearBanList();
	g_peer->cycle();
	return 0;
}
