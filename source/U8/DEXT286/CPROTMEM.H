#ifndef CPROTMEM_H
#define CPROTMEM_H
#include "PORTCPP.H"

#include <alloc.h>

// A descriptor whose bytes 6 and 7 hold a list index.
class FreeDescriptor
{
public:
	unsigned char pad_00[6];
	unsigned char indexLow;
	unsigned char indexHigh;

	unsigned short getIndex(void);
	void setIndex(unsigned short);
};

#define BLOCK_HEADER 10UL

// Header of a block of linear memory, reached through makePtr().
// Blocks are laid end to end; a free block's size is its length - 1 (odd),
// a used block's is its length, with its owner tag after prevBlock.
class FreeBlock
{
public:
	uint32 size;
	uint32 prevBlock;	// block before this one in memory
	union {
		uint32 prev;	// free list links, free blocks only
		unsigned short tag;	// owner, used blocks only
	};
	uint32 next;

	uint32 getNext(void);
	uint32 getLength(void) { return size + 1; }
	unsigned char isFree(void) { return size & 1; }
	unsigned char isEnd(void) { return size == 0xFFFFFFFFL; }
	uint32 getSize(void) { return size & 0x0FFFFFFFL; }
	void setSize(uint32 s) { size = (size & 0xF0000000L) | s; }
	void setFreeLength(uint32 len) { size = len - 1; }
	void setTag(unsigned short t) { tag = t; }
	void setPrevBlock(uint32 p) { prevBlock = p; }
	void setPrev(uint32 p) { prev = p; }
	void setNext(uint32 n) { next = n; }
};

// One range of linear memory with its own free list.
class Fragment
{
public:
	uint32 start;	// list head block
	uint32 length;
	unsigned short used;
	unsigned short freeBlocks;

	uint32 allocate(uint32, unsigned short);
	void free(void *, unsigned short);
	void garbageCollect(void);
	void verify(char *, int16);
	void getMemStatus(uint32 &, uint32 &);
	unsigned char contains(uint32 a) { return start <= a && start + length >= a; }
};

#define MAX_FRAGMENTS 10

class ProtMemoryManager
{
public:
	static void verify(char *, int16);
	static void *allocate(uint32, unsigned short, unsigned char);
	static void garbageCollect(unsigned char);
	static void free(void *, unsigned short);
	static void allocateFragments(void);
	static void freeFragments(void);
	static void getMemStatus(short, uint32 &, uint32 &);
	static void getMemStatus(uint32 &, uint32 &, unsigned short &);
	static void initialize(void);
	static unsigned char initialized;
	static unsigned char fromLargest;
	static unsigned char failedLastRequest;
	static Fragment fragments[MAX_FRAGMENTS];
	static unsigned short numFragments;
};

void pascal CLEANUP(unsigned short);

extern uint16 FRAGMENT_0_PERCENTAGE;
extern unsigned char newAddress1[4];
extern unsigned char newAddress2[4];
extern unsigned char reserved[1];
extern unsigned char addr_xhi[1];

#endif
