#ifndef AUXFUNCS_H
#define AUXFUNCS_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"

// Now and then, while the avatar stands idle, plays a look-around animation.
class HeadShaker : public ProcessRealTime
{
public:
	uint16 seconds;	// since the avatar last animated
	uint16 wait;		// seconds until the next look

	HeadShaker(void);
	virtual void process(void) {}
	virtual void postLoad(void);
	virtual void interruptHandler(uint32, uint32);
	virtual void freeMemory(void);
	void animationUsed(void);
};

extern HeadShaker *headShaker;

#endif
