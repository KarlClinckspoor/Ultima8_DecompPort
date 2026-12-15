// rcfile.cpp: replaces RCFILE.ASM.
#include "dosfile.h"

// int SafeCreateFile(const char far *path, int attribs)
// DOS's create call (3Ch): a new empty file, or the old one emptied, open to read and write. The
// handle, or -1 with fileerr set. The attributes are the host's own.
int16 SafeCreateFile(const char *path, int16 attribs)
{
	(void)attribs;
	fileerr = 0;
	int fd = bc_open(path, O_RDWR | O_CREAT | O_TRUNC | O_BINARY, 0);
	if (fd >= 0)
		return (int16)fd;
	fileerr = DosError(errno);
	return -1;
}
