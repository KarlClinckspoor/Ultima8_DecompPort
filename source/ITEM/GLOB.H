#ifndef GLOB_H
#define GLOB_H
#include "PORTCPP.H"

#include "..\POLIB\INC\FLEX.H"
#include "..\XCACHE\HANDLER.H"
#include "TYPE.H"

class Item;

#define MAX_GLOBS_IN	512

class GlobFile : public FlexFile
{
public:
	GlobFile(void);
};

// An item as stored in a glob or the map file.
class OneItem : public WorldPoint
{
public:
	unsigned short type;
	unsigned char frame;
	unsigned short flags;
	unsigned short quality;
	unsigned char npcNum;
	unsigned char mapNum;
	unsigned short next_object;
};
SIZE_IS(OneItem, 16);

// Loads globs (prefabricated groups of items) into the cache and turns
// them into real items in the map.
class GlobExpander : public CacheHandler
{
public:
	GlobExpander(void);
	~GlobExpander(void);
	virtual void cacheOut(uint32, uint16);
	int32 getSizeFromDisk(unsigned short);
	void *get(unsigned short);
	void expand(Item, unsigned char);
	int16 expand(unsigned short, unsigned short, unsigned short, unsigned char, unsigned char);
	void preload(int16);
	void flushGlob(unsigned short);
	int16 countItems(int16);
	static GlobFile *globFile;
	static uint16 startHandle;
	static uint16 globsIn[MAX_GLOBS_IN];	// glob loaded in each handle
};

void initGlobExpander(void);
void uninitGlobExpander(void);

extern GlobExpander *globExpander;

#endif
