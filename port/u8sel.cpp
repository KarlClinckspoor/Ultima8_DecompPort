/* u8sel.cpp: the port's selectors and linear memory (u8sel.h). Replaces, from the DOS build,
   DEXT286\SELMNGR.C (the game's ring of free selectors) and DEXT286\CDESC.C (the descriptor
   tables and makePtr), and, from Exhume's runtime, mem/parmap.c. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern "C" {
#include "port.h"
}
#include "CEXIT.H"
#include "CDESC.H"
#include "SELMNGR.H"
#include "u8sel.h"

#define ENTRIES 8192                    /* a full local descriptor table */
#define IN_USE 0xF3                     /* present, ring 3, writable data, accessed */

static Desc entries[ENTRIES];
static unsigned char *memory;

Desc *LocalDescriptorTable::table = entries;
uint32 LocalDescriptorTable::limit = ENTRIES * 8 - 1;
unsigned short LocalDescriptorTable::mappedSelector;
Desc *GlobalDescriptorTable::table = entries;
uint32 GlobalDescriptorTable::limit = ENTRIES * 8 - 1;
unsigned short GlobalDescriptorTable::mappedSelector;

/* Host memory outside the block, with its linear address. */
struct Region {
	const char *name;
	unsigned char *base;
	uint32_t size, linear;
	unsigned short sel;
	uint32 used;             /* a window: when a pointer was last split through it */
};
#define MAX_REGIONS 32
static Region regions[MAX_REGIONS];
static int numRegions;
static uint32_t nextRegion = U8_REGIONS;

#define WINDOWS 8
#define WINDOW_SIZE 0x10000u
static Region windows[WINDOWS];
static uint32 windowClock;

/* Whose memory is whose: the selector FP_SEG gives for a pointer, by base. */
struct Owner {
	uint32_t base, size;
	unsigned short sel;
};
static Owner owners[ENTRIES];
static int numOwners;

void u8_sel_init(void)
{
	if (memory)
		return;
	memory = (unsigned char *)calloc(U8_LINEAR_SIZE, 1);
	if (!memory)
		port_fatal("no memory for the game's linear memory");
	entries[0].access = 0x80;       /* the null selector */
}

static Region *regionAt(uint32_t linear)
{
	int i;

	for (i = 0; i < numRegions; i++)
		if (linear - regions[i].linear < regions[i].size)
			return &regions[i];
	if (linear >= U8_WINDOWS) {
		i = (linear - U8_WINDOWS) / WINDOW_SIZE;
		if (i < WINDOWS && windows[i].base)
			return &windows[i];
	}
	return 0;
}

void *u8_host(uint32_t linear)
{
	Region *r;

	u8_sel_init();
	r = regionAt(linear);
	if (r)
		return r->base + (linear - r->linear);
	return linear < U8_LINEAR_SIZE ? memory + linear : 0;
}

int u8_linear(const void *vp, uint32_t *linear)
{
	const unsigned char *p = (const unsigned char *)vp;
	int i;

	u8_sel_init();
	if (p >= memory && p < memory + U8_LINEAR_SIZE) {
		*linear = p - memory;
		return 1;
	}
	/* the last added first: the emulated VGA's window is inside the program's own data */
	for (i = numRegions - 1; i >= 0; i--)
		if (p >= regions[i].base && p < regions[i].base + regions[i].size) {
			*linear = regions[i].linear + (uint32_t)(p - regions[i].base);
			return 1;
		}
	return 0;
}

/* The last owner whose base is at or below linear, or -1. */
static int ownerBelow(uint32_t linear)
{
	int low = 0, high = numOwners;

	while (low < high) {
		int mid = (low + high) / 2;

		if (owners[mid].base <= linear)
			low = mid + 1;
		else
			high = mid;
	}
	return low - 1;
}

/* Memory mapped a second time (an alias) keeps its first selector. */
void u8_sel_own(unsigned short sel, uint32_t base, uint32_t size)
{
	int i = ownerBelow(base);

	if (i >= 0 && base - owners[i].base < owners[i].size)
		return;
	if (numOwners == ENTRIES)
		port_fatal("selector owners full");
	i++;
	memmove(&owners[i + 1], &owners[i], (numOwners - i) * sizeof(Owner));
	owners[i].base = base;
	owners[i].size = size;
	owners[i].sel = sel;
	numOwners++;
}

void u8_sel_disown(unsigned short sel)
{
	int i = ownerBelow((uint32_t)LocalDescriptorTable::getDesc(sel)->getBase());

	if (i < 0 || owners[i].sel != sel)
		return;
	numOwners--;
	memmove(&owners[i], &owners[i + 1], (numOwners - i) * sizeof(Owner));
}

/* The extender takes the first free descriptor; the game's ring (SelectorManager) is made of the
   ones left after the first 200 free. */
unsigned short u8_sel_map(uint32_t base, uint32_t size)
{
	int i;

	u8_sel_init();
	for (i = 1; i < ENTRIES; i++)
		if (entries[i].access == 0) {
			unsigned short sel = (i << 3) | 7;

			entries[i].access = IN_USE;
			SelectorManager::setupDescriptor(sel, base, size);
			return sel;
		}
	return 0;
}

void u8_sel_unmap(unsigned short sel)
{
	u8_sel_disown(sel);
	memset(LocalDescriptorTable::getDesc(sel), 0, sizeof(Desc));
}

unsigned short u8_region_add(const char *name, void *base, uint32_t size)
{
	Region *r;

	u8_sel_init();
	if (numRegions == MAX_REGIONS || size > U8_WINDOWS - nextRegion)
		port_fatal("no room for the region %s", name);
	r = &regions[numRegions++];
	r->name = name;
	r->base = (unsigned char *)base;
	r->size = size;
	r->linear = nextRegion;
	nextRegion += (size + 0x1FFFF) & ~0xFFFFu;
	r->sel = u8_sel_map(r->linear, size);
	u8_sel_own(r->sel, r->linear, size);
	return r->sel;
}

static Region *windowFor(const unsigned char *p)
{
	Region *r = 0;
	int i;

	for (i = 0; i < WINDOWS; i++)
		if (windows[i].base && p >= windows[i].base && p < windows[i].base + WINDOW_SIZE - 0x1000) {
			windows[i].used = ++windowClock;
			return &windows[i];
		}
	for (i = 0; i < WINDOWS; i++)
		if (!r || windows[i].used < r->used)
			r = &windows[i];
	r->linear = U8_WINDOWS + (uint32_t)(r - windows) * WINDOW_SIZE;
	if (!r->sel)
		r->sel = u8_sel_map(r->linear, WINDOW_SIZE);
	r->name = "window";
	r->base = (unsigned char *)p;
	r->size = WINDOW_SIZE;
	r->used = ++windowClock;
	port_log("selectors: window %04X at host %p\n", r->sel, (void *)p);
	return r;
}

/* makePtr's selectors: 32 in turn, each moved to the address asked for last. */
static unsigned short reservedSel[RESERVED_SELECTORS];
static int nextReserved;

static unsigned short pointReserved(uint32_t linear)
{
	unsigned short sel = reservedSel[nextReserved];

	LocalDescriptorTable::getDesc(sel)->setBase(linear);
	nextReserved = (nextReserved + 1) & (RESERVED_SELECTORS - 1);
	return sel;
}

/* A far pointer as DOS would hold it. Memory with a selector of its own gives that selector. In a
   block longer than 64 KB (the cache) DOS had only pointers makePtr made, with an offset of 16
   bits, so beyond the first 64 KB the pointer is split through makePtr's selectors: the last one
   pointed at or just below it, else the next in turn. A region's offset may be longer than 16
   bits: the program's data is one segment in DOS and one region here, whatever its size. */
static void split(const void *vp, unsigned *seg, unsigned *off)
{
	const unsigned char *p = (const unsigned char *)vp;
	uint32_t linear;
	int i, k;

	*seg = *off = 0;
	if (!p)
		return;
	if (!u8_linear(p, &linear)) {
		Region *r = windowFor(p);

		*seg = r->sel;
		*off = p - r->base;
		return;
	}
	i = ownerBelow(linear);
	if (i >= 0 && linear - owners[i].base < owners[i].size
			&& (linear - owners[i].base < 0x10000 || linear >= U8_REGIONS)) {
		*seg = owners[i].sel;
		*off = linear - owners[i].base;
		return;
	}
	initReservedSelectors();
	for (k = 1; k <= RESERVED_SELECTORS; k++) {
		unsigned short sel = reservedSel[(nextReserved - k) & (RESERVED_SELECTORS - 1)];
		uint32_t base = (uint32_t)LocalDescriptorTable::getDesc(sel)->getBase();

		if (base && linear >= base && linear - base < 0x10000) {
			*seg = sel;
			*off = linear - base;
			return;
		}
	}
	*seg = pointReserved(linear);
}

extern "C" {

unsigned port_fp_seg(const volatile void *p)
{
	unsigned seg, off;

	split((const void *)p, &seg, &off);
	return seg;
}

unsigned port_fp_off(const volatile void *p)
{
	unsigned seg, off;

	split((const void *)p, &seg, &off);
	return off;
}

void port_fp_split_recent(const void *p, unsigned *seg, unsigned *off)
{
	split(p, seg, off);
}

/* An offset past the selector's limit is taken as the 16 bits DOS had: the game's 16-bit values
   arrive here sign-extended. */
void *port_mk_fp(unsigned seg, unsigned off)
{
	Desc *d = &entries[(seg & 0xFFFF) >> 3];
	uint32_t limit;

	if (seg == 0 && off == 0)
		return 0;
	if (d->access != IN_USE) {
		port_log("selectors: MK_FP(%04X, %04X): no such selector\n", seg, off);
		return 0;
	}
	limit = d->limit | (uint32_t)(d->limitHigh & 0x0F) << 16;
	if (d->limitHigh & 0x80)
		limit = limit << 12 | 0xFFF;
	if (off > limit)
		off &= 0xFFFF;
	return u8_host((uint32_t)d->getBase() + off);
}

/* Exhume's runtime gives its emulated hardware memory by paragraph (gfx/vga.c: the window at
   A000h): that range of linear memory is then the block given. */
void pm_add(const char *name, void *base, size_t size, unsigned seg)
{
	Region *r;

	u8_sel_init();
	if (numRegions == MAX_REGIONS)
		port_fatal("no room for the region %s", name);
	r = &regions[numRegions++];
	r->name = name;
	r->base = (unsigned char *)base;
	r->size = size;
	r->linear = (uint32_t)seg << 4;
	r->sel = 0;
}

void pm_remove(void *base)
{
	int i;

	for (i = 0; i < numRegions; i++)
		if (regions[i].base == base) {
			if (regions[i].sel)
				u8_sel_unmap(regions[i].sel);
			numRegions--;
			memmove(&regions[i], &regions[i + 1], (numRegions - i) * sizeof(Region));
			return;
		}
}

void *pm_segbase(unsigned sel)
{
	Desc *d = &entries[(sel & 0xFFFF) >> 3];

	return d->access == IN_USE ? u8_host((uint32_t)d->getBase()) : 0;
}

void port_far_copy(void *dst, const void *src, unsigned n)
{
	memmove(dst, src, n);
}

void movedata(unsigned srcseg, unsigned srcoff, unsigned dstseg, unsigned dstoff, unsigned n)
{
	void *s = port_mk_fp(srcseg, srcoff), *d = port_mk_fp(dstseg, dstoff);

	if (!s || !d)
		port_fatal("movedata %04X:%04X to %04X:%04X, %u bytes: no such selector", srcseg, srcoff, dstseg, dstoff, n);
	memmove(d, s, n);
}

/* What a read through a null pointer finds (portable.h's NULLTRAP): zeros near, the vector table
   far. A null selector faults in protected mode, so the game cannot depend on either. */
unsigned char *port_null_copy(int farTable)
{
	static unsigned char nearNull[0x100];

	return farTable ? (unsigned char *)u8_host(0) : nearNull;
}

void *port_null_near(const char *file, int line)
{
	fprintf(stderr, PORT_NAME ": near null pointer read at %s:%d\n", file, line);
	return port_null_copy(0);
}

void *port_null_far(const char *file, int line)
{
	fprintf(stderr, PORT_NAME ": far null pointer read at %s:%d\n", file, line);
	return port_null_copy(1);
}

}

/* CDESC.C */

unsigned short getLDT(void)
{
	return 0;
}

void LocalDescriptorTable::initialize(void)
{
	u8_sel_init();
}

void GlobalDescriptorTable::initialize(void)
{
	u8_sel_init();
}

void initReservedSelectors(void)
{
	int i;

	if (reservedSel[0])
		return;
	for (i = 0; i < RESERVED_SELECTORS; i++)
		if ((reservedSel[i] = u8_sel_map(0, 0xFFFFL)) == 0)
			port_fatal("no selectors for makePtr");
}

/* A pointer to a linear address. The selector is moved as in DOS, since the game takes the
   pointer apart (DESKIP.C); the pointer itself stays good however many are made after it. */
void *makePtr(uint32 linear)
{
	if (linear < 0x400)
		Fatal("%s %d", __FILE__, __LINE__);
	initReservedSelectors();
	pointReserved(linear);
	return u8_host(linear);
}

HoldPointers::HoldPointers(void)
{
	int i;

	initReservedSelectors();
	for (i = 0; i < RESERVED_SELECTORS; i++)
		base[i] = LocalDescriptorTable::getDesc(reservedSel[i])->getBase();
}

HoldPointers::~HoldPointers(void)
{
	int i;

	for (i = 0; i < RESERVED_SELECTORS; i++)
		LocalDescriptorTable::getDesc(reservedSel[i])->setBase(base[i]);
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
   descriptors are left for the extender, here u8_sel_map. */

unsigned short SelectorManager::selectorStart = 0;
unsigned short SelectorManager::selectorCount = 0;
unsigned short SelectorManager::currentSelectorCount = 0;
unsigned short SelectorManager::globalSel = 0;

void SelectorManager::init(void)
{
	unsigned unused = 0, i, prev, last;

	u8_sel_init();
	for (i = 0; i < ENTRIES; i++)
		if (entries[i].access == 0 && ++unused > 200)
			break;
	if (i == ENTRIES)
		port_fatal("no selectors for the game's heap");
	selectorStart = prev = last = i;
	selectorCount = 0;
	for (; i < ENTRIES; i++)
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
	desc->access = IN_USE;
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

/* The program's image and the stack. */

static __thread int gameThread;

static unsigned short regionOf(const char *name, int (*find)(uintptr_t *))
{
	uintptr_t range[2] = { ~(uintptr_t)0, 0 };

	if (!(*find)(range) || range[1] - range[0] > 0x10000000)
		port_fatal("cannot find the memory of %s, or it is too large", name);
	return u8_region_add(name, (void *)range[0], (uint32_t)(range[1] - range[0]));
}

void u8_game_thread(void)
{
	if (gameThread)
		return;
	port_ds = regionOf("the program", u8_image);
	port_ss = regionOf("the stack", u8_stack);
	gameThread = 1;
}

int u8_on_game_thread(void)
{
	return gameThread;
}

/* A pointer as usecode keeps it, and back. The program's data is one region here and may be longer
   than an offset can say: past its first 64 KB, each 64 KB has a selector of its own from its first use
   on, so a pointer is the same 32 bits each time and stays good. */
int32 port_far_long(const void *p)
{
	enum { PIECES = 256 };
	static struct { uint32_t base; unsigned short sel; } pieces[PIECES];
	static int numPieces;
	unsigned seg, off;
	uint32_t linear;
	int i;

	split(p, &seg, &off);
	if (off <= 0xFFFF)
		return (int32)((uint32)seg << 16 | off);
	if (!u8_linear(p, &linear))
		port_fatal("selectors: %p is %u bytes into its region and has no address", p, off);
	for (i = 0; i < numPieces && pieces[i].base != (linear & ~0xFFFFu); i++)
		;
	if (i == numPieces) {
		if (i == PIECES || !(pieces[i].sel = u8_sel_map(linear & ~0xFFFFu, 0x10000)))
			port_fatal("selectors: none left for the program's data");
		pieces[i].base = linear & ~0xFFFFu;
		numPieces++;
	}
	return (int32)((uint32)pieces[i].sel << 16 | (linear & 0xFFFF));
}

char *port_far_ptr(int32 v)
{
	return (char *)MK_FP((uint32)v >> 16, (uint32)v & 0xFFFF);
}
