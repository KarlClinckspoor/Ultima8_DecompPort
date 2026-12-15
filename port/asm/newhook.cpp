/* newhook.cpp: NEWHOOK.ASM, the mouse driver's event hook (mouseHook), which ran the mouse handlers
   on a stack of its own and set fakeStackOverflowFlag when they overran it. The port, as the replay
   build, installs no hook (port/cmouse.cpp): the dispatcher's poll hands the events to the handlers
   on the game's stack (DISPATCH.C's rpMouse). What is left is the flag CMOUSE.C reads, which nothing
   sets. */
#include "CMOUSE.H"

int16 fakeStackOverflowFlag = 0;
