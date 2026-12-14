#ifndef CVIDMODE_H
#define CVIDMODE_H
#include "PORTCPP.H"

class VideoMode
{
public:
	int16 mode;		// BIOS video mode

	VideoMode(void) { mode = 3; }
	void grab(void);
	void activate(void);
};

extern uint16 params[17];

#endif
