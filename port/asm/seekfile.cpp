// seekfile.cpp: replaces SEEKFILE.ASM.
#include "dosfile.h"

// long SeekFile(int handle, long pos, int from)
// DOS's seek call (42h); from is 0 (the start), 1 (here) or 2 (the end). The new position, or -1
// with fileerr set.
int32 SeekFile(int16 handle, int32 pos, int16 from)
{
	fileerr = 0;
	if ((uint8_t)from > 2)
	{
		fileerr = 1;		// invalid function
		return -1;
	}
	long at = bc_lseek(handle, pos, (uint8_t)from);
	if (at != -1L)
		return (int32)at;
	fileerr = DosError(errno);
	return -1;
}
