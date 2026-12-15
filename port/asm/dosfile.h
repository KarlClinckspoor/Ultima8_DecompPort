// dosfile.h: what the port's C++ for the DOS file modules shares (FILEUTIL, OPENFILE, RCFILE, READFILE,
// ROFILE, SEEKFILE, WRITFILE). Each called int 21h; these call Exhume's Borland library instead
// (bc_open and the rest), which finds the game's files on the host, and keep what the assembly did
// around the call: fileerr, the chunks, and what each returns. A failure sets fileerr to the DOS error
// the host's errno stands for.
#ifndef U8_DOSFILE_H
#define U8_DOSFILE_H

#include <errno.h>
#include <stdint.h>
#include "CFILE.H"

// The most one DOS read or write took, so that it stayed in one segment. Each was made at the buffer's
// offset, which wraps at 64K, as the assembly added to it. On the host a pointer into a region larger
// than 64 KB (the program's own data, Exhume's selmap.c) has a longer offset, which DOS never had: it is
// kept whole, or MK_FP would give another address.
#define CHUNK 0xFFF0

inline int16_t DosError(int e)
{
	switch (e)
	{
	case ENOENT:
		return 2;			// file not found
	case ENOTDIR:
		return 3;			// path not found
	case EMFILE:
	case ENFILE:
		return 4;			// too many open files
	case EBADF:
		return 6;			// invalid handle
	default:
		return 5;			// access denied
	}
}

#endif
