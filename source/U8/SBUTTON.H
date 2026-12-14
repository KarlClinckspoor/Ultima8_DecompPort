#ifndef SBUTTON_H
#define SBUTTON_H
#include "PORTCPP.H"

#include "BUTTON.H"

class GumpShape;
class GumpShapeDrawer;
class NewGump;
class Rect;

class GumpShape
{
public:
	uint16 _frame;
	uint16 shape;

	GumpShape(int16);
	Rect get_rect(void);
	void draw(int16, int16);
	void *get(void);
	void set_frame(int16);
	unsigned char collide(int16, int16);
	static void setDrawer(GumpShapeDrawer *d) { drawer = d; }
	static GumpShapeDrawer *drawer;
};

class ShapePushButton : public PushButton, public GumpShape
{
public:
	ShapePushButton(unsigned char, NewGump *, int16);
	virtual void draw(short, short);
	virtual void select(void);
	virtual void unselect(void);
	int16 set_frame(int16);
};

class ShapeCycleButton : public CycleButton, public GumpShape
{
public:
	ShapeCycleButton(unsigned char, NewGump *, int16);
	virtual void draw(short, short);
	virtual void select(void);
	virtual void unselect(void);
	int16 set_frame(int16);
};

class ShapeActivatorButton : public ActivatorButton, public GumpShape
{
public:
	ShapeActivatorButton(unsigned char, NewGump *, int16);
	virtual void draw(short, short);
	virtual void select(void);
	virtual void unselect(void);
	int16 set_frame(int16);
};

#endif
