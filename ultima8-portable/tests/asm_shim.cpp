// Test shim for tests/asm_diff.py: the port's C++ rewrites of U8.EXE's assembly modules,
// called through ctypes. Built into one shared library with the modules under test; each
// entry here takes plain integers and pointers so that Python can call it without
// knowing the port's types.
#include "u8port.h"

#include "randint.h"
#include "crect.h"
#include "skipdraw.h"
#include "cvport.h"
#include "mvscrn.h"
#include "ferror.h"
#include "plat.h"
#include "item.h"
#include "itemdata.h"
#include "itemfind.h"
#include "cache.h"
#include "handler.h"
#include "type.h"
#include "motrak.h"

#include <csetjmp>

int16_t Collision(const SKIPFRAME *frame, Point origin, Point at);
int16_t PutPixel(Vport *, int16_t, int16_t, uint8_t);

// Inline in the shared headers, as in the game's own files.
U8_INLINE Point::Point(void) {}

// Where the original stopped the game (a divide error, a broken stack) the port calls Fatal.
// Here Fatal goes back to the shim entry that was running, which reports it.
static jmp_buf fatalJump;
static int fatalCalled;

void Fatal(const char *, ...)
{
	fatalCalled = 1;
	longjmp(fatalJump, 1);
}

// CPYVD's whole-screen routines show VgaScreen when done; nothing is shown here.
uint8_t *VgaScreen;
extern "C" void plat_video_present(const uint8_t *) {}

// AREAFIND.ASM's findNext calls two routines of other modules. Both sides get the same
// small stand-ins (asm_diff.py writes the original's in x86): gotoNextList moves on to the
// list whose head is curX, then curY, then none; an item meets the criteria when its
// referent's low byte and criteria[0] have a bit in common. callInArea is the virtual call,
// for an AreaItemFinder.
uint16_t *ItemData::xArray;
uint16_t *ItemData::yArray;
uint16_t *ItemData::nextArray;
uint8_t *ItemData::zArray;
uint16_t *ItemData::typeArray;
uint16_t *ItemData::statusArray;
TypeObject GlobalTypes;
TypeObject::TypeObject(void) {}

// colbuf.cpp is linked for volumeFlags and surfaceFlags, which check calls; its area scans,
// which need a whole item finder, are never called here.
void AreaItemFinder::init(uint16_t, uint16_t, uint16_t, uint16_t, char *, uint16_t)
{
	Fatal("AreaItemFinder::init is not in the test");
}

// MOTCHECK: MotionTracker::collision is another module's; here it only writes down each call,
// as the original's stub does, so that the two can be compared.
static uint16_t collisionLog[5 * 16];
static int collisionCount;

void MotionTracker::collision(uint16_t item, int16_t dx, int16_t dy, int16_t dz, uint8_t hit)
{
	if (collisionCount < 16)
	{
		uint16_t *e = collisionLog + 5 * collisionCount;
		e[0] = item;
		e[1] = dx;
		e[2] = dy;
		e[3] = dz;
		e[4] = hit;
	}
	collisionCount++;
}

void AreaItemFinder::gotoNextList(void)
{
	referent = curX;
	curX = curY;
	curY = 0;
}

uint8_t ItemFinder::meetsSearchCriteria(void) { return (uint8_t)referent & criteria[0]; }
Boolean AreaItemFinder::callInArea(void) { return inArea(); }

// CACHENOD.ASM's routines read and write these (cache.cpp and handler.cpp own them in the
// game).
CacheNodePtr CacheNodePtr::cache(0);
CacheNodePtr CacheNodePtr::blockRoot(0);
CacheNodePtr CacheNodePtr::freeRoot(0);
CacheNodePtr CacheNodePtr::largestFreeNode(0);
int32_t CacheNodePtr::freeBytes = 0;
uint32_t *CacheHandler::handles;

#define CATCH_FATAL(ret) \
	fatalCalled = 0; \
	if (setjmp(fatalJump)) \
		return ret;

extern "C" {

int shim_FatalCalled(void) { return fatalCalled; }

// RANDINT.ASM
int16_t shim_RandInt(void) { return RandInt(); }
int16_t shim_Ultima5Random(int16_t a, int16_t b) { return Ultima5Random(a, b); }
void shim_SetRandomSeed(int32_t s) { SetRandomSeed(s); }
int32_t shim_GetRandomSeed(void) { return GetRandomSeed(); }
int16_t shim_PseudoRandom(int16_t n) { return PseudoRandom(n); }

// COLLIDE.ASM: the four words the DOS callers pushed, as the two Points the port takes.
int16_t shim_Collision(const uint8_t *frame, int16_t ox, int16_t oy, int16_t x, int16_t y)
{
	Point origin, at;

	origin.f_00 = ox;
	origin.f_02 = oy;
	at.f_00 = x;
	at.f_02 = y;
	return Collision((const SKIPFRAME *)frame, origin, at);
}

// The viewport modules. Two viewports, set up field by field (no constructor runs, so
// nothing is allocated or freed): each one's pixels and row table belong to the test.
alignas(Vport) static unsigned char vpRaw[2][sizeof(Vport)];

static Vport *vp(int i)
{
	return (Vport *)vpRaw[i];
}

void shim_SetVport(int i, uint8_t *mem, uint16_t *ytable, int16_t x1, int16_t y1, int16_t x2,
	int16_t y2)
{
	Vport *v = vp(i);

	v->mem = mem;
	v->graphicYtable.index = ytable;
	v->rect.f_00 = x1;
	v->rect.f_02 = y1;
	v->rect.f_04 = x2;
	v->rect.f_06 = y2;
}

// VDPUTPIX.ASM, VDBOX.ASM, VDRECT.ASM, VDLINE.ASM, CLRVPT.ASM: viewport 0.
int16_t shim_PutPixel(int16_t x, int16_t y, uint8_t c) { return PutPixel(vp(0), x, y, c); }
void shim_DrawBox(int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint8_t c) { DrawBox(vp(0), x1, y1, x2, y2, c); }
void shim_DrawRectangle(int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint8_t c) { DrawRectangle(vp(0), x1, y1, x2, y2, c); }
void shim_DrawLine(int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint8_t c) { DrawLine(vp(0), x1, y1, x2, y2, c); }
void shim_ClearViewport(uint8_t c) { ClearViewport(vp(0), c); }

// CPYVPT.ASM: viewport 1 from viewport 0.
void shim_CopyViewport(void) { CopyViewport(vp(1), vp(0)); }

// MSUP.ASM and the rest: viewport 0.
void shim_MoveScreenUp(int16_t dy) { MoveScreenUp(vp(0), dy); }
void shim_MoveScreenDown(int16_t dy) { MoveScreenDown(vp(0), dy); }
void shim_MoveScreenLeft(int16_t dx) { MoveScreenLeft(vp(0), dx); }
void shim_MoveScreenRight(int16_t dx) { MoveScreenRight(vp(0), dx); }
void shim_MoveScreenUpLeft(int16_t dx, int16_t dy) { MoveScreenUpLeft(vp(0), dx, dy); }
void shim_MoveScreenUpRight(int16_t dx, int16_t dy) { MoveScreenUpRight(vp(0), dx, dy); }
void shim_MoveScreenDownLeft(int16_t dx, int16_t dy) { MoveScreenDownLeft(vp(0), dx, dy); }
void shim_MoveScreenDownRight(int16_t dx, int16_t dy) { MoveScreenDownRight(vp(0), dx, dy); }

// The skip drawers (SKIPDRAW.ASM, SDXF.ASM, SDDXF.ASM, FLIPSKIP.ASM, SDFXF.ASM, SDFDXF.ASM)
// and SCALE.ASM: viewport 0. table is the remap (256 bytes) or mix (64 KB) table.
int16_t shim_SkipDraw(int16_t x, int16_t y, const uint8_t *f) { CATCH_FATAL(0) return SkipDraw(vp(0), x, y, (const SKIPFRAME *)f); }
int16_t shim_FlipSkipDraw(int16_t x, int16_t y, const uint8_t *f) { CATCH_FATAL(0) return FlipSkipDraw(vp(0), x, y, (const SKIPFRAME *)f); }
int16_t shim_SkipTransformDraw(int16_t x, int16_t y, const uint8_t *f, const uint8_t *t) { CATCH_FATAL(0) return SkipTransformDraw(vp(0), x, y, (const SKIPFRAME *)f, t); }
int16_t shim_FlipSkipTransformDraw(int16_t x, int16_t y, const uint8_t *f, const uint8_t *t) { CATCH_FATAL(0) return FlipSkipTransformDraw(vp(0), x, y, (const SKIPFRAME *)f, t); }
int16_t shim_SkipDoubleTransformDraw(int16_t x, int16_t y, const uint8_t *f, const uint8_t *t) { CATCH_FATAL(0) return SkipDoubleTransformDraw(vp(0), x, y, (const SKIPFRAME *)f, t); }
int16_t shim_FlipSkipDoubleTransformDraw(int16_t x, int16_t y, const uint8_t *f, const uint8_t *t) { CATCH_FATAL(0) return FlipSkipDoubleTransformDraw(vp(0), x, y, (const SKIPFRAME *)f, t); }
void shim_scale(int16_t x1, int16_t y1, int16_t x2, int16_t y2, const uint8_t *f) { CATCH_FATAL() scale(vp(0), x1, y1, x2, y2, (const SKIPFRAME *)f); }

// CPYVD.ASM: screen is viewport 0's pixels, image viewport 1's (at an offset), table any.
void shim_ClearScreenOnly(int16_t c) { ClearScreenOnly(vp(0)->mem, c); }
void shim_ClearAnyScreenOnly(uint8_t c) { ClearAnyScreenOnly(vp(0)->mem, c); }
void shim_SlamScreen(uint16_t off) { SlamScreen(vp(0)->mem, vp(1)->mem + off); }
void shim_SlamWordScreen(uint16_t off) { SlamWordScreen(vp(0)->mem, vp(1)->mem + off); }
void shim_SlamClearScreenOnly(void) { SlamClearScreenOnly(); }
void shim_TransformScreen(uint8_t *table) { TransformScreen(vp(0)->mem, table); }

// AREAFIND.ASM: a finder laid out as in DOS, and the item arrays.
void shim_SetItemArrays(uint16_t *x, uint16_t *y, uint16_t *next)
{
	ItemData::xArray = x;
	ItemData::yArray = y;
	ItemData::nextArray = next;
}
uint8_t shim_AreaInArea(uint8_t *finder) { return ((AreaItemFinder *)finder)->inArea(); }
void shim_AreaFindNext(uint8_t *finder) { ((AreaItemFinder *)finder)->findNext(); }

// CACHENOD.ASM: the cache block and the roots, then one routine by its number in
// asm_diff.py's CACHE_ROUTINES, on the node at offset node with arg (a node or a number).
void shim_CacheSet(uint8_t *mem, uint32_t cache, uint32_t block, uint32_t freeRoot,
	uint32_t largest, int32_t freeBytes)
{
	CacheNodePtr::memBase = mem;
	CacheNodePtr::cache.offset = cache;
	CacheNodePtr::blockRoot.offset = block;
	CacheNodePtr::freeRoot.offset = freeRoot;
	CacheNodePtr::largestFreeNode.offset = largest;
	CacheNodePtr::freeBytes = freeBytes;
}

void shim_CacheRoots(uint32_t *out)
{
	out[0] = CacheNodePtr::cache.offset;
	out[1] = CacheNodePtr::blockRoot.offset;
	out[2] = CacheNodePtr::freeRoot.offset;
	out[3] = CacheNodePtr::largestFreeNode.offset;
	out[4] = (uint32_t)CacheNodePtr::freeBytes;
}

int32_t shim_CacheCall(int which, uint32_t node, uint32_t arg)
{
	CacheNodePtr n(node), a(arg);

	switch (which)
	{
	case 0: n.freeSpaceToBlockMru(); return 0;
	case 1: n.makeMru(); return 0;
	case 2: return (uint16_t)n.unlinkFromMruThread();
	case 3: n.unlinkFromBlockThread(); return 0;
	case 4: n.blockThreadInsertAfter(a); return 0;
	case 5: n.mruThreadReplace(a); return 0;
	case 6: n.addToFreeChain(); return 0;
	case 7: n.setMergeLink(a); return 0;
	case 8: n.reset(a); return 0;
	case 9: n.shiftUpSet(a); return 0;
	case 10: CacheNodePtr::setDummyNodes(); return 0;
	case 11: return n.getSum();
	case 12: return n.getSize();
	case 13: return n.getLess();
	case 14: return n.getMore();
	case 15: return n.getNext();
	case 16: return n.getPrev();
	case 17: return (uint16_t)n.getHandle();
	case 18: return n.getSizeDiff();
	case 19: return (uint16_t)n.getType();
	case 20: n.setSize((int32_t)arg); return 0;
	case 21: n.setSum((int32_t)arg); return 0;
	case 22: n.setNext(a); return 0;
	case 23: n.setPrev(a); return 0;
	case 24: n.setType((CacheNodeType)(uint16_t)arg); return 0;
	case 25: n.setSizeDiff((uint8_t)arg); return 0;
	case 26: n.setHandle((uint16_t)arg); return 0;
	case 27: n.shiftFreeBlock((int32_t)arg); return 0;
	}
	return -1;
}


// MOTCHECK. tracker: the first bytes of a MotionTracker, up to blocked, as the original lays it out (the port's
// ends in a pointer, which check never touches); mflags: a MotionTrackerInternalFlags.
// Returns how many times collision was called, its arguments in log (5 words a call).
int shim_MotCheck(uint8_t *tracker, uint8_t *mflags, uint16_t item, uint16_t *x, uint16_t *y,
                  uint8_t *z, uint16_t *type, uint16_t *status, uint8_t *typeFlags, uint16_t *log)
{
	ItemData::xArray = x;
	ItemData::yArray = y;
	ItemData::zArray = z;
	ItemData::typeArray = type;
	ItemData::statusArray = status;
	GlobalTypes.typeFlags = (TypeFlag *)typeFlags;
	CATCH_FATAL(-1)
	alignas(MotionTracker) uint8_t raw[sizeof(MotionTracker)] = {};
	MotionTracker &t = *(MotionTracker *)raw;
	memcpy(&t, tracker, offsetof(MotionTracker, blocked) + 2);
	collisionCount = 0;
	t.check(item, *(MotionTrackerInternalFlags *)mflags);
	memcpy(tracker, &t, offsetof(MotionTracker, blocked) + 2);
	memcpy(log, collisionLog, sizeof collisionLog);
	return collisionCount;
}

}
