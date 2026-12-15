// getrgb.cpp: replaces GETRGB.ASM.
// Reads VGA palette entries back from the DAC, by the same port accesses. GETCOLORRGB, which nothing
// calls, is not here.
#include <stdint.h>
#include "CPALETTE.H"

#define DAC_READ_INDEX	0x3C7
#define DAC_DATA	0x3C9

// void pascal GETCOLORBANKRGB(int first, int count, unsigned char far *rgb)
// Reads count entries (0 for 65536) from first on, three bytes each; the index wraps from 255 to 0. A
// pointer whose offset is 0 reads nothing in DOS, which the heap never gives; here only a null one.
void GETCOLORBANKRGB(uint8_t first, int16_t count, RGB *rgb)
{
	uint8_t *to = (uint8_t *)rgb;
	uint16_t left = count;

	if (to == 0)
		return;
	do
	{
		outportb(DAC_READ_INDEX, first++);
		for (int i = 0; i < 3; i++)
			*to++ = inportb(DAC_DATA);
	}
	while (--left);
}
