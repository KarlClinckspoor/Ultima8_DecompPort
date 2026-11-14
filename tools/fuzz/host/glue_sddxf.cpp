// SDDXF: the port's game/u8/sddxf.cpp (linked as its own object). Draw family.
// mix: the blend table (mix[s], then 255 rows of 256), read as far as index FEFFh.
#include "draw_vport.h"
#include "skipdraw.h"
#include "fuzzhost.h"

FZ_EXPORT int16_t fz_SkipDoubleTransformDraw(const uint8_t *vport, uint16_t *ytable, uint8_t *pixels, int16_t x,
                                             int16_t y, const uint8_t *frame, const uint8_t *mix)
{
	DosVport v;
	return SkipDoubleTransformDraw(v.build(vport, pixels, ytable), x, y, (const SKIPFRAME *)frame, mix);
}
