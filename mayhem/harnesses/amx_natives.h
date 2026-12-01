// Native-library init/cleanup hooks of the Pawn runtime, as declared in
// Server/Components/Pawn/Script/Script.cpp (which registers exactly these on load).
#pragma once
#include <amx/amx.h>
#include <amx/amxaux.h>
#ifdef __cplusplus
extern "C" {
#endif
int AMXEXPORT amx_ArgsInit(AMX* amx);
int AMXEXPORT amx_ArgsCleanup(AMX* amx);
int AMXEXPORT amx_CoreInit(AMX* amx);
int AMXEXPORT amx_CoreCleanup(AMX* amx);
int AMXEXPORT amx_FileInit(AMX* amx);
int AMXEXPORT amx_FileCleanup(AMX* amx);
int AMXEXPORT amx_StringInit(AMX* amx);
int AMXEXPORT amx_StringCleanup(AMX* amx);
int AMXEXPORT amx_TimeInit(AMX* amx);
int AMXEXPORT amx_TimeCleanup(AMX* amx);
int AMXEXPORT amx_FloatInit(AMX* amx);
int AMXEXPORT amx_FloatCleanup(AMX* amx);
#ifdef __cplusplus
}
#endif

// Mirrors PawnScript::tryLoad: load the program the way the server does, then register the
// native libraries. Returns the aux_LoadProgram error code.
static inline int omp_load_script(AMX* amx, const char* path)
{
	int err = aux_LoadProgram(amx, (char*)path, NULL);
	if (err != AMX_ERR_NONE)
		return err;
	amx_ArgsInit(amx);
	amx_CoreInit(amx);
	amx_FileInit(amx);
	amx_StringInit(amx);
	amx_TimeInit(amx);
	amx_FloatInit(amx);
	return AMX_ERR_NONE;
}

static inline void omp_unload_script(AMX* amx)
{
	amx_FloatCleanup(amx);
	amx_TimeCleanup(amx);
	amx_StringCleanup(amx);
	amx_FileCleanup(amx);
	amx_CoreCleanup(amx);
	amx_ArgsCleanup(amx);
	aux_FreeProgram(amx);
}
