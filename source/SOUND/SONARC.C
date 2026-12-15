// flags: -P -3 -O -Ob -Oe -Og -Oi -Ol -Om -Ov -Z -G -k- -d
// name: ..\SOUND\SONARC.C

#include <dos.h>
#include <mem.h>
#include "CDESC.H"
#include "CEXIT.H"
#include "DSFXMAN.H"
#include "SONARC.H"

// Moves a selector's base forward by offset bytes.
void incPtr(char *ptr, int16 offset)
{
	Desc *desc = &LocalDescriptorTable::table[FP_SEG(ptr) >> 3];
	uint32 base = desc->getBase() + offset;
	desc->baseLow = base;
	desc->baseMid = base >> 16;
	desc->baseHigh = base >> 24;
}

// Decompresses Sonarc blocks from src to dest; returns the bytes written.
int32 decompress(char *src, int32 srcLength, char *dest, int16 toUnsigned)
{
#ifdef __TURBOC__
	uint32 srcBase = LocalDescriptorTable::table[FP_SEG(src) >> 3].getBase();
	uint32 destBase = LocalDescriptorTable::table[FP_SEG(dest) >> 3].getBase();
#endif
	int32 total = 0;

	while (srcLength != 0)
	{
		int16 packed = ((int16 *)src)[0];
		int16 length = ((int16 *)src)[1];
		int16 headerLength = src[7];

		memset(decompressionBuffer, 0, headerLength);
		if (DCMP8(src, (char *)decompressionBuffer))
		{
			halt(__FILE__, 155);	// __LINE__
		}
		if (toUnsigned)
		{
			char *p = (char *)decompressionBuffer + headerLength;
			for (int16 i = 0; i < length; i++, p++)
			{
				*p += 0x80;
			}
		}
		memcpy(dest, (char *)decompressionBuffer + headerLength, length);
		total += length;
#ifdef __TURBOC__
		incPtr(dest, length);
		incPtr(src, packed);
#else
		// a host pointer is an address, which moving its selector's base leaves where it was
		dest += length;
		src += packed;
#endif
		srcLength -= packed;
	}
#ifdef __TURBOC__
	LocalDescriptorTable::table[FP_SEG(src) >> 3].setBase(srcBase);
	LocalDescriptorTable::table[FP_SEG(dest) >> 3].setBase(destBase);
#endif
	return total;
}
