// CPYVD: the port's game/u8/cpyvd.cpp (linked as its own object). Draw family.
//
// The assembly takes the screen as a selector; the port takes the buffer's address (the fuzzer
// passes the same buffer to both: `sel:` on the DOS side). Four of the port routines then call
// plat_video_present(VgaScreen), the platform's "show the screen", which the DOS routines do not
// have (VGA memory showed every write at once). The host does not link the platform layer:
// plat_video_present is defined here and only counts its calls, and VgaScreen is defined here
// (null; the routines only pass it on). Neither touches memory the fuzzer compares.
#include "draw_vport.h"
#include "plat.h"
#include "fuzzhost.h"

uint8_t *VgaScreen;
static int32_t present_calls;
FZ_GLOBAL(cpyvd_present_calls, present_calls);

void plat_video_present(const uint8_t *)
{
	present_calls++;
}

FZ_EXPORT void fz_ClearScreenOnly(uint8_t *screen, int16_t color)
{
	ClearScreenOnly(screen, color);
}

FZ_EXPORT void fz_SlamScreen(uint8_t *screen, uint8_t *image)
{
	SlamScreen(screen, image);
}

FZ_EXPORT void fz_SlamWordScreen(uint8_t *screen, uint8_t *image)
{
	SlamWordScreen(screen, image);
}

FZ_EXPORT void fz_SlamClearScreenOnly(void)
{
	SlamClearScreenOnly();
}

FZ_EXPORT void fz_TransformScreen(uint8_t *screen, uint8_t *table)
{
	TransformScreen(screen, table);
}

FZ_EXPORT void fz_ClearAnyScreenOnly(uint8_t *screen, uint8_t color)
{
	ClearAnyScreenOnly(screen, color);
}
