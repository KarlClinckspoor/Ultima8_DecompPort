// cpyvd.cpp: replaces CPYVD.ASM.
// Copies a whole 320x200 screen. The module's other routines, which fill, transform and copy a word at
// a time, are called by nothing.
#include "asmdraw.h"

// void SlamScreen(unsigned screen, void far *image)
// The selector and the pointer may be the same memory: a viewport mapped to the screen.
void SlamScreen(uint16_t screen, void *image)
{
	memmove(pm_segbase(screen), image, 320 * 200);
}
