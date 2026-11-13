// GETRGB, SETRGB: the port's game/u8/getrgb.cpp and setrgb.cpp (linked as their own objects;
// host/CMakeLists.txt, the mouse and misc block).
//
// On DOS the routines read and write the VGA DAC through ports 3C7h, 3C8h and 3C9h; the
// fuzzer's DOS side runs them against a DAC model (gen_misc.VgaDac: 256 entries of three bytes,
// read and write indexes that step after each third byte and wrap at 256). The port goes
// through plat_video_get_palette / plat_video_set_palette; this glue defines those two over
// vga_palette, the same 768 bytes, which the fuzzer sets before a call and compares after with
// the model's. (The real platform layer is not linked: what is compared is these routines'
// index and count arithmetic, the null-pointer test and the bytes moved.)
#include <string.h>

#include "u8port.h"
#include "plat.h"
#include "pal.h"
#include "cpalette.h"

#include "fuzzhost.h"

static uint8_t vga_palette[768];
static uint16_t vga_bad_runs;		// platform calls past entry 255 (none expected)
FZ_GLOBAL(vga_palette, vga_palette);
FZ_GLOBAL(vga_bad_runs, vga_bad_runs);

void plat_video_get_palette(int16_t first, int16_t count, uint8_t *rgb)
{
	if (first < 0 || count < 0 || first + count > 256)
	{
		vga_bad_runs++;
		return;
	}
	memcpy(rgb, vga_palette + 3 * first, 3 * count);
}

void plat_video_set_palette(int16_t first, int16_t count, const uint8_t *rgb)
{
	if (first < 0 || count < 0 || first + count > 256)
	{
		vga_bad_runs++;
		return;
	}
	memcpy(vga_palette + 3 * first, rgb, 3 * count);
}

FZ_EXPORT void fz_GETCOLORRGB(uint16_t index, RGB *rgb)
{
	GETCOLORRGB((uint8_t)index, rgb);
}

FZ_EXPORT void fz_GETCOLORBANKRGB(uint16_t first, int16_t count, RGB *rgb)
{
	GETCOLORBANKRGB((uint8_t)first, count, rgb);
}

FZ_EXPORT void fz_SETCOLORRGB(uint16_t index, RGB *rgb)
{
	SETCOLORRGB((uint8_t)index, rgb);
}

FZ_EXPORT void fz_SETCOLORBANKRGB(uint16_t first, int16_t count, RGB *rgb)
{
	SETCOLORBANKRGB((uint8_t)first, count, rgb);
}
