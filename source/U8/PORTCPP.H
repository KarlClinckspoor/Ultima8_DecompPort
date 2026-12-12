// PORTCPP.H: what lets Ultima 8's C++ compile both with Borland C++ 3.1 and with a modern
// compiler for the native port (docs/PORT-EXHUME.md). Under Borland every macro here is the
// original tokens, so the DOS build's bytes are the same and build.py's gate proves it; on the
// host it is the standard C++ that does what Borland did. KERNEL.H includes it, so every source
// sees it.
#ifndef PORTCPP_H
#define PORTCPP_H

// Exhume's portable.h, the macros and types both builds share (int16, int32 and the rest), with C
// linkage for the record and replay calls it declares, which replay.c defines in C.
extern "C" {
#include "portable.h"
}

// TEMP_REF(T, e): the temporary e, of class T, where the original binds it to a reference that
// is not const or casts it to one (FLICPLAY.C passes a MemHandle(...) to Palette::init, which
// frees it; EGG.C casts an Item(...) to Egg &). Borland 3.1 allowed both with a warning, standard
// C++ allows neither; the host gets the same temporary through a const reference, which lives
// to the end of the full expression as Borland's did.
#ifdef __TURBOC__
#define TEMP_REF(T, e) (e)
#else
#define TEMP_REF(T, e) const_cast<T &>(static_cast<const T &>(e))
#endif

// VA_FROM(ap, last): ap set to the arguments after last, a function's last named parameter.
// FONT.C finds them by hand, args = (va_list)(&format + 1), because Borland's C++ va_start gives
// every later function in the file a stack frame; on the host only va_start finds them.
#ifdef __TURBOC__
#define VA_FROM(ap, last) (ap = (va_list)(&last + 1))
#else
#define VA_FROM(ap, last) va_start(ap, last)
#endif

// FETCH(T, p): the T at the char pointer p, with p moved past it, which the usecode interpreter
// (INTER.C) writes *((int *)ip)++, a cast used as an lvalue, as Borland allowed. T is the width
// as DOS read it (int16, uint16, int32), the original type under Borland.
#ifdef __TURBOC__
#define FETCH(T, p) (*((T *)p)++)
#else
template <class T> inline T port_fetch(char *&p) { T v; memcpy(&v, p, sizeof v); p += sizeof v; return v; }
#define FETCH(T, p) port_fetch<T>(p)
#endif

// CASE_SCOPE and CASE_SCOPE_END: the braces of a case of a switch, on the host only, around a case
// that constructs an object the later cases jump past (INTER.C's YammList and Item locals).
// Borland let a jump pass the construction; standard C++ does not, unless the object's scope ends
// first. Real braces would change Borland's code (the frame's layout), so under Borland both are
// empty. HOST_ONLY(d) is a declaration the host needs where the variable's scope has ended
// (INTER.C's search next uses the finder that search start declared).
#ifdef __TURBOC__
#define CASE_SCOPE
#define CASE_SCOPE_END
#define HOST_ONLY(d)
#else
#define CASE_SCOPE {
#define CASE_SCOPE_END }
#define HOST_ONLY(d) d
#endif

// The interrupt flag. INTS_SAVE_OFF is pushf then cli, INTS_RESTORE the popf that pairs with it,
// INTS_OFF and INTS_ON a bare cli and sti; DEBUG_BREAK is int 3. On the host the runtime keeps
// the flag (and its saved copies) for the timer and sound callbacks that the port runs where DOS
// took an interrupt.
#ifdef __TURBOC__
#define INTS_SAVE_OFF asm pushf; asm cli
#define INTS_RESTORE asm popf
#define INTS_OFF asm cli
#define INTS_ON asm sti
#define DEBUG_BREAK asm int 3
#else
extern "C" void port_ints_save_off(void);
extern "C" void port_ints_restore(void);
extern "C" void port_ints_off(void);
extern "C" void port_ints_on(void);
extern "C" void port_debug_break(void);
#define INTS_SAVE_OFF port_ints_save_off()
#define INTS_RESTORE port_ints_restore()
#define INTS_OFF port_ints_off()
#define INTS_ON port_ints_on()
#define DEBUG_BREAK port_debug_break()
#endif

// A function that uses the machine stack as a stack of words (Process::checkDependencies
// evaluates its dependency list there): FRAME_STACK(n) declares, on the host, the array that
// FRAME_PUSH and FRAME_POP use in its place, n words deep.
#ifdef __TURBOC__
#define FRAME_STACK(n)
#define FRAME_PUSH(v) asm push v
#define FRAME_POP(x) asm pop x
#else
#define FRAME_STACK(n) unsigned port_frame_stack_[n]; int port_frame_top_ = 0
#define FRAME_PUSH(v) (port_frame_stack_[port_frame_top_++] = (v))
#define FRAME_POP(x) ((x) = port_frame_stack_[--port_frame_top_])
#endif

#endif
