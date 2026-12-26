// Calls the port's six drawers of run-length frames (port/asm), which CMakeLists.txt compiles beside this.
#include "drawers.h"
#include <setjmp.h>
#include <stdarg.h>
#include "../../../../port/asm/asmdraw.h"

static uint8_t *screen;
static jmp_buf stopped;

void *pm_segbase(uint16_t) { return screen; }
void Fatal(const char *, ...) { longjmp(stopped, 1); }

bool drawFrame(int drawer, std::vector<uint8_t> &memory, int width, int height, int x, int y, const uint8_t *frame, const uint8_t *table)
{
	static uint16_t rows[1024];
	memory.resize(65536);
	screen = memory.data();
	for (int i = 0; i <= height; i++)
		rows[i] = uint16_t(i * width);
	Vport vp{1, {rows}, {0, 0, int16_t(width - 1), int16_t(height - 1)}};
	const SKIPFRAME *f = reinterpret_cast<const SKIPFRAME *>(frame);
	if (setjmp(stopped))
		return false;
	switch (drawer)
	{
	case 0: SkipDraw(&vp, int16_t(x), int16_t(y), f); break;
	case 1: FlipSkipDraw(&vp, int16_t(x), int16_t(y), f); break;
	case 2: SkipTransformDraw(&vp, int16_t(x), int16_t(y), f, table); break;
	case 3: FlipSkipTransformDraw(&vp, int16_t(x), int16_t(y), f, table); break;
	case 4: SkipDoubleTransformDraw(&vp, int16_t(x), int16_t(y), f, table); break;
	default: FlipSkipDoubleTransformDraw(&vp, int16_t(x), int16_t(y), f, table); break;
	}
	return true;
}
