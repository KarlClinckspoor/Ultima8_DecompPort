#ifndef FILESPEC_H
#define FILESPEC_H
#include "PORTCPP.H"

#include <dir.h>

char *fileSpec(char *, char *, char *, char *);

// A path split into its parts, and a search through the files it matches.
class FileSpec
{
public:
	char foundName[MAXFILE];
	char foundExt[MAXEXT];
	struct ffblk found;
	int16 attrib;
	int16 done;
	char drive[MAXDRIVE];
	char dir[MAXDIR];
	char name[MAXFILE];
	char ext[MAXEXT];

	FileSpec(void);
	FileSpec(char *, char *, char *, char *);
	FileSpec(char *, int16);
	void become(char *, int16);
	void unlinkAll(void);
	int16 exists(void);
	int16 getNext(void);
	int16 isYounger(FileSpec &);
	int16 isYounger(uint32);
	int32 getDate(void);
	void getFirst(void);
	void clear(void);
	void reset(void);
	char *get(int16);
	operator char *(void) { return fileSpec(drive, dir, name, ext); }
};

char *fileSpec(char *, char *, char *, char *);

#endif
