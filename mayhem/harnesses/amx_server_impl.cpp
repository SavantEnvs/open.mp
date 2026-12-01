// The open.mp server's own replacements for the Pawn runtime's public/native/heap functions.
//
// Upstream builds lib/pawn/source/amx (lib/CMakeLists.txt `pawn-runtime`) with
// -DOVERWRITE_AMX_REGISTER and without AMX_XXXPUBLICS / AMX_ALLOT, so amx.c has no amx_Register,
// amx_NumPublics, amx_GetPublic, amx_FindPublic, amx_Allot or amx_Release; the Pawn component
// supplies them in Server/Components/Pawn/Script/Script.cpp (`amx_*_impl`). That file needs the whole
// server SDK + Conan deps, so the bodies are copied here, line for line, minus only the parts that
// talk to the rest of the server:
//   * amx_FindPublic: the per-script publics cache is only consulted once `cache_.inited` is set,
//     after OnGameModeInit/main ran (Manager.cpp); at load time it is always a miss, so only the
//     binary search remains.
//   * amx_Register: GlobalNativeRegistry::RegisterNative (a name -> pointer map for plugins) and the
//     "already registered" log line (PawnManager core) are dropped; neither changes the AMX.
//   * amx_Allot: the three error log lines are dropped; the return value is unchanged.
#include <assert.h>
#include <climits>
#include <cstdint>
#include <cstring>
#include <amx/amx.h>

static AMX_NATIVE findfunction(const char* name, const AMX_NATIVE_INFO* list, int number)
{
	if (strcmp("str_buf_addr", name) == 0)
	{
		name = "str_addr";
	}
	int i;

	assert(list != NULL);
	for (i = 0; (i < number || number == -1) && list[i].name != NULL; i++)
		if (strcmp(name, list[i].name) == 0)
			return list[i].func;
	return NULL;
}

extern "C" int AMXAPI amx_NumPublics(AMX* amx, int* number)
{
	AMX_HEADER* hdr = (AMX_HEADER*)amx->base;
	assert(hdr != NULL);
	assert(hdr->magic == AMX_MAGIC);
	assert(hdr->publics <= hdr->natives);
	*number = NUMENTRIES(hdr, publics, natives);
	return AMX_ERR_NONE;
}

extern "C" int AMXAPI amx_GetPublic(AMX* amx, int index, char* funcname)
{
	AMX_HEADER* hdr;
	AMX_FUNCPART* func;

	hdr = (AMX_HEADER*)amx->base;
	assert(hdr != NULL);
	assert(hdr->magic == AMX_MAGIC);
	assert(hdr->publics <= hdr->natives);
	if (index >= (cell)NUMENTRIES(hdr, publics, natives))
		return AMX_ERR_INDEX;

	func = GETENTRY(hdr, publics, index);
	strcpy(funcname, GETENTRYNAME(hdr, func));
	return AMX_ERR_NONE;
}

extern "C" int AMXAPI amx_FindPublic(AMX* amx, const char* name, int* index)
{
	AMX_HEADER* hdr = (AMX_HEADER*)amx->base;
	char* pname;
	AMX_FUNCPART* func;

	int first, last, mid, result;

	amx_NumPublics(amx, &last);
	last--; /* last valid index is 1 less than the number of functions */
	first = 0;
	/* binary search */
	while (first <= last)
	{
		mid = (first + last) / 2;
		func = GETENTRY(hdr, publics, mid);
		pname = GETENTRYNAME(hdr, func);
		result = strcmp(pname, name);
		if (result > 0)
		{
			last = mid - 1;
		}
		else if (result < 0)
		{
			first = mid + 1;
		}
		else
		{
			*index = mid;
			return AMX_ERR_NONE;
		} /* if */
	} /* while */
	/* not found, set to an invalid index, so amx_Exec() will fail */
	*index = INT_MAX;
	return AMX_ERR_NOTFOUND;
}

extern "C" int AMXAPI amx_Register(AMX* amx, const AMX_NATIVE_INFO* list, int number)
{
	AMX_FUNCPART* func;
	AMX_HEADER* hdr;
	int i, numnatives, err;
	AMX_NATIVE funcptr;

	hdr = (AMX_HEADER*)amx->base;
	assert(hdr != NULL);
	assert(hdr->magic == AMX_MAGIC);
	assert(hdr->natives <= hdr->libraries);
	numnatives = NUMENTRIES(hdr, natives, libraries);

	uintptr_t funcidx = 0;

	err = AMX_ERR_NONE;
	func = GETENTRY(hdr, natives, 0);
	for (i = 0; i < numnatives; i++, func = (AMX_FUNCPART*)((unsigned char*)func + hdr->defsize))
	{
		if (strcmp("funcidx", GETENTRYNAME(hdr, func)) == 0)
		{
			if (func->address == 0)
			{
				if (funcidx != 0)
				{
					((AMX_FUNCWIDE*)func)->address = funcidx;
					continue;
				}
			}
			else
			{
				if (funcidx == 0)
				{
					funcidx = ((AMX_FUNCWIDE*)func)->address;
				}
				continue;
			}
		}
		funcptr = (list != NULL) ? findfunction(GETENTRYNAME(hdr, func), list, number) : NULL;
		if (func->address == 0)
		{
			/* this function is not yet located */
			if (funcptr != NULL)
				((AMX_FUNCWIDE*)func)->address = (uintptr_t)funcptr;
			else
				err = AMX_ERR_NOTFOUND;
		} /* if */
	} /* for */
	if (err == AMX_ERR_NONE)
		amx->flags |= AMX_FLAG_NTVREG;
	return err;
}

extern "C" int AMXAPI amx_Allot(AMX* amx, int cells, cell* amx_addr, cell** phys_addr)
{
	AMX_HEADER* hdr;
	unsigned char* data;

	assert(amx != NULL);
	hdr = (AMX_HEADER*)amx->base;
	assert(hdr != NULL);
	assert(hdr->magic == AMX_MAGIC);
	data = (amx->data != NULL) ? amx->data : amx->base + (uintptr_t)hdr->dat;

	if (amx->stk - amx->hea - cells * sizeof(cell) < STKMARGIN)
	{
		return AMX_ERR_MEMORY;
	}

	if (amx->stk < amx->hea + cells * sizeof(cell))
	{
		return AMX_ERR_MEMORY;
	}

	assert(amx_addr != NULL);
	assert(phys_addr != NULL);
	*amx_addr = amx->hea;
	*phys_addr = (cell*)(data + (uintptr_t)amx->hea);
	amx->hea += cells * sizeof(cell);
	return AMX_ERR_NONE;
}

extern "C" int AMXAPI amx_Release(AMX* amx, cell amx_addr)
{
	if (amx->hea > amx_addr)
	{
		amx->hea = amx_addr;
	}
	return AMX_ERR_NONE;
}
