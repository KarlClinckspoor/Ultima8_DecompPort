#ifndef WAIT_H
#define WAIT_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"

// Pops after a number of game loops.
class RoundTimer : public Process
{
public:
	uint16 count;

	RoundTimer(unsigned short, unsigned short);
	virtual void process(void) { if (--count == 0) pop(0); }
};

// Pops after a number of 30 Hz ticks.
class Wait : public ProcessRealTime
{
public:
	uint16 count;
	uint16 ticks;

	Wait(unsigned short, unsigned short);
	virtual void process(void);
	virtual void interruptHandler(uint32, uint32);
	virtual void restart(void);
	virtual void timerDone(void) { pop(0); }
	void start(void);
};

// A Wait that fails instead of popping.
class FailWait : public Wait
{
public:
	FailWait(unsigned short t, unsigned short r) : Wait(t, r) {}
	virtual void interruptHandler(uint32, uint32);
};

// Counts seconds and tenths while running.
class Timer : public ProcessRealTime
{
public:
	unsigned char running;
	uint16 seconds;
	uint16 tenths;

	Timer(void);
	virtual void process(void) {}
	virtual void interruptHandler(uint32, uint32);
	void stop(void);
	void start(void);
};

class AccurateTimer : public ProcessRealTime
{
public:
	unsigned char timing;
	uint32 ticks;

	AccurateTimer(int16);
	virtual void process(void) {}
	virtual void interruptHandler(uint32, uint32);
	void stop(void);
	void start(void);
	unsigned char isTiming(void);
	uint16 getTicks(void);
};

#endif
