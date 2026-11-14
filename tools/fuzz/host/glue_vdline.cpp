// VDLINE: the port's game/u8/vdline.cpp (linked as its own object). Draw family.
#include "draw_vport.h"
#include "fuzzhost.h"

FZ_EXPORT void fz_DrawLine(const uint8_t *vport, uint16_t *ytable, uint8_t *pixels, int16_t x1, int16_t y1, int16_t x2,
                           int16_t y2, uint8_t color)
{
	DosVport v;
	DrawLine(v.build(vport, pixels, ytable), x1, y1, x2, y2, color);
}
