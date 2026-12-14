// flags: -P -3 -O -Ob -Oe -Og -Oi -Ol -Om -Ov -Z -G -k- -d -r-
// name: ..\XCACHE\HANDLER.C

#include <mem.h>
#include "CEXIT.H"
#include "HANDLER.H"

uint32 *CacheHandler::handles = 0;
int16 CacheHandler::numHandles;

CacheHandler::~CacheHandler(void)
{
	CacheNodePtr::detach(type);
}

void CacheHandler::init(void)
{
	handles = new uint32[MAX_HANDLES];
	if (handles == 0)
		outOfMemory(__FILE__, 43);	// __LINE__
	memset(handles, 0, MAX_HANDLES * sizeof(uint32));
	numHandles = 0;
}

// Hands out the next run of count handles; returns its first.
int16 CacheHandler::reserve(int16 count)
{
	if (count + numHandles < MAX_HANDLES)
	{
		int16 first = numHandles;
		numHandles += count;
		return first;
	}
	halt(__FILE__, 56);	// __LINE__
	HOST_UNREACHED(0)
}

void initCacheHandler(void)
{
	CacheHandler::init();
}
