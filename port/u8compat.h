/* u8compat.h: Exhume's portability layer (exhume/runtime/port/compat.h) for Ultima 8's C++,
   force-included into every game source compiled for the host in its place. It replaces nothing.

   compat.h renames the library calls whose host versions behave differently with function-like
   macros (read(f, b, n) to bc_read(f, b, n)), which suits C. Ultima 8's classes have methods of
   the same names (BaseFile::read, EventQueue::write, Process::close and the rest), and a
   function-like macro would expand them too, with the wrong arguments. So the names that are
   also methods are renamed here with object-like macros instead: every use of the name, method or
   library call, declaration or call, becomes the bc_ name, in every source alike. C++'s name
   lookup is then the same as Borland's: inside a class with a method read, an unqualified read
   is the method and ::read is the library's, as the sources already write it (U8\FILE\CFILE.C's
   ::rename). */
#ifndef U8_COMPAT_H
#define U8_COMPAT_H

/* Exhume's runtime is C, and compat.h and its stand-ins for Borland's headers declare it with no
   extern "C" of their own, so they are included here inside one. The host's headers come first,
   outside it: C++'s have templates, and after this compat.h's own includes of them do nothing. */
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <time.h>
#include <sys/types.h>
#include <sys/stat.h>
extern "C" {
#include "compat.h"
#include <alloc.h>
#include <bios.h>
#include <conio.h>
#include <dir.h>
#include <dos.h>
#include <io.h>
#include <mem.h>
}

#undef read
#undef write
#undef open
#undef close
#undef unlink
#undef rename
#undef exit
#define read bc_read
#define write bc_write
#define open bc_open
#define close bc_close
#define unlink bc_unlink
#define rename bc_rename
#define exit bc_exit

/* The game's own memory manager is behind malloc and free as well as new (DEXT286\CPROTMEM.C), and
   the kernel frees with free what it made with new: both go to the port's (port/u8heap.cpp). */
extern "C" void *u8_malloc(size_t size);
extern "C" void u8_free(void *block);
#undef malloc
#undef free
#define malloc u8_malloc
#define free u8_free

/* Borland C++'s <stdlib.h> gives C++ no max and min (the game defines its own: GRAPHICS\CPALETTE.C,
   ANIM.C), random as an inline function of one int, and abs for an int only, which an unsigned or
   long argument is converted to. compat.h's max and min are C's macros, and the host has abs for
   long too, which makes an unsigned argument ambiguous. */
#undef max
#undef min
inline int random(int num) { return (int)(((int32_t)bc_rand() * num) / (0x7FFF + 1)); }
inline int abs(unsigned x) { return abs((int)x); }
inline int abs(unsigned long x) { return abs((int)x); }

/* Borland names that the game uses and Exhume's stand-in headers do not declare. The native
   runtime gives them bodies (step 4 of docs/PORT-EXHUME.md); here they are declared, with the
   values Borland's headers give the constants, so that the sources compile for the host. */
#define _ss
#define O_DEVICE 0x2000                    /* <fcntl.h>: the handle is a device */
#define _HEAPOK 2                          /* <alloc.h>: heapcheck's all-is-well */
enum text_modes { LASTMODE = -1, BW40 = 0, C40, BW80, C80, MONO = 7, C4350 = 64 };  /* <conio.h> */
extern "C" {
void gotoxy(int x, int y);
void textmode(int mode);
void window(int left, int top, int right, int bottom);
int chsize(int handle, long size);
void ctrlbrk(int16_t (*handler)(void));
size_t _fstrlen(const char *s);
void *_fmemcpy(void *dest, const void *src, size_t n);
struct find_t {                            /* <dos.h> */
	char reserved[21];
	char attrib;
	unsigned short wr_time;
	unsigned short wr_date;
	int32_t size;
	char name[13];
};
unsigned _dos_findfirst(const char *path, unsigned attrib, struct find_t *found);
unsigned _dos_findnext(struct find_t *found);
void _dos_getdrive(uint16_t *drive);
}
/* Borland's setvect and getvect take and give an interrupt function of any arguments, void
   interrupt (*)(...), which C++ keeps apart from Exhume's void (*)(). */
void setvect(int intno, void (*isr)(...));

/* Formatted text with Borland's sizes: %ld is 32 bits and %d reads 16 from scanf (port/u8format.cpp).
   Object-like, as Font and others have a printf of their own. */
extern "C" {
int u8_printf(const char *format, ...);
int u8_fprintf(FILE *file, const char *format, ...);
int u8_sprintf(char *to, const char *format, ...);
int u8_vsprintf(char *to, const char *format, va_list args);
int u8_scanf(const char *format, ...);
int u8_sscanf(const char *from, const char *format, ...);
}
#undef printf
#undef fprintf
#undef sprintf
#undef vsprintf
#undef scanf
#undef sscanf
#define printf u8_printf
#define fprintf u8_fprintf
#define sprintf u8_sprintf
#define vsprintf u8_vsprintf
#define scanf u8_scanf
#define sscanf u8_sscanf

/* Ultima 8's main is void (MAIN.C), and UPROCESS.C declares it so. compat.h declares the game's
   main as int PORT_GAME_MAIN(int, char **), which C++ cannot overload on the return type, so the
   game's main is renamed once more here, to a void function, and the port's u8main.cpp gives
   PORT_GAME_MAIN, which calls it. */
#undef main
#define main u8_void_main
void u8_void_main(int argc, char **argv);

#endif
