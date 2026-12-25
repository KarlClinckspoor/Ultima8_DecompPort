/* fixtab.c: the fixes' names (fixes.h). In C, not C++: the port's C++ packs structures as Borland does, and
   Exhume's registry does not. */
#include "sys/enhance.h"
#include "fixes.h"

#define PENTAGRAM "Pentagram's findings"

const struct enhance_flag fix_table[FIX_COUNT] = {
    { "undead-damage", "weapons against the undead do them double damage, as was meant", ENH_FIX, PENTAGRAM, 0 },
};
