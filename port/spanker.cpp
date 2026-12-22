/* spanker.cpp: replaces DOSFIX32\SPANKER.C and DOSFIX32\DESCRIPT.C, which put the game's own jump table
   in front of the extender's interrupts to save 32-bit registers the extender did not, and took a
   profile there. There is no descriptor of an interrupt to keep, so a handler goes straight to the
   extender's call, and no profile is taken: the cheat key that starts one (ANIM.C) reports it off. */
#include "phapi.h"
#include "SPANKER.H"
#include "journey.h"
#include "live.h"

unsigned char Spanky::profiling = 0;
unsigned char Spanky::initialized = 0;
unsigned short Spanky::numCsIpPtrs = 0;

void Spanky::init(void)
{
	initialized = 1;
}

void Spanky::uninit(void)
{
	initialized = 0;
}

void Spanky::dosSetPassToProtVec(short vector, PIHANDLER handler, PIHANDLER *old, REALPTR *oldReal)
{
	DosSetPassToProtVec(vector, handler, old, oldReal);
}

void Spanky::dosSetRealProtVec(short vector, PIHANDLER handler, REALPTR real, PIHANDLER *old, REALPTR *oldReal)
{
	DosSetRealProtVec(vector, handler, real, old, oldReal);
}

// Once a pass of the main loop (MAIN.C).
void Spanky::checkProfiler(void)
{
	port_journey_pass();
	port_live_pass();
}

void Spanky::toggleProfiler(void)
{
}
