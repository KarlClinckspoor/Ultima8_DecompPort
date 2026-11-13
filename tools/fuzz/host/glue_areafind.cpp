// AREAFIND: the port's game/item/areafind.cpp (included, compiled as it is).
//
// The finder keeps its DOS layout in the port (itemfind.h: 50 bytes, no pointers), so the
// fuzzer's 50 bytes are the object itself. findNext's callees are stubs (stubs.py; the
// target's `stubs`): gotoNextList and meetsSearchCriteria (itemfind.cpp, not linked), and the
// virtual inArea of the two other classes, which DOS reaches through the vtable at the
// finder's word 2 (SurfaceItemFinder's and RecursiveAreaItemFinder's vtables in DGROUP point
// at those functions in segment 18h, which the harness gives a stub segment). For
// VT_AREA_ITEM_FINDER both sides call the real AreaItemFinder::inArea: DOS through the
// vtable, the port through callInArea.
#include "areafind.cpp"

#include "fuzzhost.h"
#include "fzstubs.h"
#include "glue_world.h"

static_assert(sizeof(AreaItemFinder) == 50, "AreaItemFinder keeps its DOS size");

void AreaItemFinder::gotoNextList(void)
{
	FzArg a[] = {fz_ptr(this)};
	fz_stub_call("AreaItemFinder::gotoNextList", 1, a);
}

uint8_t ItemFinder::meetsSearchCriteria(void)
{
	FzArg a[] = {fz_ptr(this)};
	return (uint8_t)fz_stub_call("ItemFinder::meetsSearchCriteria", 1, a);
}

Boolean SurfaceItemFinder::inArea(void)
{
	FzArg a[] = {fz_ptr(this)};
	return (Boolean)fz_stub_call("SurfaceItemFinder::inArea", 1, a);
}

Boolean RecursiveAreaItemFinder::inArea(void)
{
	FzArg a[] = {fz_ptr(this)};
	return (Boolean)fz_stub_call("RecursiveAreaItemFinder::inArea", 1, a);
}

// The virtual call of inArea(): itemfind.cpp's AreaItemFinder::callInArea, copied as it is
// (itemfind.cpp is not linked; this is the dispatch the port's findNext makes).
Boolean AreaItemFinder::callInArea(void)
{
	switch (vtable)
	{
	case VT_RECURSIVE_AREA_ITEM_FINDER:
		return static_cast<RecursiveAreaItemFinder *>(this)->RecursiveAreaItemFinder::inArea();
	case VT_SURFACE_ITEM_FINDER:
		return static_cast<SurfaceItemFinder *>(this)->SurfaceItemFinder::inArea();
	}
	return AreaItemFinder::inArea();
}

FZ_EXPORT uint8_t fz_AreaInArea(uint8_t *finder, uint16_t *x, uint16_t *y)
{
	fz_set_items(x, y, 0, 0, 0, 0);
	return ((AreaItemFinder *)finder)->inArea();
}

FZ_EXPORT void fz_AreaFindNext(uint8_t *finder, uint16_t *x, uint16_t *y, uint16_t *next)
{
	fz_set_items(x, y, 0, 0, 0, next);
	((AreaItemFinder *)finder)->findNext();
}
