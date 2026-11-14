// TMSVRECT: the port's game/u8/tmsvrect.cpp (linked as its own object). Draw family.
// rect: the 8 DOS bytes of a Rect (RECT.INC: x1, y1, x2, y2), the port's layout too (Rect's
// constructors are not linked; the routine reads the members only).
#include "draw_vport.h"
#include "crect.h"
#include "fuzzhost.h"

void SaveRect(Vport *, void *, Rect *);

FZ_EXPORT void fz_SaveRect(const uint8_t *vport, uint16_t *ytable, uint8_t *pixels, uint8_t *buffer, uint8_t *rect)
{
	DosVport v;
	SaveRect(v.build(vport, pixels, ytable), buffer, (Rect *)rect);
}
