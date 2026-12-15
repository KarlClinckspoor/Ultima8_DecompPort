// openfile.cpp: replaces OPENFILE.ASM. OpenFile, which nothing calls, is not here.
#include "dosfile.h"

// int CloseFile(int handle)
// Returns what DOS left in AX, which no caller reads: the error when the close fails, and here 3E00h
// (AX as the call set it) when it succeeds.
int16 CloseFile(int16 handle)
{
	fileerr = 0;
	if (bc_close(handle) == 0)
		return 0x3E00;
	fileerr = DosError(errno);
	return fileerr;
}
