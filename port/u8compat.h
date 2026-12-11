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

#include "compat.h"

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

/* Borland C++'s <stdlib.h> gives C++ no max and min (the game defines its own: GRAPHICS\CPALETTE.C,
   ANIM.C), random as an inline function of one int, and abs for an int only, which an unsigned or
   long argument is converted to. compat.h's max and min are C's macros, and the host has abs for
   long too, which makes an unsigned argument ambiguous. */
#undef max
#undef min
inline int random(int num) { return (int)(((int32_t)bc_rand() * num) / (0x7FFF + 1)); }
inline int abs(unsigned x) { return abs((int)x); }
inline int abs(unsigned long x) { return abs((int)x); }

#endif
