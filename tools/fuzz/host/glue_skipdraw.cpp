// SKIPDRAW: the port's game/u8/skipdraw.cpp (linked as its own object). Draw family.
// frame: the frame's bytes as the game stores them (SKIPDRAW.INC); the port reads that layout.
#include "draw_vport.h"
#include "skipdraw.h"
#include "fuzzhost.h"

FZ_EXPORT int16_t fz_SkipDraw(const uint8_t *vport, uint16_t *ytable, uint8_t *pixels, int16_t x, int16_t y,
                              const uint8_t *frame)
{
	DosVport v;
	return SkipDraw(v.build(vport, pixels, ytable), x, y, (const SKIPFRAME *)frame);
}
