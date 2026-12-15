/* u8main.cpp: the game's main for the port's own main (Exhume's runtime runs PORT_GAME_MAIN on the
   game's thread, from C). Ultima 8's main is void C++, so port/u8compat.h renames it
   u8_void_main; this is the int main the runtime calls, and it ends as the void main ends in DOS:
   C0 calls exit(0), which runs the exit list (portgame.h's PORT_EXIT_CHAIN). */
#include "portgame.h"
#include "u8sel.h"

/* The game's static constructors, in the DOS link's order (tools/portlink.py --link moves them here
   from .init_array, so that the host does not run them before its own main). */
typedef void (*Constructor)(void);
extern "C" Constructor __start_u8_init_array[], __stop_u8_init_array[];

extern "C" int PORT_GAME_MAIN(int argc, char *argv[])
{
	Constructor *c;

	u8_game_thread();
	// C0's _INIT_ records: after the extender's set-up, before main
	for (c = __start_u8_init_array; c < __stop_u8_init_array; c++)
		(*c)();
	u8_void_main(argc, argv);
	exit(0);
	return 0;
}
