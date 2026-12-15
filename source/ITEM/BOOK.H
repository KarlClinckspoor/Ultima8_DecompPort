#ifndef BOOK_H
#define BOOK_H
#include "PORTCPP.H"

#include "ITEM.H"
#include "IRGUMP.H"
#include "SBUTTON.H"
#include "CAFONT.H"
#include "CRECT.H"

class Event;
class NewGump;

// Shows a book's text two pages at a time, or a scroll's one page at a time.
class BookGump : public ItemRelativeGump, public GumpShape
{
public:
	FontType fontType;
	char *text;
	uint16 offset;		// start of the page on show
	unsigned char f_62;
	uint16 textLength;
	int16 isScroll;
	Rect f_67;
	unsigned char mouseDown;

	BookGump(NewGump *, char, short, Referent, char *);
	virtual ~BookGump(void);
	virtual void commandMouseLeft(Event &);
	virtual void commandPrivate(Event &);
	virtual void commandKeyboard(Event &);
	virtual void draw(short, short);
	Boolean moreToCome(void);
	Boolean nextPage(void);
};

class Book : public Item
{
public:
	uint16 read(char *);
};

class Scroll : public Item
{
public:
	uint16 read(char *);
};

extern Rect bookrect;
extern Rect scrollrect;

#endif
