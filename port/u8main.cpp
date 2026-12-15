/* u8main.cpp: the game's main for the port's own main (Exhume's runtime runs PORT_GAME_MAIN on the
   game's thread, from C). Ultima 8's main is void C++, so port/u8compat.h renames it
   u8_void_main; this is the int main the runtime calls, and it ends as the void main ends in DOS,
   with 0. */
#include "portgame.h"
#include "u8sel.h"

void u8_void_main(int argc, char **argv);

extern "C" int PORT_GAME_MAIN(int argc, char *argv[])
{
	u8_game_thread();
	u8_void_main(argc, argv);
	return 0;
}
