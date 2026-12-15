// fileutil.cpp: replaces FILEUTIL.ASM. file_attribs, which nothing calls, is not here.
#include "dosfile.h"

int16 fileerr = 0;

// unsigned char file_exists(const char far *path)
// DOS's get-attributes call (43h): 1 when it finds the file (or a folder), else 0 with fileerr set.
unsigned char file_exists(const char *path)
{
	fileerr = 0;
	if (bc_access(path, 0) == 0)
		return 1;
	fileerr = DosError(errno);
	return 0;
}
