/* fixes.h: bugs of the original engine that the port can put right, each off unless the player turns it on
   (docs/FIXES.md). Engine bugs only: faults in the game's data (maps, shapes, usecode) are a mod's to mend.
   The table is port/fixtab.c, by Exhume's registry (sys/enhance.h); the game's code tests them with ENHANCED(),
   only outside __TURBOC__, so the DOS build never sees them. */
#ifndef U8_FIXES_H
#define U8_FIXES_H

/* in the table's order */
enum { FIX_UNDEAD_DAMAGE, FIX_COUNT };

#endif
