// flags: -P -3 -O -Ob -Oe -Og -Oi -Ol -Om -Ov -Z -G -k- -d -r- -zCKERNEL_TEXT
// name: RPDUMP.C
// replay: only

// The game's sections of each dump that Exhume's replay.c writes (STATE.OUT), for RPGAME.H's
// RP_DUMP: the replay DOS build links this file (build.py --replay), and so will the port, so that
// a dump from each holds the same bytes for the same state. The retail build never compiles it.
//
// replay.c is C and writes a section from contiguous bytes (dump_far), so each section here is
// given as its tag, its length and its pieces, each piece bytes as they lie in memory; a section
// whose fields do not lie together is put together in a small buffer first. A section whose data
// does not exist yet is written with length 0.
//
//   TIME  u32 Kernel::theCurrentTick, u32 systemTimer->ticks (0 with no system timer)
//   ITEM  the ten ItemData arrays, MAX_ITEMS (9216) entries each, in this order: xArray u16,
//         yArray u16, zArray u8, typeArray u16, frameArray u8, statusArray u16, qArray u16,
//         npcNumArray u8, mapNumArray u8, nextArray u16: 147456 bytes, or 0 before ItemData::init
//   NPC   Npc::npcData as stored, 256 records of 49 bytes: 12544 bytes, or 0
//   FLAG  GlobalFlag::bits, 400h bytes, or 0
//   BRND  Borland's rand's seed, u32: random(n) in ITEM.C, ANIMCALL.C and others; RAND is
//         RANDINT.ASM's, the generator of urandom(n)
//
// The common sections follow them (RPGAME.H): RAND, NULL, CNTS, and in a full dump PAL and SCRN.

#include <dos.h>
#include <stdlib.h>
#include <phapi.h>
#include "ITEMDATA.H"
#include "NPC.H"
#include "FLAG.H"
#include "KERNEL.H"
#include "SYSTIMER.H"
#include "CEXIT.H"
#include "INIT.H"

#define DUMP_NPCS 256

#ifndef __TURBOC__
extern "C" uint32 port_rand_seed(void);	// Exhume's sys/borland.c
#endif

// The NPC section is Borland's layout, 49 bytes a record, byte packed; the port, whose compiler
// lays NpcData out its own way, will write the same bytes field by field.
#ifdef __TURBOC__
typedef char rpCheckNpcSize[sizeof(NpcData) == 49 ? 1 : -1];
#endif

static unsigned char timeBytes[8];
static unsigned char seedBytes[4];

// The seed is a static of the C library; srand's code stores its low word last, mov [Seed],ax.
static unsigned long borlandSeed(void)
{
#ifdef __TURBOC__
	unsigned char far *code = (unsigned char far *) srand;

	return code[12] == 0xA3 ? *(unsigned long far *) MK_FP(_DS, code[13] | code[14] << 8) : 0;
#else
	return port_rand_seed();
#endif
}

static int itemsPresent(void)
{
	return ItemData::xArray && ItemData::yArray && ItemData::zArray && ItemData::typeArray
		&& ItemData::frameArray && ItemData::statusArray && ItemData::qArray
		&& ItemData::npcNumArray && ItemData::mapNumArray && ItemData::nextArray;
}

static void put32(unsigned char *p, unsigned long v)
{
	p[0] = (unsigned char) v;
	p[1] = (unsigned char) (v >> 8);
	p[2] = (unsigned char) (v >> 16);
	p[3] = (unsigned char) (v >> 24);
}

extern "C" int u8RpLevel(void)
{
	return itemsPresent();
}

extern "C" int u8RpSections(void)
{
	return 5;
}

extern "C" char *u8RpTag(int s)
{
	static char *tags[5] = {"TIME", "ITEM", "NPC ", "FLAG", "BRND"};

	return tags[s];
}

extern "C" unsigned long u8RpLength(int s)
{
	switch (s)
	{
	case 0:
		return 8;
	case 1:
		return itemsPresent() ? MAX_ITEMS * 16UL : 0;
	case 2:
		return Npc::npcData ? DUMP_NPCS * (unsigned long) sizeof(NpcData) : 0;
	case 3:
		return GlobalFlag::bits ? 0x400 : 0;
	case 4:
		return 4;
	}
	return 0;
}

// Piece k of section s: 1 with *p and *n set, 0 when the section has no more.
extern "C" int u8RpPiece(int s, int k, unsigned char far **p, unsigned long *n)
{
	switch (s)
	{
	case 0:
		if (k)
			return 0;
		put32(timeBytes, Kernel::theCurrentTick);
		put32(timeBytes + 4, systemTimer ? systemTimer->ticks : 0);
		*p = timeBytes;
		*n = 8;
		return 1;
	case 1:
		if (!itemsPresent())
			return 0;
		switch (k)
		{
		case 0: *p = (unsigned char far *) ItemData::xArray; *n = MAX_ITEMS * 2UL; return 1;
		case 1: *p = (unsigned char far *) ItemData::yArray; *n = MAX_ITEMS * 2UL; return 1;
		case 2: *p = (unsigned char far *) ItemData::zArray; *n = MAX_ITEMS; return 1;
		case 3: *p = (unsigned char far *) ItemData::typeArray; *n = MAX_ITEMS * 2UL; return 1;
		case 4: *p = (unsigned char far *) ItemData::frameArray; *n = MAX_ITEMS; return 1;
		case 5: *p = (unsigned char far *) ItemData::statusArray; *n = MAX_ITEMS * 2UL; return 1;
		case 6: *p = (unsigned char far *) ItemData::qArray; *n = MAX_ITEMS * 2UL; return 1;
		case 7: *p = (unsigned char far *) ItemData::npcNumArray; *n = MAX_ITEMS; return 1;
		case 8: *p = (unsigned char far *) ItemData::mapNumArray; *n = MAX_ITEMS; return 1;
		case 9: *p = (unsigned char far *) ItemData::nextArray; *n = MAX_ITEMS * 2UL; return 1;
		}
		return 0;
	case 2:
		if (k || !Npc::npcData)
			return 0;
		*p = (unsigned char far *) Npc::npcData;
		*n = DUMP_NPCS * (unsigned long) sizeof(NpcData);
		return 1;
	case 3:
		if (k || !GlobalFlag::bits)
			return 0;
		*p = (unsigned char far *) GlobalFlag::bits;
		*n = 0x400;
		return 1;
	case 4:
		if (k)
			return 0;
		put32(seedBytes, borlandSeed());
		*p = seedBytes;
		*n = 4;
		return 1;
	}
	return 0;
}

#ifdef __TURBOC__
// Phar Lap 286 runs the game in protected mode, where selector 0 faults: the real-mode interrupt
// vector table and the VGA's 64 KB at A000h each get a selector of their own, made once.
static unsigned ivtSelector, vgaSelector;

extern "C" unsigned char far *u8RpIvt(void)
{
	if (!ivtSelector)
		DosMapRealSeg(0, 0x400L, (PSEL) &ivtSelector);
	return (unsigned char far *) MK_FP(ivtSelector, 0);
}

extern "C" unsigned u8RpVga(void)
{
	if (!vgaSelector)
		DosMapRealSeg(0xA000, 0x10000L, (PSEL) &vgaSelector);
	return vgaSelector;
}
#endif

// What the game does on its way out (CEXIT.C's Exit, without its exit): replay.c's RP_SHUTDOWN,
// before it exits.
extern "C" int u8RpShutdown(void)
{
	ExitSystem::exit();
	SimpleExitSystem::exit();
	return 0;
}
