/* inlines.cpp: the inline functions that a source calls and does not define. The shared headers
   declare them; each source defined, at its top, the ones it used ("Inline in the shared headers
   when this file was built"). A source built with -vi- (inline expansion off), or a virtual one,
   had Borland emit them out of line, and DOS's linker kept one copy of each, which every call
   that was not expanded reached; the copies here are those (the module named with each, from
   docs/crosswalk.csv).

   Each is weak: the sources that define the same function inline emit copies of their own where
   the host's compiler does not expand a call, and the linker keeps one of all of them. That is
   safe only because the copies agree; the sources' 539 copies of 137 functions were compared
   (docs/PORT-EXHUME.md, "The inline copies"), and the two that differ, ZACKCMP\DESKIP.C's Rect()
   and Vport(), are OWN_INLINE (PORTCPP.H), which DESKIP.C always expands. Not inline here: Clang never emits the
   complete-object constructor of an inline one apart, and a strong definition clashes with the
   inline copies on Windows. */
#include "CRECT.H"
#include "CPALETTE.H"
#include "PAL.H"
#include "NEWGUMP.H"
#include "FILESPEC.H"
#include "TEXTGUMP.H"
#include "FLEXHAND.H"
#include "U8GMPSHP.H"
#include "PROCESS.H"

#define KEPT __attribute__((weak))
// One that is not a constructor: inline, but always emitted. Windows's linker keeps one of such copies
// too, where a weak definition alone does not answer another object's call.
#define MEMBER inline __attribute__((used))

// BASECAM.C
inline void Point::set(short x, short y) { f_00 = x; f_02 = y; }
inline void Rect::set(short x1, short y1, short x2, short y2) { Point::set(x1, y1); f_04 = x2; f_06 = y2; }
KEPT Point::Point(void) {}
KEPT Rect::Rect(void) {}
KEPT Rect::Rect(short x1, short y1, short x2, short y2) { set(x1, y1, x2, y2); }

// PAL.C
KEPT RGB::RGB(void) {}

// BUTTON.C
KEPT NewGumpId::NewGumpId(unsigned char type, unsigned char id)
{
	instance = (type << 8) | id;
	f_02 = ~instance;
	f_04 = 0;
}

// DISPATCH.C
KEPT NewGumpId::NewGumpId(uint16 i) { instance = i; f_02 = ~instance; f_04 = 0; }

// FILEBOX.C
KEPT FileSpec::FileSpec(char *path, int16 attrib) { become(path, attrib); }

// WORLD.C
MEMBER void TextCheckMenuItemGump::addPullDown(PullDownGump *, unsigned char)
{
}

// U8DISPAT.C
MEMBER void *U8GumpShapeDrawer::get(int16 shape)
{
	return theGumpShapeHandler->get(theGumpShapeHandler->startHandle + shape);
}

#if defined(__APPLE__) && defined(__aarch64__)
// STATREST.C and PAL.C. A class's vtable goes with its first virtual function that is not inline. Apple's
// ARM ABI passes over one that a source makes inline after the class (elsewhere it counts), and each of these
// sources makes another one so: none had ProcessInterrupt's.
KEPT unsigned char ProcessInterrupt::checkInterrupt(uint32, uint32 &) { return 0; }
KEPT void ProcessInterrupt::interruptHandler(uint32, uint32) {}
#endif
