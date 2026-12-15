#ifndef HANDLER_H
#define HANDLER_H
#include "PORTCPP.H"

#include "CACHE.H"

#define MAX_HANDLES	4000

// Owns a type of cache node: reserves a run of handles and loads
// the data behind them on demand.
class CacheHandler
{
public:
	CacheNodeType type;

	CacheHandler(CacheNodeType t) { type = t; }
	~CacheHandler(void);
	virtual void notifyMoved(uint32) {}
	virtual void cacheOut(uint32, uint16) {}
	virtual unsigned char verify(uint32) { return 1; }
	static void init(void);
	static int16 reserve(int16);
	static uint32 *handles;
	static int16 numHandles;
};

void initCacheHandler(void);

#endif
