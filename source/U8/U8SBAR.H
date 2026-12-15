#ifndef U8SBAR_H
#define U8SBAR_H
#include "PORTCPP.H"

#include "DISPATCH.H"
#include "SBUTTON.H"
#include "SCROLBAR.H"

class Event;
class Rect;

class U8RightActivatorButton : public DrawMyselfActivatorButton, public GumpShape
{
public:
	U8RightActivatorButton(unsigned char id, NewGump *parent, Rect r, unsigned char color) :
		DrawMyselfActivatorButton(id, parent, r, color), GumpShape(44) { rect = get_rect(); }
	virtual void draw(short, short);
};

class U8LeftActivatorButton : public DrawMyselfActivatorButton, public GumpShape
{
public:
	U8LeftActivatorButton(unsigned char id, NewGump *parent, Rect r, unsigned char color) :
		DrawMyselfActivatorButton(id, parent, r, color), GumpShape(43) { rect = get_rect(); }
	virtual void draw(short, short);
};

// Thumb positions run 0..resolution; scale is pixels per step in 16.16 fixed point.
class U8Thumb : public NewGump, public GumpShape
{
public:
	int32 resolution;
	unsigned char dragging;
	Rect thumbRect;
	int32 thumb;
	int32 scale;

	U8Thumb(NewGump *, Rect, int32);
	virtual void commandMouseLeft(Event &);
	virtual void commandMouseMovement(Event &);
	virtual void draw(short, short);
	virtual void setThumb(int32);
	virtual int32 getThumb(void) { return thumb; }
	virtual void setResolution(int16);
	virtual void incThumb(int16 step) { setThumb(thumb + step); }
	virtual void decThumb(int16 step) { setThumb(thumb - step); }
};

class U8ScrollBar : public NewGump
{
public:
	U8Thumb *pos;

	U8ScrollBar(unsigned char, NewGump *, int16, int16, short, short);
	virtual void commandPrivate(Event &);
	virtual void setPos(int16);
	virtual int16 getPos(void);
	virtual void setRange(int16);
};

#endif
