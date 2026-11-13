// flags: -P -2 -O -Ob -Oe -Og -Oi -Ol -Om -Ov -Z -G -k- -d -r-
// name: BIOSTIME.C

#include <phapi.h>
#include "KERNEL.H"
#include "BIOSTIME.H"
#include "RPHOOK.H"

// Passes the PC timer tick on to the BIOS handler it replaced.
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
#ifdef REPLAY
	// biostime.cpp: the BIOS keeps its own tick; nothing to chain to.
	RP_BIOS_TIMER;
#else
	unsigned flags;

	asm pushf
	asm cld
	asm pushf
	asm pop flags
	DosRealFarCall(realVector, 0, 0, -1, flags);
	asm popf
#endif
}

void BiosTimer::process(void)
{
}
