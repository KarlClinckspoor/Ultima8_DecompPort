Ultima VIII: Pagan, native port, @VERSION@ for Linux
====================================================

A test version. It has two programs:

    ./u8port    the game
    ./u8edit    the editor of its maps, items, usecode and data

Nothing of the game itself is included: you need your own copy, the GOG release (U8.EXE
version 2.13, English). Unpack this folder anywhere and leave its files together.

Playing
-------

    ./u8port --data "/path/to/Ultima 8/ENGLISH"

The folder is the one that holds U8.EXE, STATIC, USECODE and SOUND. It is remembered, so the
next time ./u8port is enough. The game's folder is only read. Saved games, settings and logs
go to ~/.u8port-beta (--home FOLDER or U8PORT_HOME for another).

The keys and the mouse are the DOS game's, as in its manual. ./u8port --help lists the
options: --scale N makes the window larger (3 to begin with).

F11 opens the settings. Two comforts that the DOS game does not have are on at first: the
Avatar reaches twice as far, and the leap of faith at Windy Point also works on the move. The
Enhancements tab turns them off.

The Fixes tab opens the list of example mods in u8edit. The Game tab connects the running
game to u8edit, and records a session for a bug report. The Cheats tab has the game's own
cheats.

On the Game tab, "Open in Cartographer" shows where your Avatar has
been, on the maps of the Ultima Cartographer web site, in your browser. Your journey is not
sent to the site's server.

Music: with the ROM images of a Roland MT-32 or CM-32L (not included) in ~/.u8port-beta/roms,
the music is the MT-32's. Without them it is the Sound Blaster's.

Saved games are the DOS game's own format. To carry on from one, copy its U8SAVE file into
~/.u8port-beta/SAVEGAME, and the other way round to go back to DOS. Keep a copy of saves you
care about: this is a test version.

Editing
-------

Work on a copy of the game's folder: the editor writes to it (the first time each file is
written, the original stays beside it as name.orig).

    ./u8edit --data "/path/to/a copy of Ultima 8/ENGLISH"

F5 saves and starts the game on what was saved. F1 opens the manual.

Example mods
------------

The mods folder has seven small mods, for a copy of the game in any language. Put on any of
them, in any order, with Mod > Apply a Mod, or from the terminal:

    ./u8edit --data "/path/to/a copy of Ultima 8/ENGLISH" --apply-mod mods/no-stalactites.u8mod

    no-spitter-fire                 fire spitters throw no fire
    no-stalactites                  stalactites do not fall
    no-crumbling-floors-over-lava   floors over lava hold
    no-sinking-stones               stepping stones stay up, in water and in lava
    no-disappearing-platforms       platforms that come and go stay
    easier-pentacle                 candles and reagents may lie further from their places
    map-and-script-fixes            faults in the game's own maps and scripts

Start a new game after putting them on. Only easier-pentacle also goes with a game begun
before it.

What is not there yet
---------------------

- No person has played this version from beginning to end. A script has, with jumps to the
  next place within a map. That whole game, and 59 shorter recorded sessions, give the same
  results as the DOS game.
- On Linux, only x86-64. The Windows and macOS packages are newer and have been tried less.

Needs
-----

64-bit Linux with glibc 2.35 or newer (Ubuntu 22.04, Debian 12, Fedora 36 or later), X11 or
Wayland.

Problems: https://github.com/KarlClinckspoor/Ultima8_DecompPort/issues
Please say what you did, and give what the program printed in the terminal.

Built from commit @COMMIT@.
