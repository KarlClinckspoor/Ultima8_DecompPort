// Test shim for tests/asm_diff.py: the port's C++ rewrites of U8.EXE's assembly modules,
// called through ctypes. Built into one shared library with the modules under test; each
// entry here takes plain integers and pointers so that Python can call it without
// knowing the port's types.
#include "u8port.h"

#include "randint.h"
#include "crect.h"
#include "skipdraw.h"
#include "cvport.h"
#include "mvscrn.h"
#include "ferror.h"

#include <csetjmp>

int16_t Collision(const SKIPFRAME *frame, Point origin, Point at);
int16_t PutPixel(Vport *, int16_t, int16_t, uint8_t);

// Inline in the shared headers, as in the game's own files.
U8_INLINE Point::Point(void) {}

// Where the original stopped the game (a divide error, a broken stack) the port calls Fatal.
// Here Fatal goes back to the shim entry that was running, which reports it.
static jmp_buf fatalJump;
static int fatalCalled;

void Fatal(const char *, ...)
{
	fatalCalled = 1;
	longjmp(fatalJump, 1);
}

#define CATCH_FATAL(ret) \
	fatalCalled = 0; \
	if (setjmp(fatalJump)) \
		return ret;

extern "C" {

int shim_FatalCalled(void) { return fatalCalled; }

// RANDINT.ASM
int16_t shim_RandInt(void) { return RandInt(); }
int16_t shim_Ultima5Random(int16_t a, int16_t b) { return Ultima5Random(a, b); }
void shim_SetRandomSeed(int32_t s) { SetRandomSeed(s); }
int32_t shim_GetRandomSeed(void) { return GetRandomSeed(); }
int16_t shim_PseudoRandom(int16_t n) { return PseudoRandom(n); }

// COLLIDE.ASM: the four words the DOS callers pushed, as the two Points the port takes.
int16_t shim_Collision(const uint8_t *frame, int16_t ox, int16_t oy, int16_t x, int16_t y)
{
	Point origin, at;

	origin.f_00 = ox;
	origin.f_02 = oy;
	at.f_00 = x;
	at.f_02 = y;
	return Collision((const SKIPFRAME *)frame, origin, at);
}

// The viewport modules. Two viewports, set up field by field (no constructor runs, so
// nothing is allocated or freed): each one's pixels and row table belong to the test.
alignas(Vport) static unsigned char vpRaw[2][sizeof(Vport)];

static Vport *vp(int i)
{
	return (Vport *)vpRaw[i];
}

void shim_SetVport(int i, uint8_t *mem, uint16_t *ytable, int16_t x1, int16_t y1, int16_t x2,
	int16_t y2)
{
	Vport *v = vp(i);

	v->mem = mem;
	v->graphicYtable.index = ytable;
	v->rect.f_00 = x1;
	v->rect.f_02 = y1;
	v->rect.f_04 = x2;
	v->rect.f_06 = y2;
}

// VDPUTPIX.ASM, VDBOX.ASM, VDRECT.ASM, VDLINE.ASM, CLRVPT.ASM: viewport 0.
int16_t shim_PutPixel(int16_t x, int16_t y, uint8_t c) { return PutPixel(vp(0), x, y, c); }
void shim_DrawBox(int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint8_t c) { DrawBox(vp(0), x1, y1, x2, y2, c); }
void shim_DrawRectangle(int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint8_t c) { DrawRectangle(vp(0), x1, y1, x2, y2, c); }
void shim_DrawLine(int16_t x1, int16_t y1, int16_t x2, int16_t y2, uint8_t c) { DrawLine(vp(0), x1, y1, x2, y2, c); }
void shim_ClearViewport(uint8_t c) { ClearViewport(vp(0), c); }

// CPYVPT.ASM: viewport 1 from viewport 0.
void shim_CopyViewport(void) { CopyViewport(vp(1), vp(0)); }

// MSUP.ASM and the rest: viewport 0.
void shim_MoveScreenUp(int16_t dy) { MoveScreenUp(vp(0), dy); }
void shim_MoveScreenDown(int16_t dy) { MoveScreenDown(vp(0), dy); }
void shim_MoveScreenLeft(int16_t dx) { MoveScreenLeft(vp(0), dx); }
void shim_MoveScreenRight(int16_t dx) { MoveScreenRight(vp(0), dx); }
void shim_MoveScreenUpLeft(int16_t dx, int16_t dy) { MoveScreenUpLeft(vp(0), dx, dy); }
void shim_MoveScreenUpRight(int16_t dx, int16_t dy) { MoveScreenUpRight(vp(0), dx, dy); }
void shim_MoveScreenDownLeft(int16_t dx, int16_t dy) { MoveScreenDownLeft(vp(0), dx, dy); }
void shim_MoveScreenDownRight(int16_t dx, int16_t dy) { MoveScreenDownRight(vp(0), dx, dy); }

// The skip drawers (SKIPDRAW.ASM, SDXF.ASM, SDDXF.ASM, FLIPSKIP.ASM, SDFXF.ASM, SDFDXF.ASM)
// and SCALE.ASM: viewport 0. table is the remap (256 bytes) or mix (64 KB) table.
int16_t shim_SkipDraw(int16_t x, int16_t y, const uint8_t *f) { CATCH_FATAL(0) return SkipDraw(vp(0), x, y, (const SKIPFRAME *)f); }
int16_t shim_FlipSkipDraw(int16_t x, int16_t y, const uint8_t *f) { CATCH_FATAL(0) return FlipSkipDraw(vp(0), x, y, (const SKIPFRAME *)f); }
int16_t shim_SkipTransformDraw(int16_t x, int16_t y, const uint8_t *f, const uint8_t *t) { CATCH_FATAL(0) return SkipTransformDraw(vp(0), x, y, (const SKIPFRAME *)f, t); }
int16_t shim_FlipSkipTransformDraw(int16_t x, int16_t y, const uint8_t *f, const uint8_t *t) { CATCH_FATAL(0) return FlipSkipTransformDraw(vp(0), x, y, (const SKIPFRAME *)f, t); }
int16_t shim_SkipDoubleTransformDraw(int16_t x, int16_t y, const uint8_t *f, const uint8_t *t) { CATCH_FATAL(0) return SkipDoubleTransformDraw(vp(0), x, y, (const SKIPFRAME *)f, t); }
int16_t shim_FlipSkipDoubleTransformDraw(int16_t x, int16_t y, const uint8_t *f, const uint8_t *t) { CATCH_FATAL(0) return FlipSkipDoubleTransformDraw(vp(0), x, y, (const SKIPFRAME *)f, t); }
void shim_scale(int16_t x1, int16_t y1, int16_t x2, int16_t y2, const uint8_t *f) { CATCH_FATAL() scale(vp(0), x1, y1, x2, y2, (const SKIPFRAME *)f); }

}
