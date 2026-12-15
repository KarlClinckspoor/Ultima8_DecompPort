#ifndef DESKIP_H
#define DESKIP_H
#include "PORTCPP.H"

#include "..\POLIB\INC\FLEX.H"
#include "CFILE.H"

class Vport;

// One frame's place in a shape record; the top bit of offset marks a
// frame already rebuilt by decompressShape.
struct FrameIndex
{
	int32 offset;
	short length;
};
SIZE_IS(FrameIndex, 6);

// A shape record: a header, then one FrameIndex per frame.
class SkipShape
{
public:
	short maxWidth;
	short maxHeight;
	short frameCount;
	FrameIndex frames[1];

	unsigned char *getFrame(int16);
};

// A frame's skip table header; the row data follows.
struct SkipHeader
{
	short flags;
	unsigned short width;
	unsigned short height;
	short xoff;
	short yoff;
};

// What precedes each rebuilt frame's skip table.
struct FrameOwner
{
	short shape;
	short frame;
	int32 unknown;
};

// A flex file whose writes can be gathered in a large memory buffer.
class ZackFile : public FlexFile
{
public:
	char *buffer;
	int32 bufferSize;
	int32 used;
	int16 buffering;
	uint32 bufferBase;	// linear address of buffer

	ZackFile(void);
	virtual int32 read(char *, int32, int32 = -1);
	virtual int32 write(char *, int32, int32 = -1);
	virtual ~ZackFile(void);
	void startBuffering(void);
	void stopBuffering(void);
	void dumpIt(void);
	void seek(int32, SeekMode = FromStart);
	int32 tell(void);
	void create(char *, short);
};

void slam(Vport *);
void waitKey(void);
void checkKey(void);
void reconstruct_skipdraw(Vport *, short, short, unsigned char *, Vport *);
void decompressShape(char *, ZackFile &, Vport &, Vport &, Vport &);
void deskip(char *, char *, char *);

extern uint16 invisible;
extern int32 totalBytes;
extern uint16 typeNumber;
extern char escapeBytes[5];
extern unsigned char isEscapeByte[256];
extern unsigned char *outputFrameBuffer;

#endif
