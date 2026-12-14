#ifndef PROFILER_H
#define PROFILER_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"

class Profiler : public ProcessRealTime
{
public:
	Profiler(void);
	virtual void process(void);
	virtual void interruptHandler(uint32, uint32);
	void start(void);
	void stop(void);
};

#endif
