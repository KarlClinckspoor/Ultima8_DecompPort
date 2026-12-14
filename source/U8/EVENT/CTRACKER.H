#ifndef CTRACKER_H
#define CTRACKER_H
#include "PORTCPP.H"

#include "CMOUSE.H"

// Hands mouse clicks to the debug tracker, and remembers the last few
// source places reported through SetArea.
class Tracker : public MouseHandler
{
public:
	static int16 head;
	static char *area_file[10];
	static int16 area_line[10];

	Tracker(void);
	static void set_area(char *, int16);
	void report_area(void);
	virtual void handle(int16, int16, int16, int16);
};

void SetArea(char *, int16);

#endif
