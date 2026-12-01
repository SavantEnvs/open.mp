// Known-answer self-test for the code the fuzz targets exercise (built with normal flags by
// mayhem/build.sh, run by mayhem/test.sh, which diffs its output against expected values):
//   net:  NetCode RPC write -> NetworkBitStream -> read round trips (Shared/NetCode, Shared/Network)
//   amx:  load + run compiled Pawn scripts through the runtime the Pawn component uses
#include <cstdio>
#include <cstring>
#include <string>
#include <netcode.hpp>
#include "../harnesses/amx_natives.h"

static void hex(const char* tag, NetworkBitStream& bs)
{
	printf("%s bytes=%d hex=", tag, bs.GetNumberOfBytesUsed());
	const unsigned char* d = bs.GetData();
	for (int i = 0; i < bs.GetNumberOfBytesUsed(); i++)
		printf("%02x", d[i]);
	printf("\n");
}

static int testNet()
{
	NetCode::RPC::PlayerConnect a;
	a.VersionNumber = 4057;
	a.Modded = 1;
	a.Name = HybridString<MAX_PLAYER_NAME + 1>(StringView("Tester_01"));
	a.ChallengeResponse = 0xCAFEBABE;
	a.Key = HybridString<16>(StringView("ABCDEF0123"));
	a.VersionString = HybridString<16>(StringView("0.3.7-R2"));
	a.IsUsingOfficialClient = true;
	a.OmpVersion = 77;
	NetworkBitStream w;
	a.write(w);
	hex("connect", w);
	NetworkBitStream r(w.GetData(), w.GetNumberOfBytesUsed(), false);
	NetCode::RPC::PlayerConnect b;
	bool ok = b.read(r);
	printf("connect read=%d ver=%u modded=%u name=%s chal=%08x key=%s vs=%s\n", ok, b.VersionNumber,
		b.Modded, std::string(StringView(b.Name)).c_str(), b.ChallengeResponse,
		std::string(StringView(b.Key)).c_str(), std::string(StringView(b.VersionString)).c_str());

	// client -> server dialog response, from raw wire bytes
	unsigned char dlg[] = { 0x39, 0x05, 0x01, 0x07, 0x00, 0x05, 'h', 'e', 'l', 'l', 'o' };
	NetworkBitStream r2(dlg, sizeof dlg, false);
	NetCode::RPC::OnPlayerDialogResponse d;
	ok = d.read(r2);
	printf("dialog read=%d id=%d resp=%u item=%d text=%s\n", ok, d.ID, d.Response, d.ListItem,
		std::string(StringView(d.Text)).c_str());
	// truncated text must be rejected
	NetworkBitStream r3(dlg, 8, false);
	NetCode::RPC::OnPlayerDialogResponse e;
	printf("dialog-truncated read=%d\n", e.read(r3));

	// Huffman string compression (Shared/Network/Encoding)
	NetworkBitStream w4;
	w4.WriteCompressedStr(StringView("open.mp says hi"));
	hex("huffman", w4);
	return 0;
}

static void testAmx(const char* path)
{
	AMX amx;
	memset(&amx, 0, sizeof amx);
	int err = omp_load_script(&amx, path);
	if (err != AMX_ERR_NONE) {
		printf("amx %s load-error=%d\n", path, err);
		return;
	}
	cell ret = 0;
	err = amx_Exec(&amx, &ret, AMX_EXEC_MAIN);
	printf("amx %s exec=%d ret=%d\n", path, err, (int)ret);
	omp_unload_script(&amx);
}

int main(int argc, char** argv)
{
	testNet();
	for (int i = 1; i < argc; i++)
		testAmx(argv[i]);
	return 0;
}
