// viewfile.cpp: replaces VIEWFILE.ASM.
// ViewFile's line splitter, for the debugger's source viewer.
#include <stdint.h>
#include "protmode.h"
#include "DEBUGUMP.H"

#define MAX_LINES 2000

// int ViewFile::parse(unsigned long *offsets, char *text, unsigned long length, unsigned long base)
// Ends each line with a NUL in place of the byte two before its LF (the CR) and stores base plus the
// line's start for every line; returns the number of lines, at most MAX_LINES. As in the assembly, the
// scan starts at offset 0 of text's selector, not at text, and a last line without an LF still has its
// last byte but one replaced.
int16 ViewFile::parse(uint32 *offsets, char *text, uint32 length, uint32 base)
{
	char *segment = (char *)sel_host(sel_base(FP_SEG(text)));
	uint32_t edi = 0;
	uint32_t ecx = length;
	uint16_t lines = 0;

	do
	{
		*offsets++ = base + edi;
		// repne scasb: stops after the LF, or when ecx runs out
		while (ecx != 0)
		{
			ecx--;
			if (segment[edi++] == 0x0a)
				break;
		}
		segment[edi - 2] = 0;
		lines++;
		if (lines == MAX_LINES)
			break;
	}
	while (ecx != 0);
	return (int16)lines;
}
