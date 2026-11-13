// VDPUTPIX: the port's game/u8/vdputpix.cpp (linked as its own object).
//
// The assembly takes a far pointer to a Vport in the DOS layout (VPORT.INC: vpSeg, the pixel
// selector; vpYTable, a far pointer to the row offsets; vpYTableFlag; the clip rectangle
// x1, y1, x2, y2). The port's Vport holds host pointers instead, so the glue builds one from
// the same bytes: mem is the pixel buffer, graphicYtable.index the row table.
#include <string.h>

#include "u8port.h"
#include "cvport.h"

#include "fuzzhost.h"

int16_t PutPixel(Vport *, int16_t, int16_t, uint8_t);

// Vport's methods (constructor included) live in cvport.cpp, which this host does not link;
// the routine reads only the data members, so the glue lays one out in raw storage.
static Vport *vport_from_dos(void *storage, const uint8_t *dos, uint8_t *pixels, uint16_t *ytable)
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

// vport: the 15 bytes of the DOS Vport (its selector and far pointer fields are ignored; the
// fuzzer passes the buffers they name); ytable: the row table; pixels: the pixel segment (64K).
FZ_EXPORT int16_t fz_PutPixel(const uint8_t *vport, uint16_t *ytable, uint8_t *pixels, int16_t x, int16_t y,
                              uint8_t color)
{
	alignas(Vport) unsigned char storage[sizeof(Vport)];
	return PutPixel(vport_from_dos(storage, vport, pixels, ytable), x, y, color);
}
