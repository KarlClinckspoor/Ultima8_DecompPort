#ifndef SYSTIMER_H
#define SYSTIMER_H
#include "PORTCPP.H"

#include <phapi.h>
#include "..\GLIB\PROCESS.H"

class BaseFile;

class SystemTimer : public ProcessRealTime
{
public:
	uint32 ticks;

	SystemTimer(void);
	virtual void process(void);
	virtual void freeMemory(void);
	virtual void load(BaseFile *);
	virtual void interruptHandler(uint32, uint32);
	void wait(uint32);
};

extern SystemTimer *systemTimer;

#endif
