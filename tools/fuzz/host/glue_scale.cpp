// SCALE: the port's game/u8/scale.cpp, included (its lineBuffer is a file-scope static, and the
// fuzzer compares it with SCALE.ASM's DGROUP:2B52h). Draw family. scale.cpp is not in
// FUZZ_PORT_SOURCES.
//
// DOS reserved 324 bytes for lineBuffer; the port's is 64K (scale.cpp says why). The fuzzer
// sees the port's first 324 bytes (scale_lineBuffer), all that DOS has.
// The port calls Fatal for an empty target rectangle (DOS: #DE in `div`): see draw_fatal.h.
#include "scale.cpp"

#include "draw_fatal.h"
#include "draw_vport.h"
#include "fuzzhost.h"

static uint8_t (&lineBuffer324)[324] = *(uint8_t (*)[324])lineBuffer;
FZ_GLOBAL(scale_lineBuffer, lineBuffer324);

FZ_EXPORT void fz_scale(const uint8_t *vport, uint8_t *pixels, int16_t x1, int16_t y1, int16_t x2, int16_t y2,
                        const uint8_t *frame)
{
	DosVport v;
	DRAW_FATAL_GUARD()
	scale(v.build(vport, pixels, nullptr), x1, y1, x2, y2, (const SKIPFRAME *)frame);
	DRAW_FATAL_DONE();
}
