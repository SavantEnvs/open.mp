// Fuzz harness: the Pawn `format` native of open.mp's Pawn component
// (utils::pawn_format in Server/Components/Pawn/utils.hpp -> atcprintf / AddInt / AddFloat /
// AddString / AddHex / AddBinary ... in Server/Components/Pawn/format.cpp). A script calls
// format(output[], len, const fmt[], {Float,_}:...) with script-controlled format strings and
// arguments; the native reads them out of the script's data segment through amx_GetAddr.
//
// Input layout: byte0 = output length (cells, 1..256), byte1 = argument count (0..15),
// byte2 reserved, then 4 bytes per argument cell, then the format string (unpacked cells).
// Packed format strings are not generated: amx_StrLen (lib/pawn/source/amx/amx.c, `c <<= 8` on a
// signed cell) overflows for nearly every packed string, a known shallow UBSan report in the Pawn
// runtime that would otherwise end every run before format.cpp is explored. For the same reason
// argument cells are kept at or below UNPACKEDMAX when the format string contains a 'q'.
// The data segment holds [output][argument cells][format string][zero padding][params on the
// stack]; each vararg is passed by reference (as the compiler does), pointing at its argument cell.
//
// Stand-ins: PawnManager's constructor/destructor live in Manager.cpp, which pulls in the whole
// server (every component SDK, Script.cpp, ghc::filesystem from Conan); `format` only uses
// PawnManager::Get()->core->logLn, so the harness defines the two out-of-line special members and
// gives the singleton a logging-only ICore.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <cstring>
#include <vector>
#include "Server/Components/Pawn/utils.hpp"
#include "log_core.h"

PawnManager::PawnManager() { }
PawnManager::~PawnManager() { }
PawnPluginManager::PawnPluginManager() { }
PawnPluginManager::~PawnPluginManager() { }
// Plugin.cpp (dlopen-based plugin loader) is not linked; no plugin is ever loaded here.
PawnPlugin::~PawnPlugin() { }

static LogCore g_core;

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
	PawnManager::Get()->core = &g_core;
	return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
	if (PawnManager::Get()->core == nullptr)
		PawnManager::Get()->core = &g_core;
	if (size < 3)
		return 0;
	const int outLen = 1 + data[0] % 256;
	const int nargs = data[1] % 16;
	data += 3; size -= 3;
	if (size < size_t(nargs) * 4)
		return 0;
	const int fmtBytes = int(std::min<size_t>(size - nargs * 4, 4096));
	const int fmtCells = fmtBytes + 1;
	const int argOff = outLen, fmtOff = argOff + nargs, stkOff = fmtOff + fmtCells + 64;
	// The native's params[] live on the AMX stack at amx.stk, at the top of the data segment, as
	// amx_Exec passes them (SYSREQ): [byte count][output][len][format][&arg0]...
	const int total = stkOff + 4 + nargs;

	std::vector<cell> seg(total, 0);
	memcpy(&seg[argOff], data, nargs * 4);
	const uint8_t* f = data + nargs * 4;
	std::vector<uint8_t> fmt(f, f + fmtBytes);
	for (auto& c : fmt) {
		// %a takes a native pointer stored in a cell (a vector-string handle the server makes);
		// a script cannot forge one, so it is kept out of the format alphabet.
		if (c == 'a')
			c = 's';
		if (c == 0)
			c = ' ';
	}
	for (int i = 0; i < fmtBytes; i++)
		seg[fmtOff + i] = fmt[i];
	// %q measures its argument with amx_StrLen, which hits the same packed-string UB for any cell
	// above UNPACKEDMAX; keep argument strings unpacked when the format can contain %q.
	if (std::find(fmt.begin(), fmt.end(), 'q') != fmt.end())
		for (int i = 0; i < nargs; i++)
			seg[argOff + i] &= cell(UNPACKEDMAX);

	AMX_HEADER hdr;
	memset(&hdr, 0, sizeof hdr);
	hdr.magic = AMX_MAGIC;
	AMX amx;
	memset(&amx, 0, sizeof amx);
	amx.base = reinterpret_cast<unsigned char*>(&hdr);
	amx.data = reinterpret_cast<unsigned char*>(seg.data());
	amx.hea = amx.stk = cell(stkOff * sizeof(cell));
	amx.stp = cell(total * sizeof(cell));

	cell* params = &seg[stkOff];
	params[0] = cell((3 + nargs) * sizeof(cell));
	params[1] = 0;
	params[2] = outLen;
	params[3] = cell(fmtOff * sizeof(cell));
	for (int i = 0; i < nargs; i++)
		params[4 + i] = cell((argOff + i) * sizeof(cell));
	utils::pawn_format(&amx, params);
	return 0;
}
