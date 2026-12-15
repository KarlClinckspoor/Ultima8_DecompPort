/* ktimer.cpp: the kernel's process that ran Miles' AIL16 timer services. Replaces EVENT/KTIMER.C,
   whose set_PIT_period kept every register for its caller in assembly; AIL16 is Exhume's AIL
   library here (exhume/runtime/port/sound/ail.c, built with AIL_GAME_PIT, port/ailgame.h), which
   calls hook_timer_process, unhook_timer_process and set_PIT_period where AIL16 did, and whose
   API_timer is AIL16's DDA. Nothing in Ultima 8 registers an AIL timer (the music driver is served
   by MusicProcess, AMUSIC.CPP), so the process is made, and keeps its process number, but is never
   connected; it is here as KTIMER.C had it all the same. */
#include "KTIMER.H"

// Inline in the shared headers when KTIMER.C was built.
inline void nameProcess(uint16 pid, char *name) { ((char **)Kernel::idStringList)[pid] = name; }

AilTimer *ailTimer = 0;

// 54920 microseconds: the PC's default 18.2 Hz tick.
AilTimer::AilTimer(void)
{
	setPeriod(54920L);
	intFlags = 2;
	setProcessType((ProcessType)0x100);
	nameProcess(pid, "AilTimer");
	setSafeInterrupt();
	flags |= 1;
	setDaemon();
}

void AilTimer::interruptHandler(uint32, uint32)
{
	API_timer();
}

void hook_timer_process(void)
{
	ailTimer->connectToRealTime(1);
}

void unhook_timer_process(void)
{
	ailTimer->disconnectFromRealTime();
}

void set_PIT_period(int16 period)
{
	ailTimer->setPeriod((uint16)period);
}

void AilTimer::process(void)
{
}
