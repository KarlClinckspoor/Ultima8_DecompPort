// flags: -P -2 -O -Ob -Oe -Og -Oi -Ol -Om -Ov -Z -G -k- -d -r-
// name: REPLAY.C
// replay: only

// The replay build's recorder (build.py --replay; never part of the retail link).
//
// Phase 0 spike: counts the pumps, ends the program after SPIKE_PUMPS of them and writes
// SPIKE.OUT at exit, to show that an extra module links under Phar Lap, that a hook reaches
// it, and that a file written at exit comes out of a headless DOSBox-X run. W2 replaces this.

#include <stdio.h>
#include <stdlib.h>
#include "CEXIT.H"
#include "RPHOOK.H"

#define SPIKE_PUMPS 2000UL

static unsigned long pumps = 0;

static void writeSpike(void)
{
	FILE *f = fopen("SPIKE.OUT", "w");

	if (f)
	{
		fprintf(f, "replay spike: %lu pumps\n", pumps);
		fclose(f);
	}
}

void rp_pump(void)
{
	if (pumps == 0)
		atexit(writeSpike);
	// The game's own way out (MISC\CEXIT.C): it gives back the vectors and the video mode first.
	// A bare exit() here leaves them taken, and the extender faults on the way out.
	if (++pumps == SPIKE_PUMPS)
		Exit(0);
}
