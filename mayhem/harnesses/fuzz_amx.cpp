// Fuzz harness: the Pawn AMX script loader used by open.mp's Pawn component
// (Server/Components/Pawn/Script/Script.cpp PawnScript::tryLoad -> aux_LoadProgram -> amx_Init,
// lib/pawn/source/amx). The input is a compiled .amx file: header validation, the code
// verifier/relocator in amx_Init, native registration and the public/pubvar lookups the server does
// on load. The runtime is built as upstream ships it (see mayhem/build.sh and amx_server_impl.cpp).
// The program is NOT executed: the VM has no instruction budget, so mutated jumps would make
// most inputs endless loops rather than findings.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>
#include "amx_natives.h"

static std::string g_path;

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
	const char* tmp = getenv("TMPDIR");
	std::string tmpl = std::string(tmp && *tmp ? tmp : "/tmp") + "/fuzz_amx_XXXXXX";
	std::string buf = tmpl;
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

	AMX amx;
	memset(&amx, 0, sizeof amx);
	if (omp_load_script(&amx, g_path.c_str()) != AMX_ERR_NONE)
		return 0;
	// What PawnManager::openAMX (Manager/Manager.cpp) does next, short of running the script:
	// look up the version pubvar, count the natives (CheckNatives) and find the entry callback.
	cell addr;
	cell* phys;
	if (amx_FindPubVar(&amx, "__OPEN_MP_VERSION", &addr) == AMX_ERR_NONE)
		amx_GetAddr(&amx, addr, &phys);
	int n = 0;
	amx_NumNatives(&amx, &n);
	amx_FindPublic(&amx, "OnGameModeInit", &n);
	omp_unload_script(&amx);
	return 0;
}
