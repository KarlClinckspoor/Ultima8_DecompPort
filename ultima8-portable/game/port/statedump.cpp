// The game's sections of STATE.OUT, the state dump --dump writes at each checkpoint so a replay
// of the port and one of the DOS program can be compared section by section. The format is
// docs/EQUIVALENCE.md section 4, which the DOS replay build writes too: little-endian, every
// field at its DOS width, written one by one (only NpcData goes as stored, its layout being the
// DOS one). The backend writes the record around these sections and adds SCR and CALL
// (plat_set_state_dump). Host pointers are never written.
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
			return;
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

			if (!u)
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
	RegisterStateDump(void) { plat_set_state_dump(stateDump); }
} registerStateDump;
