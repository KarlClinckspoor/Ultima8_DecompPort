/* reach.c: how far the Avatar reaches (reach.h). The original's until portmain.c says otherwise, so a hidden
   run, a recording and a replay play as DOS does. The settings screen sets it from the window's thread. */
#include <stdatomic.h>
#include "reach.h"

static atomic_int percent = REACH_MIN;

int reach_of(int range) { return range * atomic_load(&percent) / 100; }
int reach_percent(void) { return atomic_load(&percent); }
void reach_set(int p) { atomic_store(&percent, p < REACH_MIN ? REACH_MIN : p > REACH_MAX ? REACH_MAX : p); }
