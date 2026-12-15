// readfile.cpp: replaces READFILE.ASM.
#include <dos.h>
#include "dosfile.h"

// _FileBytesTransferred in the assembly; nothing else reads it.
static uint32 FileBytesTransferred = 0;

// long ReadFile(int handle, long pos, long count, void far *buffer)
// Reads count bytes to buffer, from pos, or from where the file is when pos's high word is FFFFh.
// Returns the bytes read, fewer at the end of the file, also in FileBytesTransferred; 0 and fileerr
// on an error (1 for a null buffer). A count of 0 reads nothing and leaves FileBytesTransferred.
//
// DOS read at most CHUNK bytes at a time, adding each to the buffer's offset only: past 64K it wraps
// in the buffer's selector, as here.
int32 ReadFile(int16 handle, int32 pos, int32 count, void *buffer)
{
	fileerr = 0;
	if (count == 0)
		return 0;
	FileBytesTransferred = 0;
	if (buffer == 0)
	{
		fileerr = 1;
		return 0;
	}
	if ((uint16_t)((uint32_t)pos >> 16) != 0xFFFF && bc_lseek(handle, pos, SEEK_SET) == -1L)
	{
		fileerr = DosError(errno);
		return 0;
	}
	uint16_t seg = FP_SEG(buffer);
	unsigned off = FP_OFF(buffer);
	unsigned wrap = off < 0x10000 ? 0xFFFFu : ~0u;	// dosfile.h: a region's offset is not cut
	uint32_t left = (uint32_t)count;
	for (;;)
	{
		uint16_t n = left > CHUNK ? CHUNK : (uint16_t)left;
		int got = bc_read(handle, MK_FP(seg, off), n);
		if (got < 0)
		{
			fileerr = DosError(errno);
			return 0;
		}
		FileBytesTransferred += (uint16_t)got;
		if (n == left || got == 0)
			return (int32)FileBytesTransferred;
		left -= (uint16_t)got;
		off = (off + (uint16_t)got) & wrap;
	}
}
