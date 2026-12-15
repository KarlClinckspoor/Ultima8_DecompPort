#ifndef STATREST_H
#define STATREST_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"
#include "RANDINT.H"
#include "URANDOM.H"

// Restores the avatar's mana and hit points over time.
class StatRestorer : public ProcessRealTime
{
public:
	uint16 ticks;

	StatRestorer(void);
	virtual void process(void);
	virtual void interruptHandler(uint32, uint32);
};

void FeedAvatar(short);

#endif
