#ifndef TBUTTON_H
#define TBUTTON_H
#include "PORTCPP.H"

#include "BUTTON.H"

class NewGump;

class TextPushButton : public PushButton
{
public:
	uint16 _frame;
	unsigned char color;
	char *text;

	TextPushButton(unsigned char, NewGump *, char *, unsigned char);
	virtual void draw(short, short);
	virtual void select(void);
	virtual void unselect(void);
	inline int16 set_frame(int16);
};

class TextActivatorButton : public ActivatorButton
{
public:
	uint16 _frame;
	unsigned char color;
	char *text;

	TextActivatorButton(unsigned char, NewGump *, char *, unsigned char);
	virtual void draw(short, short);
	virtual void select(void);
	virtual void unselect(void);
	inline int16 set_frame(int16);
};

#endif
