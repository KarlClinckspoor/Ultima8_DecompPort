/* moveleap.c: whether the leap of faith works on the move (moveleap.h). Not, as in the original, until portmain.c
   says otherwise, so a hidden run, a recording and a replay play as DOS does. The settings screen sets it from the
   window's thread. */
#include <stdatomic.h>
#include "moveleap.h"

static atomic_int on;

int moving_leap(void) { return atomic_load(&on); }
void moving_leap_set(int v) { atomic_store(&on, v != 0); }
