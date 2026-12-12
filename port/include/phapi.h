/* phapi.h: the port's stand-in for the Phar Lap 286|DOS-Extender API header, which the game's C
   includes as <phapi.h>. It replaces nothing: it declares only the names the game's sources use,
   with the types their calls give them, so that the game's C compiles for the host. Phar Lap's
   own header is not in this repository and is not copied here; the port's C gives each call its
   meaning over the port's selector table (U8\DEXT286, U8\DOSFIX32, U8\KERNEL.C and the sound
   manager are the callers).

   A selector is a word, as in DOS. A real-mode address (REALPTR) is a segment and offset in one
   32-bit value, segment high. Every call returns 0 on success, else an error code. */
#ifndef U8_PHAPI_H
#define U8_PHAPI_H

#include <stdint.h>

typedef uint16_t USHORT;
typedef unsigned long ULONG;      /* the game declares its 32-bit values unsigned long */
typedef uint16_t SEL;
typedef unsigned long REALPTR;

/* The registers of a real-mode interrupt or far call (DosRealIntr: U8\KERNEL.C reads DOS's
   InDOS address from es:bx). */
typedef struct {
    USHORT ax, bx, cx, dx, si, di, ds, es;
} REGS16;

/* The registers a Borland interrupt function's frame holds, in the order Borland pushes them
   (U8\KERNEL.C's real-time interrupt handler and its saved pointers). */
typedef struct {
    USHORT bp, di, si, ds, es, dx, cx, bx, ax, ip, cs, flags;
} REGS_BINT;

/* A protected-mode interrupt handler. */
typedef void (*PIHANDLER)(REGS_BINT);

/* DosExitList's function codes, and its routines (pascal in DOS: CLEANUP, UNINITCACHE,
   FREESPANKER). */
#define EXLST_ADD  1
#define EXLST_EXIT 3
typedef void (*PEXITLIST)(USHORT);

USHORT DosAllocRealSeg(ULONG size, USHORT *para, SEL *sel);
USHORT DosMapRealSeg(USHORT para, ULONG size, SEL *sel);
USHORT DosAllocLinMem(ULONG size, ULONG *linear);
USHORT DosFreeLinMem(ULONG linear);
USHORT DosMapLinSeg(ULONG linear, ULONG size, SEL *sel);
USHORT DosFreeSeg(SEL sel);
USHORT DosGetBIOSSeg(SEL *sel);
USHORT DosExitList(USHORT code, PEXITLIST routine);
USHORT DosRealIntr(USHORT vector, REGS16 *regs, ULONG reserved, short words, ...);
USHORT DosRealFarCall(REALPTR address, REGS16 *regs, ULONG reserved, short words, ...);
USHORT DosIsRealIntr(REGS_BINT *regs);
USHORT DosSetPassToProtVec(USHORT vector, PIHANDLER handler, PIHANDLER *old, REALPTR *oldReal);
USHORT DosSetRealProtVec(USHORT vector, PIHANDLER handler, REALPTR real, PIHANDLER *old,
                         REALPTR *oldReal);

#endif
