// vdputpix.cpp: replaces VDPUTPIX.ASM.
// Plots one pixel in a viewport.
#include "asmdraw.h"

// int PutPixel(Vport far *vp, int x, int y, unsigned char color)
// Points outside the clip rectangle are skipped and return -1.
// A plotted point returns ax as the assembly left it: -1 with its low byte replaced by the
// colour. The game declares the colour as an int in one place and a char in another: its low byte counts.
int16_t PutPixel(Vport *vp, int16_t x, int16_t y, int16_t color)
{
	uint8_t *mem = VpMem(vp);
	if (y > vp->rect.f_06 || y < vp->rect.f_02 || x < vp->rect.f_00 || x > vp->rect.f_04)
		return -1;
	uint16_t di = vp->graphicYtable.index[y] + x;
	mem[di] = (uint8_t)color;
	return (int16_t)(0xFF00 | (uint8_t)color);
}
