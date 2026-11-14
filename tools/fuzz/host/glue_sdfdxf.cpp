// SDFDXF: the port's game/u8/sdfdxf.cpp (linked as its own object). Draw family.
// The port calls Fatal where SDFDXF.ASM breaks its own stack (see sdfdxf.cpp); draw_fatal.h
// turns that into draw_fatal = 1 and a return of -1 here (the DOS routine returns no value then).
#include "draw_vport.h"
#include "draw_fatal.h"
#include "skipdraw.h"
#include "fuzzhost.h"

FZ_EXPORT int16_t fz_FlipSkipDoubleTransformDraw(const uint8_t *vport, uint16_t *ytable, uint8_t *pixels, int16_t x,
                                                 int16_t y, const uint8_t *frame, const uint8_t *mix)
{
	DosVport v;
	DRAW_FATAL_GUARD(-1)
	int16_t r = FlipSkipDoubleTransformDraw(v.build(vport, pixels, ytable), x, y, (const SKIPFRAME *)frame, mix);
	DRAW_FATAL_DONE();
	return r;
}
