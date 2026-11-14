// The game's sections of STATE.OUT, the state dump --dump writes at each checkpoint so a replay
// of the port and one of the DOS program can be compared section by section. The format is
// docs/EQUIVALENCE.md section 4, which the DOS replay build writes too: little-endian, every
// field at its DOS width, written one by one (only NpcData goes as stored, its layout being the
// DOS one). The backend writes the record around these sections and adds SCR and CALL
// (plat_set_state_dump). Host pointers are never written.
// <bit> before u8port.h, whose packing pragma is for the game's own structs.
#include <bit>

#include "u8port.h"
#include "plat.h"

#include "itemdata.h"
#include "itemcach.h"
#include "npc.h"
#include "flag.h"
#include "kernel.h"
#include "u8process.h"
#include "uprocess.h"
#include "gametime.h"
#include "systimer.h"
#include "camera.h"
#include "randint.h"

// NPC is the DOS bytes of each record: Borland's layout, which the port keeps for saved games.
static_assert(sizeof(NpcData) == 49, "NpcData is the 49-byte DOS record");
static_assert(offsetof(NpcData, lastAnimSet) == 5, "NpcData layout");
static_assert(offsetof(NpcData, pad_0a) == 10, "NpcData layout");
static_assert(offsetof(NpcData, alignment) == 11, "NpcData layout");
static_assert(offsetof(NpcData, pad_0c) == 12, "NpcData layout");
static_assert(offsetof(NpcData, equip) == 29, "NpcData layout");
static_assert(offsetof(NpcData, mana) == 45, "NpcData layout");

// NpcData's bitfields where Borland put them: low bit first within each 16-bit unit, the
// units at offsets 27 and 47. Each field set alone must give exactly one bit.
struct NpcBits
{
	uint8_t b[sizeof(NpcData)];
};

static constexpr bool onlyBit(NpcData d, uint32_t offset, uint8_t bit)
{
	NpcBits bits = std::bit_cast<NpcBits>(d);

	for (uint32_t i = 0; i < sizeof bits.b; i++)
		if (bits.b[i] != (i == offset ? (uint8_t)(1 << bit) : 0))
			return false;
	return true;
}

// Checked at compile time where the compiler can bit_cast bit-fields in a constant expression
// (GCC; clang cannot yet), and by every build at start-up (checkNpcBits).
#if defined(__clang__)
#define NPC_STATIC_CHECK(setter, offset, bit, text)
#else
#define NPC_STATIC_CHECK(setter, offset, bit, text) 	static_assert(onlyBit([] { NpcData d{}; setter(d); return d; }(), offset, bit), text);
#endif

struct NpcBitCheck
{
	void (*set)(NpcData &);
	uint32_t offset;
	uint8_t bit;
	const char *text;
};

#define NPC_BIT(field, value, offset, bit) 	{ [](NpcData &d) { d.field = value; }, offset, bit, 		"NpcData::" #field " = " #value " is not bit " #bit " of byte " #offset " as in DOS" },
static const NpcBitCheck npcBitChecks[] = {
	NPC_BIT(invincible, 1, 27, 0)
	NPC_BIT(ascending, 1, 27, 1)
	NPC_BIT(descending, 1, 27, 2)
	NPC_BIT(animLock, 1, 27, 3)
	NPC_BIT(flags1B_4, 1, 27, 4)
	NPC_BIT(flags1B, 1, 27, 5)	// an 11-bit field: its lowest bit
	NPC_BIT(flags1B, 0x400, 28, 7)	// ... and its highest
	NPC_BIT(inUse, 1, 47, 0)
	NPC_BIT(falling, 1, 47, 1)
	NPC_BIT(firstStep, 1, 47, 2)
	NPC_BIT(inCombat, 1, 47, 3)
	NPC_BIT(dead, 1, 47, 4)
	NPC_BIT(flags2F_5, 1, 47, 5)
	NPC_BIT(combatPending, 1, 47, 6)
	NPC_BIT(balancing, 1, 47, 7)
	NPC_BIT(airWalk, 1, 48, 0)
	NPC_BIT(swinging, 1, 48, 1)
	NPC_BIT(immortal, 1, 48, 2)
	NPC_BIT(withstandDeath, 1, 48, 3)
	NPC_BIT(feignDeath, 1, 48, 4)
	NPC_BIT(stunned, 1, 48, 5)
	NPC_BIT(poisoned, 1, 48, 6)
	NPC_BIT(pathfinding, 1, 48, 7)
};

#define NPC_SET(field, value) [](NpcData &d) { d.field = value; }
NPC_STATIC_CHECK(NPC_SET(invincible, 1), 27, 0, "NpcData::invincible is bit 0 of byte 27")
NPC_STATIC_CHECK(NPC_SET(ascending, 1), 27, 1, "NpcData::ascending is bit 1 of byte 27")
NPC_STATIC_CHECK(NPC_SET(descending, 1), 27, 2, "NpcData::descending is bit 2 of byte 27")
NPC_STATIC_CHECK(NPC_SET(animLock, 1), 27, 3, "NpcData::animLock is bit 3 of byte 27")
NPC_STATIC_CHECK(NPC_SET(flags1B_4, 1), 27, 4, "NpcData::flags1B_4 is bit 4 of byte 27")
NPC_STATIC_CHECK(NPC_SET(flags1B, 1), 27, 5, "NpcData::flags1B starts at bit 5 of byte 27")
NPC_STATIC_CHECK(NPC_SET(flags1B, 0x400), 28, 7, "NpcData::flags1B ends at bit 7 of byte 28")
NPC_STATIC_CHECK(NPC_SET(inUse, 1), 47, 0, "NpcData::inUse is bit 0 of byte 47")
NPC_STATIC_CHECK(NPC_SET(falling, 1), 47, 1, "NpcData::falling is bit 1 of byte 47")
NPC_STATIC_CHECK(NPC_SET(firstStep, 1), 47, 2, "NpcData::firstStep is bit 2 of byte 47")
NPC_STATIC_CHECK(NPC_SET(inCombat, 1), 47, 3, "NpcData::inCombat is bit 3 of byte 47")
NPC_STATIC_CHECK(NPC_SET(dead, 1), 47, 4, "NpcData::dead is bit 4 of byte 47")
NPC_STATIC_CHECK(NPC_SET(flags2F_5, 1), 47, 5, "NpcData::flags2F_5 is bit 5 of byte 47")
NPC_STATIC_CHECK(NPC_SET(combatPending, 1), 47, 6, "NpcData::combatPending is bit 6 of byte 47")
NPC_STATIC_CHECK(NPC_SET(balancing, 1), 47, 7, "NpcData::balancing is bit 7 of byte 47")
NPC_STATIC_CHECK(NPC_SET(airWalk, 1), 48, 0, "NpcData::airWalk is bit 0 of byte 48")
NPC_STATIC_CHECK(NPC_SET(swinging, 1), 48, 1, "NpcData::swinging is bit 1 of byte 48")
NPC_STATIC_CHECK(NPC_SET(immortal, 1), 48, 2, "NpcData::immortal is bit 2 of byte 48")
NPC_STATIC_CHECK(NPC_SET(withstandDeath, 1), 48, 3, "NpcData::withstandDeath is bit 3 of byte 48")
NPC_STATIC_CHECK(NPC_SET(feignDeath, 1), 48, 4, "NpcData::feignDeath is bit 4 of byte 48")
NPC_STATIC_CHECK(NPC_SET(stunned, 1), 48, 5, "NpcData::stunned is bit 5 of byte 48")
NPC_STATIC_CHECK(NPC_SET(poisoned, 1), 48, 6, "NpcData::poisoned is bit 6 of byte 48")
NPC_STATIC_CHECK(NPC_SET(pathfinding, 1), 48, 7, "NpcData::pathfinding is bit 7 of byte 48")

static void checkNpcBits(void)
{
	for (const NpcBitCheck &c : npcBitChecks) {
		NpcData d{};

		c.set(d);
		if (!onlyBit(d, c.offset, c.bit))
			plat_fatal(c.text);
	}
}

#define DUMP_NPCS 256

static plat_dump_put out;
static uint8_t *body;
static uint32_t bodyLength, bodyCapacity;

static void put(const void *p, uint32_t n)
{
	if (bodyLength + n > bodyCapacity) {
		uint32_t capacity = bodyCapacity ? bodyCapacity : 65536;

		while (capacity < bodyLength + n)
			capacity *= 2;
		uint8_t *grown = (uint8_t *)realloc(body, capacity);
		if (grown == 0)
			plat_fatal("statedump: out of memory for a STATE.OUT section");
		body = grown;
		bodyCapacity = capacity;
	}
	memcpy(body + bodyLength, p, n);
	bodyLength += n;
}

static void u8(uint8_t v) { put(&v, 1); }

static void u16(uint16_t v)
{
	uint8_t b[2] = { (uint8_t)v, (uint8_t)(v >> 8) };
	put(b, 2);
}

static void u32(uint32_t v)
{
	uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
	put(b, 4);
}

static void i8(int8_t v) { u8((uint8_t)v); }
static void i16(int16_t v) { u16((uint16_t)v); }
static void i32(int32_t v) { u32((uint32_t)v); }

static void sectionBegin(void)
{
	bodyLength = 0;
}

// Writes the section built since sectionBegin().
static void sectionEnd(const char *tag)
{
	uint8_t length[4] = { (uint8_t)bodyLength, (uint8_t)(bodyLength >> 8),
		(uint8_t)(bodyLength >> 16), (uint8_t)(bodyLength >> 24) };

	out(tag, 4);
	out(length, 4);
	if (bodyLength)
		out(body, bodyLength);
}

static void seedSection(void)
{
	sectionBegin();
	u32((uint32_t)GetRandomSeed());
	u32(u8_rand_state());
	sectionEnd("SEED");
}

// Whether p is a process in the kernel's list now. Pointers are only compared: a process the
// kernel has freed may still be named by its global (theGameTime and theAnimation after exit).
static bool isLive(Process *p)
{
	if (!p || !Kernel::processList)
		return false;
	for (uint16_t i = 0; i < Kernel::maxProcesses; i++)
		if (Kernel::processList[i] == p)
			return true;
	return false;
}

static void timeSection(void)
{
	sectionBegin();
	u32(systemTimer ? systemTimer->ticks : 0);
	u32(Kernel::theCurrentTick);
	if (isLive(static_cast<Process *>(theGameTime))) {
		u32(theGameTime->loops);
		i16(theGameTime->pause);
		u8(theGameTime->hourChanged);
	}
	if (isLive(static_cast<Process *>(theAnimation))) {
		u32(theAnimation->f_38);
		i32(theAnimation->f_3c);
		i32(theAnimation->f_40);
		i32(theAnimation->f_44);
		i32(theAnimation->f_48);
		u8(theAnimation->f_4c);
		u8(theAnimation->f_4d);
	}
	sectionEnd("TIME");
}

static bool itemsPresent(void)
{
	return ItemData::xArray && ItemData::yArray && ItemData::zArray && ItemData::typeArray
		&& ItemData::frameArray && ItemData::statusArray && ItemData::qArray
		&& ItemData::npcNumArray && ItemData::mapNumArray && ItemData::nextArray;
}

static void words(const uint16_t *a)
{
	for (uint32_t i = 0; i < MAX_ITEMS; i++)
		u16(a[i]);
}

static void itemSection(void)
{
	sectionBegin();
	if (!itemsPresent()) {
		u8(0);
	} else {
		u8(1);
		words(ItemData::xArray);
		words(ItemData::yArray);
		put(ItemData::zArray, MAX_ITEMS);
		words(ItemData::typeArray);
		put(ItemData::frameArray, MAX_ITEMS);
		words(ItemData::statusArray);
		words(ItemData::qArray);
		put(ItemData::npcNumArray, MAX_ITEMS);
		put(ItemData::mapNumArray, MAX_ITEMS);
		words(ItemData::nextArray);
	}
	sectionEnd("ITEM");
}

static void npcSection(void)
{
	sectionBegin();
	if (!Npc::npcData) {
		u8(0);
	} else {
		u8(1);
		for (uint32_t i = 0; i < DUMP_NPCS; i++) {
			uint8_t record[sizeof(NpcData)];

			memcpy(record, &Npc::npcData[i], sizeof record);
			// Masked: pad_0a and pad_0c, bytes no code reads (contract section 4).
			record[offsetof(NpcData, pad_0a)] = 0;
			memset(record + offsetof(NpcData, pad_0c), 0, sizeof Npc::npcData[i].pad_0c);
			put(record, sizeof record);
		}
	}
	sectionEnd("NPC ");
}

static void flagSection(void)
{
	sectionBegin();
	if (GlobalFlag::bits)
		put(GlobalFlag::bits, 0x400);
	sectionEnd("FLAG");
}

static void putList(List &l)
{
	uint16_t n = l.isAllocated() ? l.count : 0;

	u16(n);
	for (uint16_t i = 0; i < n; i++)
		u16(l.data[i]);
}

static void processSection(void)
{
	sectionBegin();
	if (Kernel::processList) {
		u16(Kernel::maxProcesses);
		u16(Kernel::totalProcesses);
		u8(Kernel::currentPriority);
		for (uint16_t i = 0; i < Kernel::maxProcesses; i++) {
			Process *p = Kernel::processList[i];

			if (!Kernel::isProcess(p))
				continue;
			u16(i);
			u16(p->pid);
			u16(p->ref);
			u16((uint16_t)p->processType);
			u8(p->priority);
			i32(p->result);
			u16(p->flags);
			u16(p->f_10);
			u16(p->messageGroups);
			putList(p->dependList);
			putList(p->notifyList);
		}
	}
	sectionEnd("PROC");
}

static void usecodeSection(void)
{
	sectionBegin();
	if (Kernel::processList) {
		for (uint16_t i = 0; i < Kernel::maxProcesses; i++) {
			Process *p = Kernel::processList[i];
			UnkProcess *u = Kernel::isProcess(p) ? dynamic_cast<UnkProcess *>(p) : 0;

			// A phantom is not a row, whatever its class (contract section 4).
			if (!u || u->isPhantom())
				continue;
			u16(u->pid);
			u16(u->unit);
			// As UnkProcess::save writes it: the offset into the unit's code.
			u16((uint16_t)(u->routine.ip - RoutineIndex::codeBase(u->unit)));
			u16(u->thisOffset);
			u8(u->thisSize);
			u8(u->finished);
			u8(u->running);
			u8(u->routine.suspended);
		}
	}
	sectionEnd("UCOD");
}

// Length 0 until the dispatcher has made the camera, and after it is freed.
static void cameraSection(void)
{
	sectionBegin();
	if (!theCamera) {
		sectionEnd("CAM ");
		return;
	}
	u16(Camera::_x);
	u16(Camera::_y);
	u8(Camera::_z);
	i16(Camera::_h);
	i16(Camera::_v);
	i16(Camera::_roof);
	u16(Camera::centeredOn);
	i8(Camera::quakeMagnitude);
	i8(Camera::quakeX);
	i8(Camera::quakeY);
	i8(Camera::quakeDX);
	i8(Camera::quakeDY);
	u8(Camera::catchingAvatar);
	sectionEnd("CAM ");
}

static void mapSection(void)
{
	sectionBegin();
	if (itemsPresent()) {
		u16((uint16_t)ItemCache::mapIn);
		u16(ItemData::xArray[1]);
		u16(ItemData::yArray[1]);
		u8(ItemData::zArray[1]);
		u8(ItemData::mapNumArray[1]);
	}
	sectionEnd("MAP ");
}

static void stateDump(plat_dump_put put)
{
	out = put;
	seedSection();
	timeSection();
	itemSection();
	npcSection();
	flagSection();
	processSection();
	usecodeSection();
	cameraSection();
	mapSection();
}

// Registered before main, as the digest is.
static struct RegisterStateDump
{
	RegisterStateDump(void)
	{
		checkNpcBits();
		plat_set_state_dump(stateDump);
	}
} registerStateDump;
