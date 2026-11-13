// TMRSRECT: the port's game/u8/tmrsrect.cpp (linked as its own object). Draw family.
// rect: the 8 DOS bytes of a Rect, as in glue_tmsvrect.cpp.
#include "draw_vport.h"
#include "crect.h"
#include "fuzzhost.h"

void RestoreRect(Vport *, void *, Rect *);

FZ_EXPORT void fz_RestoreRect(const uint8_t *vport, uint16_t *ytable, uint8_t *pixels, uint8_t *buffer, uint8_t *rect)
{
	DosVport v;
	RestoreRect(v.build(vport, pixels, ytable), buffer, (Rect *)rect);
}
