#ifndef GAMETIME_H
#define GAMETIME_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"

// Counts game loops; starts the npc schedules when the game hour changes.
class GameTime : public Process
{
public:
	uint32 loops;
	int16 pause;		// loops to skip counting, -1 to stop
	unsigned char hourChanged;

	GameTime(void);
	virtual void process(void);
	virtual void postLoad(void);
	unsigned char isPaused(void) { return pause != 0; }
};

// The 30 Hz game clock. A game hour is 27000 ticks.
class Animation : public ProcessRealTime
{
public:
	uint32 f_38;	// animation frames
	int32 f_3c;		// frame count as of the last unlock
	int32 f_40;		// ticks
	int32 f_44;		// game hours
	int32 f_48;		// tick count to jump to, -1 for none
	unsigned char f_4c;	// frame count locked
	unsigned char f_4d;	// animation stopped

	Animation(void);
	virtual void process(void) {}
	virtual void postLoad(void);
	virtual void interruptHandler(uint32, uint32);
	void lockTime(void);
	void unlockTime(void);
	void setTicks(int32 t) { f_48 = t; }
	int32 getHours(void) { return f_44; }
};

void initGameTime(void);
int32 TimeInGameLoops(void);
int32 TimeInSeconds(void);
int32 TimeInMinutes(void);
int32 TimeInGameHours(void);
void SetTimeInSeconds(int32);
void SetTimeInMinutes(int32);
void SetTimeInGameHours(short);

extern GameTime *theGameTime;
extern Animation *theAnimation;

#endif
