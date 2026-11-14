// CPYVPT: the port's game/u8/cpyvpt.cpp (linked as its own object). Draw family.
// Two Vports; the fuzzer may give both the same pixel buffer (one segment, overlapping rows).
#include "draw_vport.h"
#include "fuzzhost.h"

FZ_EXPORT void fz_CopyViewport(const uint8_t *dest, uint16_t *dest_ytable, uint8_t *dest_pixels, const uint8_t *src,
                               uint16_t *src_ytable, uint8_t *src_pixels)
{
	DosVport d, s;
	CopyViewport(d.build(dest, dest_pixels, dest_ytable), s.build(src, src_pixels, src_ytable));
}
