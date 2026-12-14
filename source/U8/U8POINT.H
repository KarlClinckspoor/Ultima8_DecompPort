#ifndef U8POINT_H
#define U8POINT_H
#include "PORTCPP.H"

#include "CTMPOINT.H"

class BaseFile;

enum PointerModes ENUM16
{
	PointerModes_0
};

class U8MousePointer : public TMMousePointer
{
public:
	U8MousePointer(short, short);
	virtual int16 getFrame(int16, int16);
	static int16 calcErection(short, short);
	static void pushMode(PointerModes, unsigned char);
	static void popMode(void);
	static int16 getDir(void);
	static void save(BaseFile *);
	static void load(BaseFile *);
	static int16 centerX;
	static int16 centerY;
	static int16 shape;
	static int16 maxShapes;
	static int16 modes[5];
	static int16 sp;
	static int16 erection;
};

extern U8MousePointer *theU8Mouse;

#endif
