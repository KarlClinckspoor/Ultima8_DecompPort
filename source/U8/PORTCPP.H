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

// OWN_INLINE: inline, for a source's own body of a shared inline function where it differs from
// every other source's (ZACKCMP\DESKIP.C's Rect() and Vport()). Borland expanded it there; on the
// host it is expanded too, always, so the source never emits a copy that the linker would keep
// one of with the others'. ITEM\GLOB.C's Rect::intersects() too: GRAPHICS\CRECT.C has the
// ordinary definition, and Windows's linker refuses the two together.
#ifdef __TURBOC__
#define OWN_INLINE inline
#else
#define OWN_INLINE inline __attribute__((always_inline))
#endif

// DECL_INLINE: inline in a class's declaration of a member that some sources call without
// defining it (UI\NEWGUMP.H's NewGumpId(unsigned char, unsigned char)). Borland emitted it out of
// line where a source defined it; on the host it is declared plain, so that port/inlines.cpp's
// copy can be an ordinary (weak) definition that those calls reach.
#ifdef __TURBOC__
#define DECL_INLINE inline
#else
#define DECL_INLINE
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

// WRITABLE_LITERAL(name, text): a char * set to a string literal that the game writes through
// (INIT.C puts the language's letter in usecodeFileName). Borland kept string literals in writable
// data; the host's are read-only, so there the pointer gets an array of its own.
#ifdef __TURBOC__
#define WRITABLE_LITERAL(name, text) char *name = text
#else
#define WRITABLE_LITERAL(name, text) static char name##Text[] = text; char *name = name##Text
#endif

// PTRLONG: an unsigned long that the game keeps a far pointer in, and never saves (MemHandle). Wide
// enough for a pointer on the host.
// FAR_LONG(p) and FAR_PTR(v): a pointer as the 32 bits DOS had, and back (FAR_STORE puts one in a slot), where the 32 bits are game
// data: usecode's stack, which saves hold and scripts copy as two words. On the host they are the
// selector and offset that the port's Phar Lap layer gives every block (port/u8sel.cpp), so the low
// word of a pointer into the string heap is the string's handle, as in DOS (usecode 0x65 reads it).
#ifdef __TURBOC__
typedef unsigned long PTRLONG;
#define FAR_LONG(p) ((int32)(p))
#define FAR_PTR(v) ((char *)(v))
#define FAR_STORE(slot, p) (*(char **)(slot) = (p))
#else
typedef uintptr_t PTRLONG;
int32 port_far_long(const void *p);
char *port_far_ptr(int32 v);
#define FAR_LONG(p) port_far_long(p)
#define FAR_PTR(v) port_far_ptr(v)
#define FAR_STORE(slot, p) (*(int32 *)(slot) = port_far_long(p))
#endif

// VA_SMALL(T, ap): va_arg of a 16-bit T, which the host's caller passes as an int. VA_BEGIN is
// va_start after a 16-bit parameter, which standard C++ does not define and every host compiler does.
#ifdef __TURBOC__
#define VA_SMALL(T, ap) va_arg(ap, T)
#define VA_BEGIN(ap, last) va_start(ap, last)
#elif defined(__clang__)
#define VA_SMALL(T, ap) ((T)va_arg(ap, int))
#define VA_BEGIN(ap, last) _Pragma("clang diagnostic push") _Pragma("clang diagnostic ignored \"-Wvarargs\"") \
	va_start(ap, last) _Pragma("clang diagnostic pop")
#else
#define VA_SMALL(T, ap) ((T)va_arg(ap, int))
#define VA_BEGIN(ap, last) va_start(ap, last)
#endif

// HOST_RETURN(v): the value that DOS's caller finds in AX where the function ends with no return; v is
// what the compiled code leaves there. HOST_UNREACHED the same after a halt. Borland sees neither.
#ifdef __TURBOC__
#define HOST_RETURN(v)
#define HOST_UNREACHED(v)
#else
#define HOST_RETURN(v) return v;
#define HOST_UNREACHED(v) return v;
#endif

// ENUM16: after an enum's name, on the host, so that the enum is an int of 16 bits as in DOS. It is the
// size of every structure that holds one, and the range of the numbers the game casts to one.
#ifdef __TURBOC__
#define ENUM16
#else
#define ENUM16 : int16
#endif

// SIZE_IS(T, n): stops the compiler, Borland's or the host's, if T is not n bytes. For what the game
// reads from its files, writes to a save or steps over by a number.
#define SIZE_IS(T, n) typedef char sizeIs##T[sizeof(T) == (n) ? 1 : -1]

// Two operands in one expression, taken in the order of Borland's code, which C++ leaves open.
// POP_BOTH(pop, op): pop() op pop(), the left one popped first (the usecode interpreter). PUT_NEXT(p, v):
// *p++ = v, with v read before p moves (the shape writers: v is a distance from the entry itself).
// THEN_NEW(first, next): (first)->then(next), both of them new processes, with next made first: Borland
// evaluates a call's arguments before its object, and the process made first gets the lower pid, so
// doProcesses reaches it earlier.
#ifdef __TURBOC__
#define POP_BOTH(pop, op) (pop() op pop())
#define PUT_NEXT(p, v) (*p++ = v)
#define THEN_NEW(first, next) (first)->then(next)
#else
#define POP_BOTH(pop, op) ({ __typeof__(pop()) first_ = pop(); first_ op pop(); })
#define PUT_NEXT(p, v) ({ __typeof__(*p) next_ = v; *p++ = next_; })
#define THEN_NEW(first, next) ({ Process *made_ = next; (first)->then(made_); })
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
