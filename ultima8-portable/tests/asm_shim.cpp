// Test shim for tests/asm_diff.py: the port's C++ rewrites of U8.EXE's assembly modules,
// called through ctypes. Built into one shared library with the modules under test; each
// entry here takes plain integers and pointers so that Python can call it without
// knowing the port's types.
#include "u8port.h"

#include "randint.h"
#include "crect.h"
#include "skipdraw.h"

int16_t Collision(const SKIPFRAME *frame, Point origin, Point at);

// Inline in the shared headers, as in the game's own files.
U8_INLINE Point::Point(void) {}

extern "C" {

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

}
