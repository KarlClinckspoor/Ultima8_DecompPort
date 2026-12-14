/* u8heap.cpp: the game's heap. Replaces DEXT286\CPROTMEM.C, the protected-mode memory manager over
   Phar Lap's memory calls, which farmalloc, malloc and new all come down to.

   The same manager: fragments of linear memory, each a chain of blocks with a ring of free ones,
   first fit, fragment 0 kept for the cache (XCACHE\CACHE.C) and the rest for everything else, a
   selector for each block and an owner's tag checked when it is freed. What differs:
   - a block's header takes 16 bytes, not 10, and sizes are rounded to 16, so that the host's
     pointers inside a block are aligned;
   - the fragments have fixed sizes, larger than DOS's, as the host's objects are larger;
   - the garbage collector does not slide blocks (u8sel.h). It still asks the game to let go of
     what it can, and the free blocks it would have joined stay apart: the room makes up for it. */
#include <stdlib.h>
#include <string.h>
#include <new>
extern "C" {
#include "port.h"
}
#include "CEXIT.H"
#include "INIT.H"
#include "APPDEBUG.H"
#include "CDESC.H"
#include "SELMNGR.H"
#include "CPROTMEM.H"
#include "phapi.h"
#include "u8sel.h"

#define CACHE_FRAGMENT 0x00800000u      /* fragment 0: 8 MB (DOS on 16 MB of memory: under 7) */
#define HEAP_FRAGMENT  0x04000000u      /* fragment 1: 64 MB */
#define HEADER 16u
#define LAST_BLOCK 0xFFFFFFFFu

/* FreeBlock (CPROTMEM.H) with the host's widths. A free block's size is its length - 1 (odd), a
   used block's its length. */
struct Block {
	uint32_t size, prevBlock;
	uint32_t prev;                  /* free: the ring; used: the owner's tag */
	uint32_t next;

	int isFree(void) { return size & 1; }
	int isEnd(void) { return size == LAST_BLOCK; }
	uint32_t length(void) { return isEnd() ? HEADER : (size & 1 ? size + 1 : size); }
};

unsigned FRAGMENT_0_PERCENTAGE = 45;
unsigned char ProtMemoryManager::initialized = 0;
unsigned char ProtMemoryManager::fromLargest = 0;
unsigned char ProtMemoryManager::failedLastRequest = 0;
Fragment ProtMemoryManager::fragments[MAX_FRAGMENTS];
unsigned short ProtMemoryManager::numFragments;

static Block *at(uint32_t linear)
{
	return (Block *)u8_host(linear);
}

static void unlinkFree(Block *b)
{
	at(b->prev)->next = b->next;
	at(b->next)->prev = b->prev;
}

static void linkFree(uint32_t head, uint32_t addr)
{
	Block *h = at(head), *b = at(addr);

	b->next = h->next;
	b->prev = head;
	at(h->next)->prev = addr;
	h->next = addr;
}

/* First fit; the linear address of the data, or 0. */
unsigned long Fragment::allocate(unsigned long wanted, unsigned short tag)
{
	uint32_t size, cur;

	if (wanted > length)
		return 0;
	size = ((uint32_t)wanted + HEADER + 15) & ~15u;
	for (cur = at(start)->next; cur != start; cur = at(cur)->next) {
		Block *b = at(cur);
		uint32_t have = b->length();

		if (b->isEnd() || have < size)
			continue;
		unlinkFree(b);
		used++;
		if (have - size >= HEADER) {
			uint32_t rest = cur + size;

			at(cur + have)->prevBlock = rest;
			at(rest)->size = have - size - 1;
			at(rest)->prevBlock = cur;
			linkFree(start, rest);
		} else {
			size = have;
			freeBlocks--;
		}
		b->size = size;
		b->prev = tag;
		return cur + HEADER;
	}
	return 0;
}

/* Frees a block, merging it with free neighbours. */
void Fragment::free(void *block, unsigned short tag)
{
	uint32_t addr = (uint32_t)LocalDescriptorTable::getDesc(FP_SEG(block))->getBase() - HEADER;
	Block *b = at(addr);
	uint32_t size = b->length(), prevAddr = b->prevBlock;
	Block *before = at(prevAddr), *after = at(addr + size);

	if (b->isFree() || b->prev != tag)
		halt(__FILE__, __LINE__);
	used--;
	freeBlocks++;
	if (after->isFree() && !after->isEnd()) {
		unlinkFree(after);
		size += after->length();
		freeBlocks--;
	}
	if (before->isFree() && prevAddr != start) {
		unlinkFree(before);
		addr = prevAddr;
		size += before->length();
		freeBlocks--;
	}
	b = at(addr);
	b->size = size - 1;
	at(addr + size)->prevBlock = addr;
	linkFree(start, addr);
}

void Fragment::garbageCollect(void)
{
}

/* Walks the free ring and the blocks, both ways, halting on a broken link. */
void Fragment::verify(char *, int)
{
	uint32_t addr, last = start + length - HEADER;
	unsigned blocks = 1, ring = 0;

	for (addr = start; addr != last; addr += at(addr)->length(), blocks++)
		if (addr > last || at(addr + at(addr)->length())->prevBlock != addr)
			halt(__FILE__, __LINE__);
	if (blocks != (unsigned)freeBlocks + used)
		halt(__FILE__, __LINE__);
	addr = start;
	do {
		if (!at(addr)->isFree() || at(at(addr)->next)->prev != addr || ++ring > freeBlocks)
			halt(__FILE__, __LINE__);
		addr = at(addr)->next;
	} while (addr != start);
	if (ring != freeBlocks)
		halt(__FILE__, __LINE__);
}

void Fragment::getMemStatus(unsigned long &total, unsigned long &largest)
{
	uint32_t cur;

	total = largest = 0;
	if (!start)
		return;
	for (cur = at(start)->next; cur != start; cur = at(cur)->next)
		if (!at(cur)->isEnd()) {
			unsigned long size = at(cur)->length() - HEADER;

			total += size;
			if (largest < size)
				largest = size;
		}
}

void ProtMemoryManager::verify(char *file, int line)
{
	unsigned short i;

	for (i = 0; i < numFragments; i++)
		fragments[i].verify(file, line);
}

/* Each fragment in turn (the last first, the cache's last; or the cache's alone), then twice more
   after asking the game for memory back. */
void *ProtMemoryManager::allocate(unsigned long size, unsigned short tag, unsigned char anyFragment)
{
	unsigned short sel;
	int pass, i;

	if (!initialized)
		initialize();
	failedLastRequest = 1;
	if (size == 0 || size > 0x0FFFFFF4L || (sel = SelectorManager::allocateSelector()) == 0)
		return 0;
	for (pass = 0; pass < 3; pass++) {
		for (i = anyFragment ? numFragments - 1 : 0; i >= 0; i--) {
			unsigned long addr = fragments[i].allocate(size, tag);

			if (addr) {
				SelectorManager::setupDescriptor(sel, addr, size);
				u8_sel_own(sel, addr, size);
				failedLastRequest = 0;
				return u8_host(addr);
			}
		}
		if (pass < 2)
			garbageCollect(pass);
	}
	SelectorManager::deallocateSelector(sel);
	return 0;
}

void ProtMemoryManager::garbageCollect(unsigned char level)
{
	applicationGarbageCollect(level);
}

/* block has to be what allocate gave: a pointer into a block, a block freed already or memory that
   is not the heap's halts, as in DOS. */
void ProtMemoryManager::free(void *block, unsigned short tag)
{
	unsigned short i, sel = FP_SEG(block);
	unsigned long base = LocalDescriptorTable::getDesc(sel)->getBase();

	if (FP_OFF(block) != 0)
		halt(__FILE__, __LINE__);
	for (i = 0; i < numFragments; i++)
		if (fragments[i].contains(base))
			break;
	if (i == numFragments)
		halt(__FILE__, __LINE__);
	fragments[i].free(block, tag);
	u8_sel_disown(sel);
	SelectorManager::deallocateSelector(sel);
}

static void makeFragment(Fragment *f, uint32_t size)
{
	uint32_t first, last;
	ULONG linear;

	if (DosAllocLinMem(size, &linear))
		port_fatal("no linear memory for the game's heap");
	first = linear + HEADER;
	last = linear + size - HEADER;
	f->start = linear;
	f->length = size;
	f->used = 0;
	f->freeBlocks = 3;
	at(linear)->size = HEADER - 1;
	at(linear)->prevBlock = at(linear)->prev = last;
	at(linear)->next = first;
	at(first)->size = size - 2 * HEADER - 1;
	at(first)->prevBlock = at(first)->prev = linear;
	at(first)->next = last;
	at(last)->size = LAST_BLOCK;
	at(last)->prevBlock = at(last)->prev = first;
	at(last)->next = linear;
}

void ProtMemoryManager::allocateFragments(void)
{
	makeFragment(&fragments[0], CACHE_FRAGMENT);
	makeFragment(&fragments[1], HEAP_FRAGMENT);
	numFragments = 2;
}

void ProtMemoryManager::freeFragments(void)
{
	unsigned short i;

	for (i = 0; i < numFragments; i++)
		DosFreeLinMem(fragments[i].start);
	numFragments = 0;
}

void ProtMemoryManager::getMemStatus(short i, unsigned long &total, unsigned long &largest)
{
	if (i >= numFragments)
		halt(__FILE__, __LINE__);
	fragments[i].getMemStatus(total, largest);
}

void ProtMemoryManager::getMemStatus(unsigned long &total, unsigned long &largest, unsigned short &selectors)
{
	unsigned short i;

	total = largest = 0;
	for (i = 0; i < numFragments; i++) {
		unsigned long t, l;

		fragments[i].getMemStatus(t, l);
		if (largest < l)
			largest = l;
		total += t;
	}
	selectors = SelectorManager::currentSelectorCount;
}

void CLEANUP(unsigned short)
{
	SimpleExitSystem::exit();
	DosExitList(EXLST_EXIT, 0);
}

/* DOS's reads the -dNN option here, the share of memory that is not the cache's; the port's shares
   are fixed. CLEANUP leaves the heap standing: the host takes the memory back, and the program's
   own static objects are destroyed after it. */
void ProtMemoryManager::initialize(void)
{
	if (initialized)
		return;
	initialized = 1;
	initReservedSelectors();
	allocateFragments();
	SelectorManager::init();
	DosExitList(EXLST_ADD, CLEANUP);
}

/* The library's allocators. */

extern "C" {

void *farmalloc(unsigned long size)
{
	return ProtMemoryManager::allocate(size, 0, 1);
}

void farfree(void *block)
{
	if (block == 0)
		halt(__FILE__, __LINE__);
	ProtMemoryManager::free(block, 0);
}

void *farcalloc(unsigned long count, unsigned long size)
{
	void *p = farmalloc(count * size);

	if (p)
		memset(p, 0, count * size);
	return p;
}

void *farrealloc(void *block, unsigned long size)
{
	void *p;
	uint32_t had;

	if (!block)
		return farmalloc(size);
	had = at((uint32_t)LocalDescriptorTable::getDesc(FP_SEG(block))->getBase() - HEADER)->length() - HEADER;
	p = farmalloc(size);
	if (p) {
		memcpy(p, block, had < size ? had : size);
		farfree(block);
	}
	return p;
}

unsigned long farcoreleft(void)
{
	unsigned long total, largest;
	unsigned short selectors;

	ProtMemoryManager::getMemStatus(total, largest, selectors);
	return largest;
}

/* The near heap, which the game only prints. */
unsigned coreleft(void)
{
	return 0x4000;
}

}

/* The game's malloc, free and new (u8compat.h renames the first two). The game's thread has the
   game's heap; a host library's thread, and what is built before the game starts, has the host's. */
#undef malloc
#undef free

static int inHeap(const void *p)
{
	uint32_t linear;

	return u8_linear(p, &linear) && linear >= U8_EXTENDED && linear < U8_LINEAR_SIZE;
}

extern "C" void *u8_malloc(size_t size)
{
	return u8_on_game_thread() ? farmalloc(size) : malloc(size);
}

extern "C" void u8_free(void *p)
{
	if (!p)
		return;
	if (inHeap(p))
		farfree(p);
	else
		free(p);
}

/* Borland's new gives 0 when there is no memory, and the game tests for it. new of 0 bytes gives
   a block in Borland (malloc's least), where the manager gives 0. */
void *operator new(size_t size) { return u8_malloc(size ? size : 1); }
void *operator new[](size_t size) { return u8_malloc(size ? size : 1); }
void operator delete(void *p) throw() { u8_free(p); }
void operator delete[](void *p) throw() { u8_free(p); }
