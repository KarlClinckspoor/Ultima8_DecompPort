// rofile.cpp: replaces ROFILE.ASM.
#include "dosfile.h"

// int SafeOpenFile(const char far *path, int mode)
// DOS's open call (3Dh); mode's low byte is DOS's access code, of which the low three bits say read
// (0), write (1) or both (2), any other being invalid; the sharing and inheritance bits have no
// meaning here. The handle, or -1 with fileerr
// set.
int16 SafeOpenFile(const char *path, int16 mode)
{
	static const int access[3] = {O_RDONLY, O_WRONLY, O_RDWR};

	fileerr = 0;
	if ((mode & 7) > 2)
	{
		fileerr = 12;		// invalid access code
		return -1;
	}
	int fd = bc_open(path, access[mode & 7] | O_BINARY);
	if (fd >= 0)
		return (int16)fd;
	fileerr = DosError(errno);
	return -1;
}
