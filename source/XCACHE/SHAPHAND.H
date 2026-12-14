#ifndef SHAPHAND_H
#define SHAPHAND_H
#include "PORTCPP.H"

#include "FASTFLEX.H"
#include "HANDLER.H"

class Rect;

// A shape's frame table as it sits in the cache. A frame's offset is
// its cache offset once loaded; FRAME_ON_DISK marks a file offset.
struct FrameSlot
{
	uint32 offset;
	uint16 size;
};
SIZE_IS(FrameSlot, 6);

struct ShapeHeader
{
	uint16 maxWidth;
	uint16 maxHeight;
	uint16 numFrames;
};
SIZE_IS(ShapeHeader, 6);

struct ShapeIndex : public ShapeHeader
{
	FrameSlot frames[1];
};

// A loaded frame: who owns it and the table entry it replaced, then
// the frame as stored in the file.
struct FrameData
{
	uint16 shape;
	uint16 frame;
	uint32 oldOffset;
};

struct FrameHeader
{
	uint16 compression;
	int16 width;
	int16 height;
	int16 xoff;
	int16 yoff;
};
SIZE_IS(FrameHeader, 10);

#define FRAME_ON_DISK	0x80000000L
#define FRAME_FLAG	0x40000000L

class ShapeFlex : public FastFlex
{
public:
	ShapeFlex(void);
};

class ShapeHandler : public CacheHandler
{
public:
	ShapeHandler(void);
	virtual void cacheOut(uint32, uint16);
	virtual unsigned char verify(uint32);
	void getDim(unsigned short, unsigned short, int16 &, int16 &, int16 &, int16 &);
	void getInfo(unsigned short, int16 &, int16 &, int16 &);
	void getRect(unsigned short, unsigned short, Rect &, int16, int16);
	char *loadFrame(unsigned short, unsigned short, uint32, uint32);
	char *get(unsigned short, unsigned short);
	char *get(unsigned short, unsigned short, unsigned short &);
	void flushType(unsigned short);
	void flushFrame(uint32, unsigned short);
	static uint16 startHandle;
	static ShapeFlex *shapeFile;
};

class FrameHandler : public CacheHandler
{
public:
	FrameHandler(void);
	virtual void notifyMoved(uint32);
	virtual void cacheOut(uint32, uint16);
};

void initShapeHandler(void);
void uninitShapeHandler(void);

extern ShapeHandler *shapeHandler;
extern FrameHandler *frameHandler;

#endif
