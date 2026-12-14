#ifndef SLIDER_H
#define SLIDER_H
#include "PORTCPP.H"

#include "BASECAM.H"
#include "SBUTTON.H"

class Event;
class NewGump;

class SliderGump : public PanelGump, public GumpShape
{
public:
	int16 value;
	int16 min;
	int16 max;
	int16 delta;

	SliderGump(NewGump *, short, short, int16, int16, int16, int16);
	virtual void commandMouseLeft(Event &) {}
	virtual void commandPrivate(Event &);
	virtual void commandKeyboard(Event &);
	virtual void draw(short, short);
};

int32 getSliderInput(unsigned short, int16, int16, int16);

#endif
