// writfile.cpp: replaces WRITFILE.ASM.
#include <dos.h>
#include <io.h>
#include "dosfile.h"
#include "savecheck.h"

int port_write_failed;

// fileerr when DOS wrote less than asked: the disk is full.
#define SHORT_WRITE 0x7F

// char WriteFile(int handle, long pos, long count, void far *buffer)
// Writes count bytes from buffer, at pos, or where the file is when pos's high word is FFFFh. It
// returns 1 whatever happens, as the assembly did: an error is only in fileerr (none for a null
// buffer, which writes nothing), and here in port_write_failed, for a save to look at. Chunks as ReadFile's. A count of 0 is DOS's write of 0 bytes, which
// cuts the file where it is.
char WriteFile(int16 handle, int32 pos, int32 count, void *buffer)
{
	fileerr = 0;
	if (buffer == 0)
		return 1;
	if ((uint16_t)((uint32_t)pos >> 16) != 0xFFFF && bc_lseek(handle, pos, SEEK_SET) == -1L)
	{
		port_write_failed = fileerr = DosError(errno);
		return 1;
	}
	uint16_t seg = FP_SEG(buffer);
	unsigned off = FP_OFF(buffer);
	unsigned wrap = off < 0x10000 ? 0xFFFFu : ~0u;	// dosfile.h: a region's offset is not cut
	uint32_t left = (uint32_t)count;
	for (;;)
	{
		uint16_t n = left > CHUNK ? CHUNK : (uint16_t)left;
		int put;
		if (n)
			put = bc_write(handle, MK_FP(seg, off), n);
		else
		{
			long at = bc_lseek(handle, 0, SEEK_CUR);
			put = at == -1L || chsize(handle, at) ? -1 : 0;
		}
		if (put < 0)
		{
			port_write_failed = fileerr = DosError(errno);
			return 1;
		}
		if ((uint16_t)put < n)
		{
			port_write_failed = fileerr = SHORT_WRITE;
			return 1;
		}
		if (n == left)
			return 1;
		left -= n;
		off = (off + n) & wrap;
	}
}
