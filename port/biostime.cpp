/* biostime.cpp: the process that passed the timer's interrupt on to the BIOS. Replaces BIOSTIME.C,
   whose inline assembly set up the flags for the call; the call itself does nothing here
   (pharlap.cpp). The kernel makes the process first of all, and it keeps its process number. */
#include "KERNEL.H"
#include "BIOSTIME.H"
#include "phapi.h"

BiosTimer::BiosTimer(void)
{
	realVector = 0;
	protVector = 0;
	Kernel::setIdString(pid, "BiosTimer");
	setPriority(31);
	setPeriod(54920L);
	intFlags |= 2;
	setProcessType((ProcessType)3);
	setSafeInterrupt();
	flags |= PROC_SUSPENDED;
	setDaemon();
}

void BiosTimer::setTimerVector(unsigned long real, PIHANDLER prot)
{
	realVector = real;
	protVector = prot;
}

void BiosTimer::interruptHandler(unsigned long, unsigned long)
{
	DosRealFarCall(realVector, 0, 0, -1, 0);
}

void BiosTimer::process(void)
{
}
