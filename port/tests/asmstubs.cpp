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
#include "DLIST.H"
#include "DLITEM.H"
#include "CAMERA.H"
#include "BASECAM.H"
#include "ERROR.H"

extern "C" {
int64_t (*asmCalled)(const char *name, const int64_t *args, int count);
long asm_field(const char *name, int *size);
int asm_make(const char *cls, void *where);
const char *asm_string(int64_t p);
}

// A string a stand-in was given, for the test to read.
const char *asm_string(int64_t p)
{
	return (const char *)(intptr_t)p;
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
// SNDMGR.C: a channel of the mixer has played to its end.
extern "C" void digital_call_back(int16 channel)
{
	CALLED("digital_call_back", (uint16_t)channel);
}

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
	else if (!strcmp(cls, "DL_ItemNode"))
		::new (where) DL_ItemNode();
	else if (!strcmp(cls, "DL_ShadowSquareNode"))
		::new (where) DL_ShadowSquareNode();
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
	MEMBER(DL_ShadowSquareNode, markNext)
	MEMBER(DL_ShadowSquareNode, next)
	MEMBER(DL_ShadowSquareNode, prev)
	MEMBER(DL_ShadowSquareNode, above)
	MEMBER(DL_ShadowSquareNode, below)
	MEMBER(DL_ShadowSquareNode, flags)
	MEMBER(DL_ShadowSquareNode, area.left)
	MEMBER(DL_ShadowSquareNode, area.top)
	MEMBER(DL_ShadowSquareNode, area.right)
	MEMBER(DL_ShadowSquareNode, area.bottom)
	MEMBER(DL_ItemNode, markNext)
	MEMBER(DL_ItemNode, next)
	MEMBER(DL_ItemNode, prev)
	MEMBER(DL_ItemNode, above)
	MEMBER(DL_ItemNode, below)
	MEMBER(DL_ItemNode, flags)
	MEMBER(DL_ItemNode, referent)
	MEMBER(DL_ItemNode, screenX)
	MEMBER(DL_ItemNode, screenY)
	MEMBER(DL_ItemNode, x)
	MEMBER(DL_ItemNode, y)
	MEMBER(DL_ItemNode, z)
	MEMBER(DL_ItemNode, xd)
	MEMBER(DL_ItemNode, yd)
	MEMBER(DL_ItemNode, zd)
	MEMBER(DL_ItemNode, area.left)
	MEMBER(DL_ItemNode, area.top)
	MEMBER(DL_ItemNode, area.right)
	MEMBER(DL_ItemNode, area.bottom)
	return -1;
}

// The display list's (DLIST.C, DLITEM.C, CAMERA.C, BASECAM.C), for dlasm.cpp.

unsigned char DisplayList::animating;
uint32 *DisplayList::animatingitem;
uint32 *DisplayList::newitem;
DisplayListQueue DisplayList::_waiting_queue;
DisplayListQueue DisplayList::_drawing_queue;
int16 DisplayList::clip_l;
int16 DisplayList::clip_t;
int16 DisplayList::clip_r;
int16 DisplayList::clip_b;
int16 Camera::_h;
int16 Camera::_v;
unsigned char BaseCamera::needSlam;
int16 ShadowSquareLC;
int16 ShadowSquareTC;
unsigned short ShadowSquare[SQUARE_ROWS][SQUARE_COLS];
char *DisplayListNode::buffer;
unsigned short DisplayListNode::base;
unsigned short DisplayListNode::slot;
uint16 DisplayListNodeSeg;
uint16 DisplayListEdgeSeg;

DisplayListNode::DisplayListNode(void)
{
}

int16 DisplayListNode::compare(unsigned short)
{
	abort();
}

void DL_ItemNode::draw(void)
{
	CALLED("DL_ItemNode::draw", THIS);
}

void DL_ShadowSquareNode::draw(void)
{
	CALLED("DL_ShadowSquareNode::draw", THIS);
}

unsigned char DL_ItemNode::is_target(short, short)
{
	abort();
}

int16 DL_ItemNode::getReferent(void)
{
	abort();
}

unsigned char DL_ItemNode::isTranslucent(void)
{
	abort();
}

void DL_ItemNode::flag_out_of_list(void)
{
	abort();
}

void DisplayList::draw(unsigned short n)
{
	CALLED("DisplayList::draw", n);
}

void trace(TraceLevel level, char *text, ...)
{
	CALLED("trace", (uint16_t)level, (int64_t)(intptr_t)text);
}

char DisplayList::sort(unsigned short a, unsigned short b)
{
	return (char)CALLED("DisplayList::sort", a, b);
}
