// msup.cpp: replaces MSUP.ASM.
// Scrolls a viewport's picture up.
#include "asmdraw.h"

// void MoveScreenUp(Vport *vp, int dy)
// Moves the picture dy pixels up as one forward block copy.
// Rows are taken to be one viewport width apart, starting at the first row offset.
void MoveScreenUp(Vport *vp, int16_t yShift)
{
	uint8_t *mem = VpMem(vp);
	uint16_t width = vp->rect.f_04 - vp->rect.f_00 + 1;
	uint16_t height = vp->rect.f_06 - vp->rect.f_02 + 1;

	// di = top row, si = yShift rows below it.
	uint16_t di = vp->graphicYtable.index[0];
	uint16_t si = di + Mul16(yShift, width);
	uint16_t bytes = Mul16(width, height - yShift);

	// The odd byte first, then words.
	SegMovs(mem, di, mem, si, bytes & 1, 1, false);
	SegMovs(mem, di, mem, si, bytes >> 1, 2, false);
}
