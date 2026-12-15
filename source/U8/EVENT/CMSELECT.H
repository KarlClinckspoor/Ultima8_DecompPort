#ifndef CMSELECT_H
#define CMSELECT_H
#include "PORTCPP.H"

#include "CMEVENT.H"
#include "CMOUSE.H"

class MouseSelectEvent;

class MouseSelectChronicler : public MouseEventChronicler
{
public:
	MouseSelectChronicler(MouseSelectEvent *, int16);
	MouseSelectChronicler(void *, int16, int16);
	virtual void handle(int16, int16, int16, int16);
	static void check_button_swap(void *);
	static unsigned char read_event(void *, int16);
	static unsigned char handedness;
};

class MouseSelectInspector : public MouseDevice
{
public:
	MouseSelectInspector(int16 = 12);
	static MouseSelectEvent *poll(void);
	static MouseSelectEvent &poll(MouseSelectEvent &);
	static unsigned char check_was_moved(MouseSelectEvent *);
	static int16 threshold;
	static MouseSelectEvent last_event;
};

#endif
