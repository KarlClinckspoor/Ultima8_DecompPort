// asmstubs.cpp: for tools/asmtest.py, what the assembly modules' C++ (port/asm) calls in the rest of
// the game, and the game's variables they use. A routine of another module is a stand-in that gives
// its arguments to the test (asmCalled), which records them, as it does the original's, and answers
// the same on both sides (port/tests/asmcases.py, CALLS).
#include <new>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include "ITEMFIND.H"
#include "ITEMDATA.H"
#include "TYPE.H"
#include "COLBUF.H"
#include "MOTRAK.H"

extern "C" {
int64_t (*asmCalled)(const char *name, const int64_t *args, int count);
long asm_field(const char *name, int *size);
int asm_make(const char *cls, void *where);
}

#define CALLED(name, ...) \
	([&]() { int64_t args[] = {__VA_ARGS__}; return asmCalled(name, args, (int)(sizeof args / sizeof args[0])); }())
#define THIS ((int64_t)(intptr_t)this)

// The game's variables.
unsigned short *ItemData::xArray;
unsigned short *ItemData::yArray;
unsigned char *ItemData::zArray;
unsigned short *ItemData::typeArray;
unsigned short *ItemData::statusArray;
unsigned short *ItemData::nextArray;
TypeObject::TypeObject(void)
{
}
TypeObject GlobalTypes;

// Stand-ins. A TypeFlag & is given as its first word, all that the original copied of it.
int16 CollisionBuffer::surfaceFlags(TypeFlag &t)
{
	return (int16)CALLED("CollisionBuffer::surfaceFlags", *(uint16_t *)&t);
}

int16 CollisionBuffer::volumeFlags(TypeFlag &t)
{
	return (int16)CALLED("CollisionBuffer::volumeFlags", *(uint16_t *)&t);
}

void MotionTracker::collision(unsigned short item, short x, short y, short z, unsigned char hit)
{
	CALLED("MotionTracker::collision", THIS, item, (uint16_t)x, (uint16_t)y, (uint16_t)z, hit);
}

void AreaItemFinder::gotoNextList(void)
{
	CALLED("AreaItemFinder::gotoNextList", THIS);
}

unsigned char ItemFinder::meetsSearchCriteria(void)
{
	return (unsigned char)CALLED("ItemFinder::meetsSearchCriteria", THIS);
}

void ItemFinder::findNext(void)
{
	abort();
}

// Objects the test makes, and where their members are on the host.
int asm_make(const char *cls, void *where)
{
	if (!strcmp(cls, "AreaItemFinder"))
		new (where) AreaItemFinder();
	else
		return 0;
	return 1;
}

#define MEMBER(cls, field) \
	if (!strcmp(name, #cls "." #field)) \
	{ \
		static cls object; \
		*size = sizeof object.field; \
		return (char *)&object.field - (char *)&object; \
	}

long asm_field(const char *name, int *size)
{
	if (!strcmp(name, "GlobalTypes.typeFlags"))
		return (long)(intptr_t)&GlobalTypes.typeFlags;
	MEMBER(AreaItemFinder, referent)
	MEMBER(AreaItemFinder, left)
	MEMBER(AreaItemFinder, top)
	MEMBER(AreaItemFinder, right)
	MEMBER(AreaItemFinder, bottom)
	MEMBER(AreaItemFinder, curX)
	MEMBER(AreaItemFinder, curY)
	return -1;
}
