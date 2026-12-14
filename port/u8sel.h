/* u8sel.h: which of the port's threads is the game's (port/u8sel.cpp), for the port's own C++. The
   selectors themselves are Exhume's (exhume/runtime/pharlap/protmode.h). */
#ifndef U8_SEL_H
#define U8_SEL_H

/* Called on the game's thread before its main: gives the program's image and this thread's stack
   their selectors (_DS and _SS), and sends this thread's new and malloc to the game's heap. */
void u8_game_thread(void);
int u8_on_game_thread(void);

#endif
