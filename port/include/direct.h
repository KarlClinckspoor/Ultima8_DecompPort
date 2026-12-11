/* direct.h: the port's stand-in for Borland's <direct.h> (U8\FILEBOX.C: the drive and the
   current folder of a drive). It replaces nothing; the port's C gives them their meaning over the
   game's folder, its one drive. */
#ifndef U8_DIRECT_H
#define U8_DIRECT_H
int _getdrive(void);
int _chdrive(int drive);
char *_getdcwd(int drive, char *buf, int n);
#endif
