// setrgb.cpp: replaces SETRGB.ASM.
// Writes VGA palette entries to the DAC, by the same port accesses.
#include <stdint.h>
#include "CPALETTE.H"

#define DAC_WRITE_INDEX	0x3C8
#define DAC_DATA	0x3C9

// void pascal SETCOLORRGB(int index, unsigned char far *rgb)
void SETCOLORRGB(uint8_t index, RGB *rgb)
{
	SETCOLORBANKRGB(index, 1, rgb);
}

// void pascal SETCOLORBANKRGB(int first, int count, unsigned char far *rgb)
// Writes count entries (0 for 65536) from first on, three bytes each; the index wraps from 255 to 0.
void SETCOLORBANKRGB(uint8_t first, int16_t count, RGB *rgb)
{
	const uint8_t *from = (const uint8_t *)rgb;
	uint16_t left = count;

	do
	{
		outportb(DAC_WRITE_INDEX, first++);
		for (int i = 0; i < 3; i++)
			outportb(DAC_DATA, *from++);
	}
	while (--left);
}
