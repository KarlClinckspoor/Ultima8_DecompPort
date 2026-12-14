#ifndef LISTBOX_H
#define LISTBOX_H
#include "PORTCPP.H"

#include "DISPATCH.H"

class Event;
class Rect;

class ListBoxGump : public NewGump
{
public:
	int16 selected;
	int16 lineHeight;
	int16 visibleLines;
	int16 count;			// -1 until reset() counts a null-terminated list
	unsigned char sorted;
	int16 stride;			// -1 for an array of string pointers, else the size of one packed string
	char **list;

	ListBoxGump(unsigned char, NewGump *, Rect, char **, unsigned char, int16, int16);
	virtual void commandNoEvents(Event &);
	virtual void commandMouseLeft(Event &);
	virtual void commandMouseMovement(Event &);
	virtual void commandPrivate(Event &);
	virtual void draw(short, short);
	virtual void sort(void);
	int16 getSelected(void);
	void setSelected(int16);
	void setList(char **, unsigned char, int16, int16);
	void reset(void);
	char *getString(int16);
};

#endif
