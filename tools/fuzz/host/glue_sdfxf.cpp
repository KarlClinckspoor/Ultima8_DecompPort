// SDFXF: the port's game/u8/sdfxf.cpp (linked as its own object). Draw family.
#include "draw_vport.h"
#include "skipdraw.h"
#include "fuzzhost.h"

FZ_EXPORT int16_t fz_FlipSkipTransformDraw(const uint8_t *vport, uint16_t *ytable, uint8_t *pixels, int16_t x,
                                           int16_t y, const uint8_t *frame, const uint8_t *remap)
{
	DosVport v;
	return FlipSkipTransformDraw(v.build(vport, pixels, ytable), x, y, (const SKIPFRAME *)frame, remap);
}
