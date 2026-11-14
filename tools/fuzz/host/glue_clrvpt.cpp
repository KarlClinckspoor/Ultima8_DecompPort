// CLRVPT: the port's game/u8/clrvpt.cpp (linked as its own object). Draw family.
#include "draw_vport.h"
#include "fuzzhost.h"

FZ_EXPORT void fz_ClearViewport(const uint8_t *vport, uint16_t *ytable, uint8_t *pixels, uint8_t color)
{
	DosVport v;
	ClearViewport(v.build(vport, pixels, ytable), color);
}
