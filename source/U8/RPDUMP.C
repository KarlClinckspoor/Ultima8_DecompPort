// flags: -P -2 -O -Ob -Oe -Og -Oi -Ol -Om -Ov -Z -G -k- -d -r- -zCKERNEL_TEXT
// name: RPDUMP.C
// replay: only

// The replay build's state dump: STATE.OUT in the current directory, exactly as
// ultima8-portable/docs/EQUIVALENCE.md section 4 (with the clarifications of revision 1.1 and the
// binding notes of 6c) lays it out, read from the DOS program's own structures. REPLAY.C calls
// rp_dump_checkpoint at every checkpoint (section 5) and rp_dump_close after the final one.
//
//   file       = "U8ST" u16 version(1) u16 reserved(0)  checkpoint*
//   checkpoint = "CHK " u32 index  u32 game_ms  u8 kind  section*  "END " u32 0
//   section    = tag[4]  u32 length  bytes[length]
//
// Every field is written explicitly, little-endian, at its contract width (the x86 is
// little-endian, so an array of u16 in memory is already the u16 stream the contract asks for and
// is written as it lies). Only NpcData goes "as stored", with the contract's masks.
//
// Segments (contract 6b): no segment of its own. The code goes into KERNEL_TEXT (the flags line),
// the few statics into DGROUP (about 40 bytes plus the tag strings), and the write buffer and the
// palette buffer are allocated at the first checkpoint. No far array.
//
// File I/O: plain DOS handle calls (_dos_creat, _dos_write, _dos_close), never the game's file
// classes; no hooked library name is used here (RPHOOK.H is not included).
//
// ---------------------------------------------------------------- the layout, field by field
//
// SEED  u32 GetRandomSeed()                  RANDINT.ASM `seed` (dd), as the port's GetRandomSeed
//       u32 Borland rand state               the static `Seed` (long) of CL.LIB's RAND module. It
//                                            has no public name; its DGROUP offset is read from
//                                            the first instructions of rand() (mov cx,[Seed+2];
//                                            mov bx,[Seed]), see randSeed(). Port: u8_rand_state()
// TIME  u32 systemTimer->ticks, 0 if none    systemTimer is reset to 0 by SystemTimer::freeMemory
//       u32 Kernel::theCurrentTick
//       if theGameTime is a live process:    u32 loops, i16 pause, u8 hourChanged
//       if theAnimation is a live process:   u32 f_38, i32 f_3c, f_40, f_44, f_48, u8 f_4c, u8 f_4d
//                                            DOS never resets theGameTime / theAnimation (they
//                                            dangle once the kernel frees its processes), so
//                                            "exists" is tested as: the pointer is one of
//                                            Kernel::processList's entries. The port tests the
//                                            pointer alone (a difference in the final after a game
//                                            exit: see the report)
// ITEM  u8 present                           all ten ItemData arrays non-null (ItemData::init
//                                            allocates them together)
//       10 x MAX_ITEMS (9216):               xArray u16, yArray u16, zArray u8, typeArray u16,
//                                            frameArray u8, statusArray u16, qArray u16,
//                                            npcNumArray u8, mapNumArray u8, nextArray u16
//                                            = 1 + 9216 * 16 = 147457 bytes
// NPC   u8 present                           Npc::npcData != 0
//       256 x 49 bytes                       Npc::npcData[i] as stored (Borland layout, byte
//                                            packed: checked below), offset 10 (pad_0a) and
//                                            12..26 (pad_0c) written as 0 = 12545 bytes
// FLAG  0x400 bytes                          GlobalFlag::bits, length 0 if null
// PROC  (kernelReadable(): processList != 0 and not inside Kernel::load; else length 0)
//       u16 Kernel::maxProcesses, u16 Kernel::totalProcesses, u8 Kernel::currentPriority
//       per slot i < maxProcesses with Kernel::isProcess(processList[i]) (non-null):
//       u16 i, u16 pid, u16 ref, u16 processType (an enum: int, 16 bits), u8 priority (the whole
//       byte, as stored), i32 result, u16 flags, u16 f_10, u16 messageGroups,
//       u16 n + n x u16 dependList.data[], u16 m + m x u16 notifyList.data[]
//       (n = count when data != 0, else 0). Not written: the vtable pointer, pad_09,
//       allocations, the lists' linearType and data pointer
// UCOD  (kernelReadable(), else length 0; length 0 with no usecode process)
//       per slot, in slot order, a process whose vtable pointer is UnkProcess's and that is not
//       a phantom (isUnkProcess; contract revision 1.5):
//       u16 pid, u16 unit, u16 FP_OFF(routine.ip) (exactly what UnkProcess::save writes),
//       u16 thisOffset, u8 thisSize, u8 finished, u8 running, u8 routine.suspended
// CAM   (theCamera != 0, else length 0: clarification 3; the port writes it always)
//       u16 Camera::_x, u16 _y, u8 _z, i16 _h, i16 _v, i16 _roof, u16 centeredOn,
//       i8 quakeMagnitude, quakeX, quakeY, quakeDX, quakeDY, u8 catchingAvatar = 19 bytes
// MAP   (the item arrays present, else length 0)
//       u16 ItemCache::mapIn (-1 as 0xFFFF), u16 xArray[1], u16 yArray[1], u8 zArray[1],
//       u8 mapNumArray[1] = 8 bytes
// SCR   kinds 1, 2, 3: 64000 bytes of VGA memory, A000:0000 through VgaScreenDescriptor (the
//       selector the game itself draws and slams through; 0 before SetVgaScreenDescriptor, and
//       then 64000 zero bytes are written), then 768 bytes: the DAC read back with the game's
//       own GETCOLORBANKRGB(0, 256, ...) (GETRGB.ASM: ports 3C7h/3C9h, 6-bit values). Kind 0,
//       and a final written after the game's own exit: length 0 (revision 1.5). The DAC is
//       zeroed after the mode-13h set (rp_video_mode_set), as the port's palette starts
// CALL  8 x u32 from REPLAY.C (rp_call_counts): pumps, events taken, values read by tag 1..5,
//       periodic checkpoints; all as of just before this checkpoint (6c)

// Inline assembly goes through TASM (unkProcessVtable names a symbol C++ cannot spell).
#pragma inline

#include <dos.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include "ITEM.H"
#include "ITEMCACH.H"
#include "ITEMDATA.H"
#include "NPC.H"
#include "FLAG.H"
#include "KERNEL.H"
#include "UPROCESS.H"
#include "GAMETIME.H"
#include "SYSTIMER.H"
#include "CAMERA.H"
#include "RPDUMP.H"
#include "REPLAY.H"

// GRAPHICS\CVPORT.H and GRAPHICS\CPALETTE.H declare these; their headers pull in the graphics
// classes, so the two declarations are repeated here (C linkage: no mangled name to match).
extern unsigned VgaScreenDescriptor;
extern "C" void pascal GETCOLORBANKRGB(unsigned char, short, void far *);
extern "C" long GetRandomSeed(void);

// ---------------------------------------------------------------- layout checks (compile time)

// A negative array size fails the compile when a layout the dump relies on is not as written.
typedef char rpCheckNpcSize[sizeof(NpcData) == 49 ? 1 : -1];
typedef char rpCheckNpcPad0a[offsetof(NpcData, pad_0a) == 10 ? 1 : -1];
typedef char rpCheckNpcPad0c[offsetof(NpcData, pad_0c) == 12 && sizeof(((NpcData *)0)->pad_0c) == 15 ? 1 : -1];
typedef char rpCheckNpcEquip[offsetof(NpcData, equip) == 29 ? 1 : -1];
typedef char rpCheckNpcMana[offsetof(NpcData, mana) == 45 ? 1 : -1];
// The vtable pointer is Process's first word (near: an offset into DGROUP); pid follows it.
typedef char rpCheckVptr[offsetof(Process, pid) == 2 ? 1 : -1];

#define DUMP_VERSION 1
#define DUMP_NPCS 256
#define SCREEN_BYTES 64000U
#define PALETTE_BYTES 768
#define BUFFER_SIZE 4096

// ---------------------------------------------------------------- output

static int outFile = -1;
static int outDead;              // a write failed or the file is closed: nothing more is written
static unsigned char *outBuffer; // BUFFER_SIZE bytes
static unsigned outLength;
static unsigned char *palette;   // 2 + PALETTE_BYTES bytes (see screenSection)
static int gameExited;           // rp_dump_game_exited: the next final has no screen

// A write that failed, or anything else that would leave STATE.OUT short or wrong: the file is
// closed, nothing more is written, and the replay ends with the reason (REPLAY.C, exit code 1).
static void fail(const char far *why)
{
	if (outFile >= 0)
		_dos_close(outFile);
	outFile = -1;
	outDead = 1;
	rp_dump_failed(why);
}

static void flush(void)
{
	unsigned wrote;

	if (outDead || outLength == 0)
	{
		outLength = 0;
		return;
	}
	if (_dos_write(outFile, outBuffer, outLength, &wrote) != 0 || wrote != outLength)
	{
		outLength = 0;
		fail("dump: writing STATE.OUT failed (disk full?)");
		return;
	}
	outLength = 0;
}

static void put(const void far *bytes, unsigned long length)
{
	const unsigned char far *p = (const unsigned char far *) bytes;

	while (length > 0 && !outDead)
	{
		unsigned n;

		if (outLength == 0 && length >= BUFFER_SIZE)
		{
			// Large runs go straight from where they lie.
			unsigned wrote;

			n = length > 0xF000UL ? 0xF000U : (unsigned) length;
			if (_dos_write(outFile, (void far *) p, n, &wrote) != 0 || wrote != n)
			{
				fail("dump: writing STATE.OUT failed (disk full?)");
				return;
			}
		}
		else
		{
			n = BUFFER_SIZE - outLength;
			if ((unsigned long) n > length)
				n = (unsigned) length;
			_fmemcpy(outBuffer + outLength, p, n);
			outLength += n;
			if (outLength == BUFFER_SIZE)
				flush();
		}
		p += n;
		length -= n;
	}
}

static void putZeros(unsigned long length)
{
	while (length > 0 && !outDead)
	{
		unsigned n = BUFFER_SIZE - outLength;

		if ((unsigned long) n > length)
			n = (unsigned) length;
		_fmemset(outBuffer + outLength, 0, n);
		outLength += n;
		if (outLength == BUFFER_SIZE)
			flush();
		length -= n;
	}
}

static void u8(unsigned char v)
{
	put(&v, 1);
}

static void u16(unsigned v)
{
	unsigned char b[2];

	b[0] = (unsigned char) v;
	b[1] = (unsigned char) (v >> 8);
	put(b, 2);
}

static void u32(unsigned long v)
{
	unsigned char b[4];

	b[0] = (unsigned char) v;
	b[1] = (unsigned char) (v >> 8);
	b[2] = (unsigned char) (v >> 16);
	b[3] = (unsigned char) (v >> 24);
	put(b, 4);
}

static void section(const char *tag, unsigned long length)
{
	put(tag, 4);
	u32(length);
}

// ---------------------------------------------------------------- tests

// The kernel's list can be read: it exists, and Kernel::load is not in the middle of replacing
// it. Kernel::load reads the kernel's statics from the save in one record, from processList up
// to and including magicNumberEnd (157 bytes: processList at 0094:8BD0, magicNumberEnd at
// 0094:8C6C), so from then until its end processList may name the saving session's memory and
// the processes read back have their lists' stale data pointers; magicNumberEnd is 0xED in
// that window (Kernel::save wrote it so) and set back to 0xEC at the end of load. Kernel::save
// holds 0xED too while it writes; a final written there loses PROC and UCOD as well.
static int kernelReadable(void)
{
	return Kernel::processList != 0 && Kernel::magicNumberEnd != 0xED;
}

// A pointer the kernel holds now: one of processList's entries. Compares pointers only, so a
// dangling one is never read.
static int liveProcess(const void far *object)
{
	unsigned i;

	if (object == 0 || !kernelReadable())
		return 0;
	for (i = 0; i < Kernel::maxProcesses; i++)
		if ((const void far *) Kernel::processList[i] == object)
			return 1;
	return 0;
}

// UnkProcess's vtable: the public symbol @UnkProcess@ (U8.MAP lists it as "UnkProcess::"), a
// near table in DGROUP. A Process's first word is its vtable pointer (offset 0, checked above),
// set by the constructors and kept by Kernel::load, which reads each process back byte for byte.
static unsigned unkProcessVtable(void)
{
	asm	EXTRN	@UnkProcess@:WORD
	asm	mov	ax, offset DGROUP:@UnkProcess@
	return _AX;
}

// A UCOD row (contract revision 1.5): an UnkProcess that is not a phantom. A terminated
// process stays in processList as a phantom until freePhantoms, and Borland's destructor leaves
// the vtable pointer as it was, so the vtable test alone would list it; the port's dynamic_cast
// does not.
static int isUnkProcess(Process *p)
{
	return Kernel::isProcess(p) && *(unsigned far *) p == unkProcessVtable() && !p->isPhantom();
}

// Borland's rand(): static long Seed in its module's _DATA (DGROUP). rand begins
//   8B 0E lo hi    mov cx, word ptr [Seed + 2]
//   8B 1E lo hi    mov bx, word ptr [Seed]
// so the second displacement is Seed's DGROUP offset. (Code segments are readable under the
// extender: Borland's switch tables are read through CS.) 0 if rand does not begin that way.
static int randSeedFound;
static unsigned randSeedOffset;

static unsigned long randSeed(void)
{
	if (randSeedFound == 0)
	{
		const unsigned char far *code = (const unsigned char far *) rand;
		unsigned high = code[2] | (unsigned) code[3] << 8;
		unsigned low = code[6] | (unsigned) code[7] << 8;

		randSeedFound = -1;
		if (code[0] == 0x8B && code[1] == 0x0E && code[4] == 0x8B && code[5] == 0x1E && high == low + 2)
		{
			randSeedFound = 1;
			randSeedOffset = low;
		}
	}
	if (randSeedFound < 0)
	{
		fail("dump: rand() does not begin as CL.LIB's does; the Borland rand state cannot be read");
		return 0;
	}
	// DGROUP's selector: the segment of any static here.
	return *(unsigned long far *) MK_FP(FP_SEG(&randSeedFound), randSeedOffset);
}

static int itemsPresent(void)
{
	return ItemData::xArray && ItemData::yArray && ItemData::zArray && ItemData::typeArray
		&& ItemData::frameArray && ItemData::statusArray && ItemData::qArray
		&& ItemData::npcNumArray && ItemData::mapNumArray && ItemData::nextArray;
}

static unsigned listLength(List &l)
{
	return l.isAllocated() ? l.count : 0;
}

// ---------------------------------------------------------------- sections

static void seedSection(void)
{
	section("SEED", 8);
	u32((unsigned long) GetRandomSeed());
	u32(randSeed());
}

static void timeSection(void)
{
	int gameTime = liveProcess(theGameTime);
	int animation = liveProcess(theAnimation);
	SystemTimer *timer = liveProcess(systemTimer) ? systemTimer : 0;

	section("TIME", 8 + (gameTime ? 7 : 0) + (animation ? 22 : 0));
	u32(timer ? timer->ticks : 0);
	u32(Kernel::theCurrentTick);
	if (gameTime)
	{
		u32(theGameTime->loops);
		u16(theGameTime->pause);
		u8(theGameTime->hourChanged);
	}
	if (animation)
	{
		u32(theAnimation->f_38);
		u32(theAnimation->f_3c);
		u32(theAnimation->f_40);
		u32(theAnimation->f_44);
		u32(theAnimation->f_48);
		u8(theAnimation->f_4c);
		u8(theAnimation->f_4d);
	}
}

static void itemSection(void)
{
	if (!itemsPresent())
	{
		section("ITEM", 1);
		u8(0);
		return;
	}
	section("ITEM", 1 + (unsigned long) MAX_ITEMS * 16);
	u8(1);
	put(ItemData::xArray, MAX_ITEMS * 2UL);
	put(ItemData::yArray, MAX_ITEMS * 2UL);
	put(ItemData::zArray, MAX_ITEMS);
	put(ItemData::typeArray, MAX_ITEMS * 2UL);
	put(ItemData::frameArray, MAX_ITEMS);
	put(ItemData::statusArray, MAX_ITEMS * 2UL);
	put(ItemData::qArray, MAX_ITEMS * 2UL);
	put(ItemData::npcNumArray, MAX_ITEMS);
	put(ItemData::mapNumArray, MAX_ITEMS);
	put(ItemData::nextArray, MAX_ITEMS * 2UL);
}

static void npcSection(void)
{
	unsigned i;
	unsigned char record[sizeof(NpcData)];

	if (Npc::npcData == 0)
	{
		section("NPC ", 1);
		u8(0);
		return;
	}
	section("NPC ", 1 + (unsigned long) DUMP_NPCS * sizeof(NpcData));
	u8(1);
	for (i = 0; i < DUMP_NPCS; i++)
	{
		_fmemcpy(record, &Npc::npcData[i], sizeof record);
		// Masked (contract section 4): pad_0a and pad_0c.
		record[offsetof(NpcData, pad_0a)] = 0;
		memset(record + offsetof(NpcData, pad_0c), 0, sizeof Npc::npcData[i].pad_0c);
		put(record, sizeof record);
	}
}

static void flagSection(void)
{
	if (GlobalFlag::bits == 0)
	{
		section("FLAG", 0);
		return;
	}
	section("FLAG", 0x400);
	put(GlobalFlag::bits, 0x400);
}

// PROC and UCOD are built in memory with interrupts off, then written. The timer interrupt is
// live in this build (until the deferral package): its real-time processes change the kernel's
// lists between two reads, and a section measured in one pass and written in another came out
// longer than its length. SECTION_BYTES is far above what 100 slots with their lists use.
#define SECTION_BYTES 16384U
static unsigned char *sectionBuffer;
static unsigned sectionLength;
static int sectionOverflow;

static void m8(unsigned char v)
{
	if (sectionLength >= SECTION_BYTES)
	{
		sectionOverflow = 1;
		return;
	}
	sectionBuffer[sectionLength++] = v;
}

static void m16(unsigned v)
{
	m8((unsigned char) v);
	m8((unsigned char) (v >> 8));
}

static void m32(unsigned long v)
{
	m16((unsigned) v);
	m16((unsigned) (v >> 16));
}

static void mList(List &l)
{
	unsigned n = listLength(l);
	unsigned i;

	m16(n);
	for (i = 0; i < n; i++)
		m16(l.data[i]);
}

static void kernelSections(void)
{
	unsigned procLength = 0, i;
	Process *p;
	UnkProcess *u;

	if (sectionBuffer == 0)
	{
		sectionBuffer = (unsigned char *) malloc(SECTION_BYTES);
		if (sectionBuffer == 0)
		{
			fail("dump: no memory for the PROC and UCOD buffer");
			return;
		}
	}
	sectionLength = 0;
	sectionOverflow = 0;
	asm	pushf
	asm	cli
	if (kernelReadable())
	{
		m16(Kernel::maxProcesses);
		m16(Kernel::totalProcesses);
		m8(Kernel::currentPriority);
		for (i = 0; i < Kernel::maxProcesses; i++)
		{
			p = Kernel::processList[i];
			if (!Kernel::isProcess(p))
				continue;
			m16(i);
			m16(p->pid);
			m16(p->ref);
			m16((unsigned) p->processType);
			m8(p->priority);
			m32((unsigned long) p->result);
			m16(p->flags);
			m16(p->f_10);
			m16(p->messageGroups);
			mList(p->dependList);
			mList(p->notifyList);
		}
		procLength = sectionLength;
		for (i = 0; i < Kernel::maxProcesses; i++)
		{
			if (!isUnkProcess(Kernel::processList[i]))
				continue;
			u = (UnkProcess *) Kernel::processList[i];
			m16(u->pid);
			m16(u->unit);
			// As UnkProcess::save writes it: offset = (unsigned) routine.ip.
			m16(FP_OFF(u->routine.ip));
			m16(u->thisOffset);
			m8(u->thisSize);
			m8(u->finished);
			m8(u->running);
			m8(u->routine.suspended);
		}
	}
	asm	popf
	if (sectionOverflow)
	{
		fail("dump: the PROC and UCOD sections exceed RPDUMP.C's 16 KB buffer");
		return;
	}
	section("PROC", procLength);
	put(sectionBuffer, procLength);
	section("UCOD", sectionLength - procLength);
	put(sectionBuffer + procLength, sectionLength - procLength);
}

static void cameraSection(void)
{
	if (theCamera == 0)
	{
		section("CAM ", 0);
		return;
	}
	section("CAM ", 19);
	u16(Camera::_x);
	u16(Camera::_y);
	u8(Camera::_z);
	u16(Camera::_h);
	u16(Camera::_v);
	u16(Camera::_roof);
	u16(Camera::centeredOn);
	u8(Camera::quakeMagnitude);
	u8(Camera::quakeX);
	u8(Camera::quakeY);
	u8(Camera::quakeDX);
	u8(Camera::quakeDY);
	u8(Camera::catchingAvatar);
}

static void mapSection(void)
{
	if (!itemsPresent())
	{
		section("MAP ", 0);
		return;
	}
	section("MAP ", 8);
	u16((unsigned) ItemCache::mapIn);
	u16(ItemData::xArray[1]);
	u16(ItemData::yArray[1]);
	u8(ItemData::zArray[1]);
	u8(ItemData::mapNumArray[1]);
}

static void screenSection(int kind)
{
	// No screen in a light checkpoint, nor in a final written after the game's own exit (the exit
	// systems have restored text mode): contract revision 1.5.
	if (kind == 0 || (kind == 3 && gameExited))
	{
		section("SCR ", 0);
		return;
	}
	section("SCR ", SCREEN_BYTES + PALETTE_BYTES);
	if (VgaScreenDescriptor == 0)
		putZeros(SCREEN_BYTES);
	else
		put(MK_FP(VgaScreenDescriptor, 0), SCREEN_BYTES);
	// GETCOLORBANKRGB does nothing for a buffer at offset 0 (its null test is "or di, di"), and
	// the extender's heap hands out blocks at offset 0: the buffer starts 2 bytes into its block.
	GETCOLORBANKRGB(0, 256, palette + 2);
	put(palette + 2, PALETTE_BYTES);
}

static void callSection(void)
{
	unsigned long counts[8];
	int i;

	rp_call_counts(counts);
	section("CALL", 32);
	for (i = 0; i < 8; i++)
		u32(counts[i]);
}

// ---------------------------------------------------------------- the interface

static int openDump(void)
{
	int h;

	if (outFile >= 0)
		return 1;
	if (outDead)
		return 0;
	outBuffer = (unsigned char *) malloc(BUFFER_SIZE);
	palette = (unsigned char *) malloc(PALETTE_BYTES + 2);
	if (outBuffer == 0 || palette == 0)
	{
		fail("dump: no memory for STATE.OUT's buffers");
		return 0;
	}
	if (_dos_creat("STATE.OUT", _A_NORMAL, &h) != 0)
	{
		fail("dump: STATE.OUT cannot be created");
		return 0;
	}
	outFile = h;
	outLength = 0;
	// The rand pattern is checked before anything is written.
	randSeed();
	if (outDead)
		return 0;
	put("U8ST", 4);
	u16(DUMP_VERSION);
	u16(0);
	return 1;
}


extern "C" void rp_dump_checkpoint(int kind, unsigned long index, unsigned long game_ms)
{
	if (!openDump())
		return;
	put("CHK ", 4);
	u32(index);
	u32(game_ms);
	u8((unsigned char) kind);
	seedSection();
	timeSection();
	itemSection();
	npcSection();
	flagSection();
	kernelSections();
	cameraSection();
	mapSection();
	screenSection(kind);
	callSection();
	put("END ", 4);
	u32(0);
	// Each checkpoint reaches the file whole, so a run killed later keeps it.
	flush();
}

extern "C" void rp_dump_game_exited(void)
{
	gameExited = 1;
}

// After mode 13h is set the BIOS has loaded its default palette into the DAC (and cleared video
// memory: the mode number's bit 7 is clear). The port's palette starts as all zeros
// (video.c video_reset) and its screen buffer as zeros, so here the DAC is zeroed too.
extern "C" void rp_video_mode_set(int mode)
{
	int i;

	if (mode != 0x13)
		return;
	outportb(0x3C8, 0);
	for (i = 0; i < 3 * 256; i++)
		outportb(0x3C9, 0);
}

extern "C" void rp_dump_close(void)
{
	if (outFile >= 0)
	{
		flush();
		if (outFile >= 0)
			_dos_close(outFile);
	}
	outFile = -1;
	outDead = 1;
}
