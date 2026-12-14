#ifndef U8GMPSHP_H
#define U8GMPSHP_H
#include "PORTCPP.H"

class GumpShapeDrawer;
class Rect;
class FlexShapeHandler;

class GumpShapeDrawer
{
public:
	virtual void draw(int16, int16, int16, int16) = 0;
	virtual Rect get_rect(int16, int16) = 0;
	virtual void *get(int16) = 0;
	virtual unsigned char collide(short, short, int16, short) = 0;
};

class U8GumpShapeDrawer : public GumpShapeDrawer
{
public:
	U8GumpShapeDrawer(void);
	~U8GumpShapeDrawer(void);
	virtual void draw(int16, int16, int16, int16);
	virtual Rect get_rect(int16, int16);
	virtual void *get(int16);
	virtual unsigned char collide(short, short, int16, short);
	static FlexShapeHandler *theGumpShapeHandler;
	static Rect *rects;
};

#endif
