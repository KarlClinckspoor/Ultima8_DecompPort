#ifndef BIOSTIME_H
#define BIOSTIME_H
#include "PORTCPP.H"

#include <phapi.h>
#include "..\GLIB\PROCESS.H"

class BiosTimer : public ProcessRealTime
{
public:
	uint32 realVector;
	PIHANDLER protVector;

	BiosTimer(void);
	virtual void process(void);
	virtual void interruptHandler(uint32, uint32);
	void setTimerVector(uint32, PIHANDLER);
};

#endif
