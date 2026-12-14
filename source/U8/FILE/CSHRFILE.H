#ifndef CSHRFILE_H
#define CSHRFILE_H
#include "PORTCPP.H"

#include "CFILE.H"

// A file opened for shared access, with DOS record locking.
class SharedFile : public BaseFile
{
public:
	SharedFile(void);
	SharedFile(const char *);
	void open(const char *, OpenMode);
	unsigned char lock(int32, int32);
	unsigned char unlock(int32, int32);
	virtual int32 read(char *, int32, int32 = -1);
	virtual int32 write(char *, int32, int32 = -1);
};

// Opens a shared file and holds its first byte locked while it is open.
class QuickExclusiveSharedFile : public SharedFile
{
public:
	QuickExclusiveSharedFile(const char *);
	virtual ~QuickExclusiveSharedFile(void);
};

// Locks a record for its lifetime, failing after a number of tries.
class RecordLock
{
public:
	SharedFile *file;
	int32 offset;
	int32 length;
	int16 tries;

	RecordLock(SharedFile *, int32, int32, int16);
	~RecordLock(void);
};

#endif
