#ifndef LOITER_H
#define LOITER_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"
#include "MLIST.H"

// Wanders an npc about its spot, fidgeting now and then.
class Loiter : public ProcessInterrupt
{
public:
	int16 count;

	Loiter(unsigned short, short);
	virtual void process(void);
	virtual void interruptHandler(uint32, uint32);
};

#endif
