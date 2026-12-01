// Fuzz harness: NPC recording (.rec) loader of open.mp's NPCs component
// (Server/Components/NPCs/Playback/record_manager.cpp, NPCRecordManager::loadRecord ->
// parseRecordFile). Recordings are files the server loads from npcmodes/recordings for NPC playback.
// After loading, every recorded frame is serialized the way playback sends it to clients
// (NetCode PlayerFootSync / PlayerVehicleSync ::write into a NetworkBitStream).
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <unistd.h>
#include "Server/Components/NPCs/Playback/record_manager.hpp"

static std::string g_path;

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
	const char* tmp = getenv("TMPDIR");
	std::string buf = std::string(tmp && *tmp ? tmp : "/tmp") + "/fuzz_npc_record_XXXXXX";
	int fd = mkstemp(&buf[0]);
	if (fd < 0)
		abort();
	close(fd);
	g_path = buf;
	return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	if (g_path.empty())
		LLVMFuzzerInitialize(nullptr, nullptr);
	FILE* f = fopen(g_path.c_str(), "wb");
	if (!f)
		abort();
	if (size)
		fwrite(data, 1, size, f);
	fclose(f);

	NPCRecordManager mgr;
	int id = mgr.loadRecord(StringView(g_path));
	if (id == INVALID_RECORD_ID)
		return 0;
	const NPCRecord& rec = mgr.getRecord(id);
	for (const auto& d : rec.onFootData) {
		NetworkBitStream bs;
		d.write(bs);
	}
	for (const auto& d : rec.vehicleData) {
		NetworkBitStream bs;
		d.write(bs);
	}
	mgr.unloadRecord(id);
	return 0;
}
