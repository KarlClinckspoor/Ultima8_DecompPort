/* u8sel.cpp: Ultima 8's own classes over the port's selectors (Exhume's runtime/pharlap). Replaces,
   from the DOS build, DEXT286\SELMNGR.C (the game's ring of free selectors) and DEXT286\CDESC.C (the
   descriptor tables and makePtr).

   The game's Desc and Exhume's struct sel_desc are the same 8 bytes, the processor's descriptor, so
   the game's table is Exhume's. */
#include <stdio.h>
extern "C" {
#include "port.h"
}
#include "protmode.h"
#include "CEXIT.H"
#include "CDESC.H"
#include "SELMNGR.H"

SIZE_IS(Desc, 8);

static Desc *const entries = (Desc *)sel_table;

Desc *LocalDescriptorTable::table = entries;
uint32 LocalDescriptorTable::limit = SEL_ENTRIES * 8 - 1;
unsigned short LocalDescriptorTable::mappedSelector;
Desc *GlobalDescriptorTable::table = entries;
uint32 GlobalDescriptorTable::limit = SEL_ENTRIES * 8 - 1;
unsigned short GlobalDescriptorTable::mappedSelector;

/* CDESC.C */

unsigned short getLDT(void)
{
	return 0;
}

void LocalDescriptorTable::initialize(void)
{
	sel_init();
}

void GlobalDescriptorTable::initialize(void)
{
	sel_init();
}

/* The ring makePtr takes its 32 selectors from is Exhume's. */
typedef char ringIsTheGames[SEL_ALIASES == RESERVED_SELECTORS ? 1 : -1];

void initReservedSelectors(void)
{
	sel_alias(0);
}

/* A pointer to a linear address. The selector is moved as in DOS, since the game takes the
   pointer apart (DESKIP.C); the pointer itself stays good however many are made after it. */
void *makePtr(uint32 linear)
{
	if (linear < 0x400)
		Fatal("%s %d", __FILE__, __LINE__);
	sel_alias_to(linear);
	return sel_host(linear);
}

HoldPointers::HoldPointers(void)
{
	for (int i = 0; i < RESERVED_SELECTORS; i++)
		base[i] = sel_base(sel_alias(i));
}

HoldPointers::~HoldPointers(void)
{
	for (int i = 0; i < RESERVED_SELECTORS; i++)
		sel_set_base(sel_alias(i), base[i]);
}

int32 Desc::getBase(void)
{
	return (int32)((uint32_t)baseHigh << 24 | (uint32_t)baseMid << 16 | baseLow);
}

void Desc::setLimit(uint32 l)
{
	limit = l;
	limitHigh &= 0xF0;
	limitHigh |= (l >> 16) & 0x0F;
}

void Desc::display(unsigned short sel)
{
	printf("[%04X] base=%02X%02X%04X limit=%04X acc=%02X ", sel, baseHigh, baseMid, baseLow, limit, access);
	if (!access)
		printf("INVALID ");
	printf("\n");
}

/* SELMNGR.C: the same ring of free selectors, the last one freed given first. The first 200 free
   descriptors are left for the extender, here sel_map. */

unsigned short SelectorManager::selectorStart = 0;
unsigned short SelectorManager::selectorCount = 0;
unsigned short SelectorManager::currentSelectorCount = 0;
unsigned short SelectorManager::globalSel = 0;

void SelectorManager::init(void)
{
	unsigned unused = 0, i, prev, last;

	sel_init();
	for (i = 0; i < SEL_ENTRIES; i++)
		if (entries[i].access == 0 && ++unused > 200)
			break;
	if (i == SEL_ENTRIES)
		port_fatal("no selectors for the game's heap");
	selectorStart = prev = last = i;
	selectorCount = 0;
	for (; i < SEL_ENTRIES; i++)
		if (entries[i].access == 0) {
			selectorCount++;
			entries[i].access = 0x80;
			entries[i].limit = prev;
			entries[prev].baseLow = i;
			prev = last = i;
		}
	entries[selectorStart].limit = last;
	entries[last].baseLow = selectorStart;
	currentSelectorCount = selectorCount;
	globalSel = allocateSelector();
	setupDescriptor(globalSel, 0, 0xFFFFFFFFL);
}

void SelectorManager::uninit(void)
{
	unsigned short i = selectorStart, next;

	if (!selectorCount)
		return;
	do {
		next = entries[i].baseLow;
		entries[i].access = 0;
		i = next;
	} while (i != selectorStart);
	selectorCount = currentSelectorCount = 0;
}

unsigned short SelectorManager::allocateSelector(void)
{
	unsigned short i = entries[selectorStart].baseLow;
	Desc *desc = &entries[i];

	if (i == selectorStart)
		return 0;
	entries[desc->limit].baseLow = desc->baseLow;
	entries[desc->baseLow].limit = desc->limit;
	desc->access = SEL_DATA;
	currentSelectorCount--;
	return (i << 3) | 7;
}

void SelectorManager::deallocateSelector(unsigned short sel)
{
	unsigned short i = sel >> 3;
	Desc *head = &entries[selectorStart];

	entries[i].access = 0x80;
	entries[i].limit = selectorStart;
	entries[i].baseLow = head->baseLow;
	entries[head->baseLow].limit = i;
	head->baseLow = i;
	currentSelectorCount++;
}

void SelectorManager::setupDescriptor(unsigned short sel, uint32 base)
{
	LocalDescriptorTable::getDesc(sel)->setBase(base);
}

void SelectorManager::setupDescriptor(unsigned short sel, uint32 base, uint32 size)
{
	Desc *desc = LocalDescriptorTable::getDesc(sel);
	uint32 pages;

	desc->setBase(base);
	if (size > 0x100000L) {
		pages = size >> 12;
		if ((size & 0xFFF) && size <= 0xFFFFEFFFL)
			pages++;
		desc->setLimit(pages);
		desc->limitHigh |= 0x80;
	} else {
		desc->setLimit(size - 1);
		desc->limitHigh &= 0x7F;
	}
}

/* Only the collector calls it, and here nothing moves. */
void SelectorManager::remapBase(uint32, uint32)
{
	port_fatal("a heap block was moved");
}

/* new and malloc on the game's thread go to the game's heap (port/u8heap.cpp), from its start on. */

static __thread int gameThread;

void u8_game_thread(void)
{
	if (gameThread)
		return;
	sel_game_thread();
	gameThread = 1;
}

int u8_on_game_thread(void)
{
	return gameThread;
}

/* PORTCPP.H's FAR_LONG and FAR_PTR: a pointer as usecode keeps it, and back. */

int32 port_far_long(const void *p)
{
	return (int32)sel_far32(p);
}

char *port_far_ptr(int32 v)
{
	return (char *)sel_ptr32((uint32)v);
}
