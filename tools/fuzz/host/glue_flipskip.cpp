// FLIPSKIP: the port's game/u8/flipskip.cpp (linked as its own object). Draw family.
#include "draw_vport.h"
#include "skipdraw.h"
#include "fuzzhost.h"

FZ_EXPORT int16_t fz_FlipSkipDraw(const uint8_t *vport, uint16_t *ytable, uint8_t *pixels, int16_t x, int16_t y,
                                  const uint8_t *frame)
{
	DosVport v;
	return FlipSkipDraw(v.build(vport, pixels, ytable), x, y, (const SKIPFRAME *)frame);
}
