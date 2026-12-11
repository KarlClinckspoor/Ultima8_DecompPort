// flags: -P -2 -O -Ob -Oe -Og -Oi -Ol -Om -Ov -Z -G -k- -d -r- -zCKERNEL_TEXT
// name: RPALLOC.C
// replay: only

// The replay build's operator new: every block it gives is zero-filled, as the port's operator
// new is calloc (ultima8-portable/game/port/u8port.cpp, "allocation"), so what the game reads
// before it writes (the item arrays' unused slots, fields a constructor leaves alone) is 0 on
// both sides instead of whatever the DOS heap held.
//
// Borland's own (CL.LIB's NEW and NEWF modules) is replaced as a whole: NEW defines
// operator new(unsigned) with _new_handler and set_new_handler, NEWF operator new(unsigned
// long) and refers to _new_handler. This module defines both operators and _new_handler, so
// neither library module is linked (nothing calls set_new_handler: it is "idle" in the retail
// map), and there is no duplicate symbol. Each operator is the library's, word for word in
// behaviour (size 0 is 1; malloc or farmalloc, calling _new_handler while it gives 0), plus
// the clearing.
//
// Covered: new and new[] of everything, the class operators that call ::operator new
// (Process::operator new, NewGump::operator new) and Borland's vector new (VNEWF calls
// operator new(unsigned long)). Not covered (the game's own CPROTMEM.C defines malloc,
// farmalloc and ProtMemoryManager::allocate, which a replay-only module cannot replace):
// direct malloc and farmalloc calls, Process::allocate and the shape cache's memBase. The
// DisplayListNode and DisplayListEdge operators hand out nodes from free lists on both sides.
//
// Segments (contract 6b): code in KERNEL_TEXT, one far pointer in DGROUP.

#include <alloc.h>
#include <mem.h>
#include <stddef.h>

extern "C" void (*_new_handler)(void);
void (*_new_handler)(void) = 0;

void *operator new(size_t size)
{
	void *p;

	if (size == 0)
		size = 1;
	while ((p = malloc(size)) == 0 && _new_handler != 0)
		_new_handler();
	if (p != 0)
		_fmemset(p, 0, size);
	return p;
}

// A block above 64 KB is not cleared (that would need the extender's tiled selectors); every
// new in source/ I found asks for less.
void far *operator new(unsigned long size)
{
	void far *p;

	if (size == 0)
		size = 1;
	while ((p = farmalloc(size)) == 0 && _new_handler != 0)
		_new_handler();
	if (p != 0 && size <= 0xFFFFUL)
		_fmemset(p, 0, (size_t) size);
	return p;
}
