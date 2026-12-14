#ifndef GRAVE_H
#define GRAVE_H
#include "PORTCPP.H"

#include "ITEM.H"
#include "IRGUMP.H"
#include "SBUTTON.H"
#include "CAFONT.H"
#include "CRECT.H"

class Event;
class NewGump;

// Shows the inscription of a gravestone or plaque, centred line by line.
class GraveGump : public ItemRelativeGump, public GumpShape
{
public:
	FontType fontType;
	char *text;
	uint16 offset;		// start of the line on show
	int16 lineCount;
	uint16 textLength;
	int16 graveShape;
	Rect f_68;
	unsigned char mouseDown;

	GraveGump(NewGump *, short, FontType, Referent, char *);
	virtual ~GraveGump(void);
	virtual void commandMouseLeft(Event &);
	virtual void commandPrivate(Event &);
	virtual void commandKeyboard(Event &);
	virtual void draw(short, short);
	Boolean moreToCome(void);
	Boolean nextLine(void);
};

class Grave : public Item
{
public:
	uint16 read(short, char *);
};

class Plaque : public Item
{
public:
	uint16 read(short, char *);
};

#endif
