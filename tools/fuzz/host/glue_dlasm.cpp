// DLASM: the port's game/u8/dlasm.cpp (included, compiled as it is).
//
// Nodes and edges: the port names them by slot number in DisplayListNode::buffer and
// DisplayListEdge::buffer (dlist.h), DOS by offset in their segments; nodes carry an 8-byte
// vtable pointer in the port. gen_world.py converts between the layouts (DlNodes, DlEdges)
// from one field list, with the port's offsets taken from here (fz_dl_offset) and the vtable
// pointers of the two node classes below (fz_dl_vptr), whose draw() is the stub of
// DL_ItemNode::draw and DL_ShadowSquareNode::draw (dlitem.cpp and dlist.cpp are not linked).
//
// Stubs (stubs.py): DisplayList::draw(uint16_t) and DisplayList::sort(uint16_t, uint16_t)
// (dlist.cpp), trace (error.cpp), the two draw() overrides. The statics dlasm.cpp uses are
// defined here as storage (dlist.cpp, camera.cpp, basecam.cpp are not linked); the targets
// set and compare them as globals.
#include <stddef.h>
#include <string.h>

#include "dlasm.cpp"

#include "fuzzhost.h"
#include "fzstubs.h"
#include "glue_world.h"

static_assert(sizeof(DisplayListEdge) == 12, "DisplayListEdge keeps the DOS layout (12 bytes)");

char *DisplayListNode::buffer = 0;
const size_t DisplayListNode::slot = (sizeof(DL_ItemNode) + sizeof(void *) - 1) & ~(sizeof(void *) - 1);	// as dlist.cpp
char *DisplayListEdge::buffer = 0;
uint8_t DisplayList::animating;
uint32_t *DisplayList::animatingitem;
uint32_t *DisplayList::newitem;
DisplayListQueue DisplayList::_waiting_queue;
DisplayListQueue DisplayList::_drawing_queue;
int16_t DisplayList::clip_l, DisplayList::clip_t, DisplayList::clip_r, DisplayList::clip_b;
int16_t Camera::_h, Camera::_v;
uint8_t BaseCamera::needSlam;
int16_t ShadowSquareLC, ShadowSquareTC;
uint16_t ShadowSquare[SQUARE_ROWS][SQUARE_COLS];

FZ_GLOBAL(dl_waiting, DisplayList::_waiting_queue);
FZ_GLOBAL(dl_drawing, DisplayList::_drawing_queue);
FZ_GLOBAL(dl_animating, DisplayList::animating);
FZ_GLOBAL(dl_clip_l, DisplayList::clip_l);
FZ_GLOBAL(dl_clip_t, DisplayList::clip_t);
FZ_GLOBAL(dl_clip_r, DisplayList::clip_r);
FZ_GLOBAL(dl_clip_b, DisplayList::clip_b);
FZ_GLOBAL(camera_h, Camera::_h);
FZ_GLOBAL(camera_v, Camera::_v);
FZ_GLOBAL(dl_needSlam, BaseCamera::needSlam);
FZ_GLOBAL(dl_squareLC, ShadowSquareLC);
FZ_GLOBAL(dl_squareTC, ShadowSquareTC);
FZ_GLOBAL(dl_squares, ShadowSquare);

// DisplayListNode's out-of-line members (dlist.cpp, not linked): the constructor runs only
// for the two prototypes below; compare is never called (DL_ItemNode::compare is, by name).
DisplayListNode::DisplayListNode(void)
{
	markNext = next = prev = above = below = 0;
	flags = 0;
}

int16_t DisplayListNode::compare(uint16_t)
{
	return 0;
}

class FzItemNode : public DisplayListNode
{
public:
	virtual void draw(void)
	{
		FzArg a[] = {fz_ptr(this)};
		fz_stub_call("DL_ItemNode::draw", 1, a);
	}
};

class FzSquareNode : public DisplayListNode
{
public:
	virtual void draw(void)
	{
		FzArg a[] = {fz_ptr(this)};
		fz_stub_call("DL_ShadowSquareNode::draw", 1, a);
	}
};

void DisplayList::draw(uint16_t n)
{
	FzArg a[] = {fz_val(n)};
	fz_stub_call("DisplayList::draw(n)", 1, a);
}

char DisplayList::sort(uint16_t n, uint16_t other)
{
	FzArg a[] = {fz_val(n), fz_val(other)};
	return (char)fz_stub_call("DisplayList::sort(n, other)", 2, a);
}

void trace(TraceLevel level, char *msg, ...)
{
	FzArg a[] = {fz_val((uint16_t)level), fz_ptr(msg)};
	fz_stub_call("trace", 2, a);
}

// The layout gen_world.py converts to: offsets of the node fields by name, the slot size,
// and the vtable pointer of each node class (1: item, 2: shadow square).
#define FIELD(cls, f) {#f, offsetof(cls, f)}
FZ_EXPORT int fz_dl_offset(const char *name)
{
	static const struct { const char *name; size_t off; } fields[] = {
		FIELD(DisplayListNode, markNext), FIELD(DisplayListNode, next), FIELD(DisplayListNode, prev),
		FIELD(DisplayListNode, above), FIELD(DisplayListNode, below),
		{"left", offsetof(DisplayListNode, area) + offsetof(ScreenArea, left)},
		{"top", offsetof(DisplayListNode, area) + offsetof(ScreenArea, top)},
		{"right", offsetof(DisplayListNode, area) + offsetof(ScreenArea, right)},
		{"bottom", offsetof(DisplayListNode, area) + offsetof(ScreenArea, bottom)},
		FIELD(DisplayListNode, flags),
		FIELD(DL_ItemNode, referent), FIELD(DL_ItemNode, screenX), FIELD(DL_ItemNode, screenY),
		FIELD(DL_ItemNode, x), FIELD(DL_ItemNode, y), FIELD(DL_ItemNode, z),
		FIELD(DL_ItemNode, xd), FIELD(DL_ItemNode, yd), FIELD(DL_ItemNode, zd),
	};
	for (auto &f : fields)
		if (!strcmp(f.name, name))
			return (int)f.off;
	return -1;
}
#undef FIELD

FZ_EXPORT int fz_dl_slot(void)
{
	return (int)DisplayListNode::slot;
}

FZ_EXPORT uint64_t fz_dl_vptr(int kind)
{
	static FzItemNode item;
	static FzSquareNode square;
	uint64_t v = 0;
	memcpy(&v, kind == 1 ? (void *)&item : (void *)&square, sizeof(void *));
	return v;
}

static void dl_blocks(uint8_t *nodes, uint8_t *edges)
{
	DisplayListNode::buffer = (char *)nodes;
	DisplayListEdge::buffer = (char *)edges;
}

FZ_EXPORT uint16_t fz_dl_remove_head(uint8_t *nodes, uint8_t *edges, uint8_t *queue)
{
	dl_blocks(nodes, edges);
	return ((DisplayListQueue *)queue)->remove_head();
}

FZ_EXPORT void fz_dl_add_tail(uint8_t *nodes, uint8_t *edges, uint8_t *queue, uint16_t n)
{
	dl_blocks(nodes, edges);
	((DisplayListQueue *)queue)->add_tail(n);
}

FZ_EXPORT void fz_dl_draw(uint8_t *nodes, uint8_t *edges)
{
	dl_blocks(nodes, edges);
	DisplayList::draw();
}

FZ_EXPORT uint8_t fz_dl_sort(uint8_t *nodes, uint8_t *edges, uint16_t n)
{
	dl_blocks(nodes, edges);
	return DisplayList::sort(n);
}

FZ_EXPORT void fz_dl_checkNewItems(uint8_t *newitem, uint8_t *animating, uint16_t *x, uint16_t *y, uint8_t *z,
                                   uint16_t *type, uint16_t *status, uint8_t *typeflags)
{
	fz_set_items(x, y, z, type, status, 0);
	GlobalTypes.typeFlags = (TypeFlag *)typeflags;
	DisplayList::newitem = (uint32_t *)newitem;
	DisplayList::animatingitem = (uint32_t *)animating;
	DisplayList::checkNewItems();
}

FZ_EXPORT int16_t fz_dl_compare(uint8_t *self, uint8_t *nodes, uint8_t *edges, uint16_t other, uint16_t *x, uint16_t *y,
                                uint8_t *z, uint16_t *type, uint16_t *status, uint8_t *typeflags)
{
	dl_blocks(nodes, edges);
	fz_set_items(x, y, z, type, status, 0);
	GlobalTypes.typeFlags = (TypeFlag *)typeflags;
	return ((DL_ItemNode *)self)->DL_ItemNode::compare(other);
}
