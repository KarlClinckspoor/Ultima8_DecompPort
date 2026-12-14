/* pharlap.h: the host's side of the Phar Lap layer (port/pharlap.cpp), for the port's own C++.
   The game's side is port/include/phapi.h. */
#ifndef U8_PHARLAP_H
#define U8_PHARLAP_H

#include "phapi.h"

/* Runs the routines given to DosExitList, the last added first, once each: the port calls it as
   the program ends (PORT_EXIT_CHAIN). A routine's DosExitList(EXLST_EXIT) says it is done. */
void u8_run_exit_list(void);

/* The handler the game has on an interrupt, or 0 when it is the machine's own. The port's timer
   calls interrupt 8's. */
PIHANDLER u8_int_handler(unsigned vector);

#endif
