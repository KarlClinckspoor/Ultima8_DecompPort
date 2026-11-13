// MSUP, MSDOWN, MSLEFT, MSRIGHT, MSUL, MSUR, MSDL, MSDR: the port's game/u8/ms*.cpp (linked
// as their own objects; host/CMakeLists.txt, the mouse and misc block).
//
// Each assembly routine takes a far pointer to a Vport in the DOS layout (VPORT.INC: vpSeg,
// the pixel selector; vpYTable, a far pointer to the row offsets; vpYTableFlag; the clip
// rectangle x1, y1, x2, y2) and a shift. The port's Vport holds host pointers instead, so the
// glue builds one from the same bytes, as glue_vdputpix.cpp does: mem is the pixel buffer
// (64K, the whole segment, so the port's 16-bit offsets wrap inside it as the selector's
// did), graphicYtable.index the row table (the routines read only its first entry).
#include <string.h>

#include "u8port.h"
#include "cvport.h"
#include "mvscrn.h"

#include "fuzzhost.h"

// Vport's methods live in cvport.cpp, which this host does not link; the routines read only
// the data members, so the glue lays one out in raw storage.
static Vport *ms_vport_from_dos(void *storage, const uint8_t *dos, uint8_t *pixels, uint16_t *ytable)
{
	Vport *vp = (Vport *)storage;
	memset(storage, 0, sizeof(Vport));
	vp->mem = pixels;
	vp->graphicYtable.index = ytable;
	vp->graphicYtable.f_04 = dos[6];
	memcpy(&vp->rect.f_00, dos + 7, 2);
	memcpy(&vp->rect.f_02, dos + 9, 2);
	memcpy(&vp->rect.f_04, dos + 11, 2);
	memcpy(&vp->rect.f_06, dos + 13, 2);
	return vp;
}

#define MS_ONE(name)                                                                                   \
	FZ_EXPORT void fz_##name(const uint8_t *vport, uint16_t *ytable, uint8_t *pixels, int16_t shift)  \
	{                                                                                                  \
		alignas(Vport) unsigned char storage[sizeof(Vport)];                                           \
		name(ms_vport_from_dos(storage, vport, pixels, ytable), shift);                               \
	}

#define MS_TWO(name)                                                                                   \
	FZ_EXPORT void fz_##name(const uint8_t *vport, uint16_t *ytable, uint8_t *pixels, int16_t xShift, \
	                         int16_t yShift)                                                           \
	{                                                                                                  \
		alignas(Vport) unsigned char storage[sizeof(Vport)];                                           \
		name(ms_vport_from_dos(storage, vport, pixels, ytable), xShift, yShift);                      \
	}

MS_ONE(MoveScreenUp)
MS_ONE(MoveScreenDown)
MS_ONE(MoveScreenLeft)
MS_ONE(MoveScreenRight)
MS_TWO(MoveScreenUpLeft)
MS_TWO(MoveScreenUpRight)
MS_TWO(MoveScreenDownLeft)
MS_TWO(MoveScreenDownRight)
