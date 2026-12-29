/* u8main.cpp: the game's main for the port's own main (Exhume's runtime runs PORT_GAME_MAIN on the
   game's thread, from C). Ultima 8's main is void C++, so port/u8compat.h renames it
   u8_void_main; this is the int main the runtime calls, and it ends as the void main ends in DOS:
   C0 calls exit(0), which runs the exit list (portgame.h's PORT_EXIT_CHAIN). */
#include "portgame.h"
#include "u8sel.h"

/* The game's static constructors, in the DOS link's order (tools/portlink.py --link writes this
   table, which ends with 0, and takes them from the host's list, which would run them before its main). */
typedef void (*Constructor)(void);
extern "C" const Constructor u8_constructors[];

/* What the game's objects ask of __cxa_atexit (on Windows, atexit), by tools/portlink.py: nothing. The game puts itself away
   in uninit (INIT.C) and the exit list. Its destructors at the host's exit would run on the main thread
   while the game's own is stopped somewhere, or, on a forced end, still going. */
extern "C" int u8_no_destructor(void (*)(void *), void *, void *) { return 0; }
extern "C" int u8_no_atexit(void (*)(void)) { return 0; }

extern "C" int PORT_GAME_MAIN(int argc, char *argv[])
{
	const Constructor *c;

	u8_game_thread();
	// C0's _INIT_ records: after the extender's set-up, before main
	for (c = u8_constructors; *c; c++)
		(*c)();
	u8_void_main(argc, argv);
	exit(0);
	return 0;
}
