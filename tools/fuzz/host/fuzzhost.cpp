// The registry of port globals (fuzzhost.h) and the library's own entry points.
#include <string.h>

#include "fuzzhost.h"

static FzGlobal *fz_globals;

FzGlobal::FzGlobal(const char *name, void *address, size_t size) : name(name), address(address), size(size)
{
	next = fz_globals;
	fz_globals = this;
}

// The address of the global the fuzzer calls `name`, and its size; 0 if there is none.
FZ_EXPORT void *fz_global(const char *name, size_t *size)
{
	for (FzGlobal *g = fz_globals; g; g = g->next)
		if (!strcmp(g->name, name))
		{
			if (size)
				*size = g->size;
			return g->address;
		}
	return 0;
}

// Version of the calling convention between u8fuzz.py and this library.
FZ_EXPORT int fz_protocol(void)
{
	return 1;
}
