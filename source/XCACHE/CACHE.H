#ifndef CACHE_H
#define CACHE_H
#include "PORTCPP.H"

#include "CDESC.H"

// Each cache node starts with a 29-byte header; handles point past it.
#define NODE_HEADER	29
// Handle of a free node, and of a node no handle points at.
#define FREE_HANDLE	0xfffe
#define NO_HANDLE	0xfffd
#define FREE_TYPE	((CacheNodeType)0xff)

class CacheHandler;

enum CacheNodeType ENUM16
{
	CacheNodeType_0
};

// The header in front of every cache node.
struct CacheNode
{
	CacheNodeType type;
	uint16 handle;
	int32 size;
	unsigned char sizeDiff;
	int32 sum;
	int32 next;
	int32 prev;
	int32 less;
	int32 more;
};
SIZE_IS(CacheNode, 29);

class CacheNodePtr
{
public:
	uint32 offset;

	CacheNodePtr(void) {}
	CacheNodePtr(uint32 o) { offset = o; }
	static void *getPtr(uint32 o) { return makePtr(base + o); }
	void free(void) { deallocate(*this); }
	unsigned char isFree(void) { return (uint16)getHandle() == FREE_HANDLE; }
	unsigned char isAllocated(void) { return (uint16)getHandle() < FREE_HANDLE; }
	unsigned char isDummy(void) { return (uint16)getHandle() == 0xffff; }

	void freeSpaceToBlockMru(void);
	void makeMru(void);
	int16 unlinkFromMruThread(void);
	void unlinkFromBlockThread(void);
	void blockThreadInsertAfter(CacheNodePtr);
	void mruThreadReplace(CacheNodePtr);
	void addToFreeChain(void);
	void setMergeLink(CacheNodePtr);
	void reset(CacheNodePtr);
	void shiftUpSet(CacheNodePtr);
	static void setDummyNodes(void);
	int32 getSum(void);
	int32 getSize(void);
	int32 getLess(void);
	int32 getMore(void);
	int32 getNext(void);
	int32 getPrev(void);
	int16 getHandle(void);
	uint16 getSizeDiff(void);
	int16 getType(void);
	void setSize(int32);
	void setSum(int32);
	void setNext(CacheNodePtr);
	void setPrev(CacheNodePtr);
	void setType(CacheNodeType);
	void setSizeDiff(unsigned char);
	void setHandle(uint16);
	void *shiftUpAsm(int32);
	void shiftFreeBlock(int32);
	static void initCache(int32);
	static void uninitCache(void);
	static void allocateCache(void);
	static void attach(CacheHandler *, CacheNodeType);
	static void detach(CacheNodeType);
	static void createDummyNodes(void);
	static CacheNodePtr findSpace(int32);
	static int32 allocate(int32, uint16, CacheNodeType);
	static void findLargestFreeNode(void);
	static int32 deallocate(CacheNodePtr);
	static void externalDeallocate(uint32);
	static void release(int32);
	static void garbageCollect(int32);
	void merge(void);
	void shiftUp(int32);
	void shiftUpToFreeBlock(void);
	static int16 deallocateLru(CacheNodeType);
	static void verifyFailed(unsigned short, char *, unsigned short);
	static void verify(char *, unsigned short);
	static void dumpCache(unsigned char);
	void dump(void);
	static void profileCache(void);
	static int16 getPercentFull(void);
	static void save(char *);
	static void load(char *);
	static void *memBase;
	static CacheNodePtr cache;
	static CacheNodePtr blockRoot;
	static CacheNodePtr freeRoot;
	static CacheNodePtr largestFreeNode;
	static int32 totalBytes;
	static int32 freeBytes;
	static uint16 totalBlocks;
	static uint16 totalAllocatedBlocks;
	static uint16 totalFreeBlocks;
	static int32 largestFreeBytes;
	static int32 allocatedBytes;
	static int32 slop;
	static uint16 garbageCount;
	static uint32 base;
	static uint16 numHandlers;
	static unsigned char hasUninit;
	static uint16 initialized;
	static CacheHandler *handlers[7];
};

void initCache(int32);
void pascal UNINITCACHE(unsigned short);
void uninitCache(void);
void verifyCache(char *, short);
void profileCache(void);
void dump(void);

extern uint16 haltOnFail;

#endif
