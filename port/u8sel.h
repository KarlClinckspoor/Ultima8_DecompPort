/* u8sel.h: the port's selectors and linear memory (port/u8sel.cpp), for the port's own C++.

   In DOS the Phar Lap 286 extender gives the game protected-mode selectors, each a descriptor with
   a 32-bit linear base and a limit, and the game's memory manager (DEXT286) makes its own by
   writing the descriptor table. The port keeps that shape: one block of host memory is the
   machine's linear memory, the descriptor table is a real table of Desc, and MK_FP, FP_SEG and
   FP_OFF (compat.h) go through it. Exhume's mem/parmap.c does the same for real-mode programs,
   where a segment is a paragraph number; this file takes its place in the link and defines the
   same names.

   Linear memory, from 0:
     00000000  low memory: the vector table, the BIOS's data at 400h, a conventional heap
               (DosAllocRealSeg), the VGA window at A0000h and the text screen at B8000h
     00110000  extended memory (DosAllocLinMem), up to U8_LINEAR_SIZE
     80000000  regions: host memory that is not in the block (the program's own data, the game
               thread's stack), given linear addresses so that their pointers have selectors
     F0000000  windows: any other host pointer the game splits, the least recently used reused

   A block of the game's heap never moves. In DOS the heap's garbage collector slides blocks down
   and rebases their selectors, which a program that keeps selector:offset pointers never sees;
   the port's pointers are host addresses and would be left behind (port/u8heap.cpp). */
#ifndef U8_SEL_H
#define U8_SEL_H

#include <stdint.h>

#define U8_EXTENDED    0x00110000u
#define U8_LINEAR_SIZE 0x06000000u      /* 96 MB; the host commits only what is touched */
#define U8_REGIONS     0x80000000u
#define U8_WINDOWS     0xF0000000u

void u8_sel_init(void);                              /* done by whatever needs it first */
void *u8_host(uint32_t linear);                      /* the host address, or 0 */
int u8_linear(const void *p, uint32_t *linear);      /* 1 if p is in linear memory or a region */

unsigned short u8_sel_map(uint32_t base, uint32_t size);  /* a new selector, as the extender makes; 0 if none */
void u8_sel_unmap(unsigned short sel);
/* FP_SEG of a pointer into base..base+size gives sel, from own to disown. */
void u8_sel_own(unsigned short sel, uint32_t base, uint32_t size);
void u8_sel_disown(unsigned short sel);

unsigned short u8_region_add(const char *name, void *base, uint32_t size);   /* its selector */

/* Called on the game's thread before its main: gives the program's image and this thread's stack
   their selectors (_DS and _SS), and sends this thread's new and malloc to the game's heap. */
void u8_game_thread(void);
int u8_on_game_thread(void);

/* PORTCPP.H's FAR_LONG and FAR_PTR are port_far_long and port_far_ptr: a pointer as DOS's 32 bits,
   selector high and offset low, and back. */

/* Where the host put the program and this thread's stack: from range[0] to range[1], which the
   caller sets to the highest and lowest address first; 0 if not known (u8image.cpp). */
extern "C" int u8_image(uintptr_t range[2]);
extern "C" int u8_stack(uintptr_t range[2]);

#endif
