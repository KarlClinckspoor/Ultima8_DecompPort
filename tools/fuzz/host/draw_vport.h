// The draw family's glue (glue_<module>.cpp for the draw modules): a port Vport built from the
// DOS bytes of one (VPORT.INC), as glue_vdputpix.cpp does for PutPixel.
//
// VPORT.INC: vpSeg (the pixel selector), vpYTable (far pointer to the row offsets),
// vpYTableFlag, the clip rectangle x1, y1, x2, y2 (15 bytes). The port's Vport holds host
// pointers instead: mem is the pixel buffer, graphicYtable.index the row table. Vport's methods
// (constructor included) live in cvport.cpp, which this host does not link; the routines read
// only the data members, so the glue lays one out in raw storage.
#ifndef FUZZ_DRAW_VPORT_H
#define FUZZ_DRAW_VPORT_H

#include <string.h>

#include "u8port.h"
#include "cvport.h"

#define DOS_VPORT_SIZE 15

struct DosVport
{
	alignas(Vport) unsigned char storage[sizeof(Vport)];

	// dos: the 15 DOS bytes (the selector and far pointer fields are ignored: the fuzzer passes
	// the buffers they name).
	Vport *build(const uint8_t *dos, uint8_t *pixels, uint16_t *ytable)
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
};

#endif
