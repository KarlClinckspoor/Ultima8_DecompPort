Ultima VIII: Pagan, native port, @VERSION@ for Windows
======================================================

A test version. It has two programs:

    u8port.exe    the game
    u8edit.exe    the editor of its maps, items, usecode and data

Nothing of the game itself is included: you need your own copy, the GOG release (U8.EXE
version 2.13, English). Unpack the whole .zip anywhere and leave its
files together. The programs are not signed, so Windows may stop them at the first start:
choose "More info", then "Run anyway".

Playing
-------

Start u8port.exe. If it does not find the game by itself, it asks for the game's folder: the
one that holds U8.EXE, STATIC, USECODE and SOUND (in GOG's, ENGLISH). It is remembered. The
game's folder is only read. Saved games, settings and logs go to %APPDATA%\u8port-beta (paste
that into Explorer's address bar; --home FOLDER or U8PORT_HOME for another).

From a terminal:

    .\u8port.exe --data "C:\GOG Games\Ultima 8\ENGLISH"

The keys and the mouse are the DOS game's, as in its manual. u8port.exe --help lists the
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

Music: with the ROM images of a Roland MT-32 or CM-32L (not included) in %APPDATA%\u8port-beta\roms,
the music is the MT-32's. Without them it is the Sound Blaster's.

Saved games are the DOS game's own format. To carry on from one, copy its U8SAVE file into
%APPDATA%\u8port-beta\SAVEGAME, and the other way round to go back to DOS. Keep a copy of saves you
care about: this is a test version.

Editing
-------

Work on a copy of the game's folder: the editor writes to it (the first time each file is
written, the original stays beside it as name.orig).

Start u8edit.exe and choose that copy, or from a terminal:

    .\u8edit.exe --data "C:\Games\copy of Ultima 8\ENGLISH"

F5 saves and starts the game on what was saved. F1 opens the manual.

Example mods
------------

The mods folder has seven small mods, for a copy of the game in any language. Put on any of
them, in any order, with Mod > Apply a Mod, or from the terminal:

    .\u8edit.exe --data "C:\Games\copy of Ultima 8\ENGLISH" --apply-mod mods\no-stalactites.u8mod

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
- The recorded sessions are played on Windows too, without a window or sound. Those two have
  been tried least: nobody has played this version on Windows yet.

Needs
-----

64-bit Windows 10 (version 1903) or 11.

Problems: https://github.com/KarlClinckspoor/Ultima8_DecompPort/issues
Please say what you did, and give what the program printed, if you started it from a terminal.

Built from commit @COMMIT@.
