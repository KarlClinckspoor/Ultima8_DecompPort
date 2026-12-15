#ifndef PROCMON_H
#define PROCMON_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"

// Counts frames and prints process, memory and timing figures once a frame.
class ProcessMonitor : public ProcessRealTime
{
public:
	uint16 frames;
	uint16 fps;
	uint16 ticks;

	ProcessMonitor(void);
	virtual void process(void);
	virtual void interruptHandler(uint32, uint32);
	void turnOn(void);
	void turnOff(void);
};

#endif
