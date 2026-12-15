/* portgame.h: Ultima 8's bindings for Exhume's port runtime (exhume/runtime/README.md, "The
   project's side"). port.h, compat.h, plat.h and the runtime's system C include it ahead of their
   own defaults, and compat.h brings it into the game's C too, so it declares only the port's
   names. It replaces nothing. */
#ifndef U8_PORTGAME_H
#define U8_PORTGAME_H

#define PORT_NAME "u8port"
#define PORT_GAME_MAIN u8_main          /* U8\MAIN.C's main (compat.h) */

/* exit (sys/borland.c) runs, after the C library's, the routines the game gave Phar Lap's
   DosExitList (DEXT286\CEXIT.C): the PIT, the vectors and the video mode put back */
void pharlap_run_exit_list(void);
#define PORT_EXIT_CHAIN() pharlap_run_exit_list()

/* Finding the game (sys/gamedir.c): a folder that holds the shipped U8.EXE, version 2.13, the
   build this port was made from (port/portmain.c's port_check_exe). The port reads nothing from
   U8.EXE itself; its usecode intrinsics are numbered as that build's USECODE\UNKCOFF.DAT. */
#define PORT_GAME_EXE "U8.EXE"
#define PORT_GAME_FOLDER "ULTIMA8"
#define PORT_GAME_HINTS "ultima 8", "ultima8", "pagan", "u8"
#define PORT_GAME_DESC "Ultima 8's U8.EXE, version 2.13 (the GOG release's)"
#define PORT_DATA_ENV "U8PORT_DATA"

#endif
