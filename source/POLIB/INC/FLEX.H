#ifndef FLEX_H
#define FLEX_H
#include "PORTCPP.H"

#include "CFILE.H"
#include "CSHRFILE.H"

class FlexHeader;

// Where a record lies in a flex file; an empty record has size 0.
class Index
{
public:
	int32 offset;
	int32 size;

	Index(void);
	int16 operator==(Index &);
	int16 isEmpty(void);
};
SIZE_IS(Index, 8);

// An archive of numbered records: a FlexHeader, an Index table, then the data.
class FlexFile : public SharedFile
{
public:
	int16 totalIndexes;

	FlexFile(void);
	FlexFile(char *, OpenMode, short);
	virtual void init(char *, OpenMode, short);
	virtual void getIndex(short, Index &);
	virtual void setIndex(short, Index &);
	virtual void readRecord(short, void *, int32 = -1, int32 = 0);
	virtual void writeRecord(short, void *, int32, int32 = 0, unsigned char = 1);
	virtual void setLabel(char *);
	virtual void getLabel(char *);
	virtual void setHeader(FlexHeader *);
	virtual void getHeader(FlexHeader *);
	virtual void relocate(short, int32 = -1);
	virtual void changeRecordLen(short, Index &, int32);
	virtual int32 getChecksum(void);
	virtual int16 verifyChecksum(int32 * = 0);
	void create(char *, short);
	void seekRecord(short);
	void resetTotalIndexes(void);
	void copy(short, FlexFile *, short = -1);
	unsigned char verifyIndexes(void);
};

class FlexHeader
{
public:
	char label[82];
	unsigned char pad_52[2];
	int32 totalIndexes;
	int32 version;
	int32 fileSize;
	int32 checksum;
	unsigned char pad_64[28];

	FlexHeader(void);
};
SIZE_IS(FlexHeader, 128);

// FlexFile::fileError codes
#define FLEX_MISSING	0x2001
#define FLEX_NO_COUNT	0x2002
#define FLEX_BAD_INDEX	0x2003
#define FLEX_BAD_OFFSET	0x2004

#endif
