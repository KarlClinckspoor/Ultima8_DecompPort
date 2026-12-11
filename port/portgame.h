/* portgame.h: Ultima 8's bindings for Exhume's port runtime (exhume/runtime/README.md, "The
   project's side"). port.h, compat.h, plat.h and the runtime's system C include it ahead of their
   own defaults, and compat.h brings it into the game's C too, so it declares only the port's
   names. It replaces nothing.

   So far it names only the game's main, so that the game's C compiles for the host with compat.h
   force-included (tools/portmeasure.py). The rest of the bindings (DGROUP, the exit chain, the
   window, finding the game) come with the port's link. */
#ifndef U8_PORTGAME_H
#define U8_PORTGAME_H

#define PORT_NAME "u8port"
#define PORT_GAME_MAIN u8_main          /* U8\MAIN.C's main (compat.h) */

#endif
