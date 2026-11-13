// CACHENOD: the port's game/xcache/cachenod.cpp (included, compiled as it is).
//
// The routines take a CacheNodePtr (a 32-bit offset into the cache block at memBase; the DOS
// side passes a far pointer to it, the fuzzer the same 4 bytes as a buffer) and one argument.
// The cache block is the fuzzer's buffer (over 64K: the DOS side gives it one big
// descriptor, so the 32-bit offsets reach past 64K on both sides). cache.cpp and handler.cpp
// are not linked: the statics the routines use are defined here, as storage only.
#include "cachenod.cpp"

#include "fuzzhost.h"

CacheNodePtr CacheNodePtr::cache(0);
CacheNodePtr CacheNodePtr::blockRoot(0);
CacheNodePtr CacheNodePtr::freeRoot(0);
CacheNodePtr CacheNodePtr::largestFreeNode(0);
int32_t CacheNodePtr::freeBytes = 0;

// shiftUpAsm stores a handle's new value in CacheHandler::handles[handle]; the DOS code
// stores it at DGROUP:2A40h + handle * 4, where the pointer CacheHandler::handles sits (see
// FINDINGS-world.md). The table here stands for those DGROUP bytes: the target declares the
// DOS global at CacheHandler::handles and this array as its port counterpart.
#define FZ_HANDLES 64
static uint32_t fz_handles[FZ_HANDLES];
uint32_t *CacheHandler::handles = fz_handles;

FZ_GLOBAL(cache_cache, CacheNodePtr::cache);
FZ_GLOBAL(cache_blockRoot, CacheNodePtr::blockRoot);
FZ_GLOBAL(cache_freeRoot, CacheNodePtr::freeRoot);
FZ_GLOBAL(cache_largestFreeNode, CacheNodePtr::largestFreeNode);
FZ_GLOBAL(cache_freeBytes, CacheNodePtr::freeBytes);
FZ_GLOBAL(cache_handles, fz_handles);

static_assert(sizeof(CacheNodePtr) == 4, "CacheNodePtr is the 32-bit offset");

#define NODE(p) (*(CacheNodePtr *)(p))
#define CN_VOID(name, call) \
	FZ_EXPORT void fz_cn_##name(uint8_t *block, uint8_t *node, uint32_t arg) \
	{ CacheNodePtr::memBase = block; (void)arg; call; }
#define CN_RET(type, name, call) \
	FZ_EXPORT type fz_cn_##name(uint8_t *block, uint8_t *node, uint32_t arg) \
	{ CacheNodePtr::memBase = block; (void)arg; return call; }

CN_VOID(freeSpaceToBlockMru, NODE(node).freeSpaceToBlockMru())
CN_VOID(makeMru, NODE(node).makeMru())
CN_RET(int16_t, unlinkFromMruThread, NODE(node).unlinkFromMruThread())
CN_VOID(unlinkFromBlockThread, NODE(node).unlinkFromBlockThread())
CN_VOID(blockThreadInsertAfter, NODE(node).blockThreadInsertAfter(CacheNodePtr(arg)))
CN_VOID(mruThreadReplace, NODE(node).mruThreadReplace(CacheNodePtr(arg)))
CN_VOID(addToFreeChain, NODE(node).addToFreeChain())
CN_VOID(setMergeLink, NODE(node).setMergeLink(CacheNodePtr(arg)))
CN_VOID(reset, NODE(node).reset(CacheNodePtr(arg)))
CN_VOID(shiftUpSet, NODE(node).shiftUpSet(CacheNodePtr(arg)))
CN_VOID(setDummyNodes, CacheNodePtr::setDummyNodes())
CN_RET(int32_t, getSum, NODE(node).getSum())
CN_RET(int32_t, getSize, NODE(node).getSize())
CN_RET(int32_t, getLess, NODE(node).getLess())
CN_RET(int32_t, getMore, NODE(node).getMore())
CN_RET(int32_t, getNext, NODE(node).getNext())
CN_RET(int32_t, getPrev, NODE(node).getPrev())
CN_RET(int16_t, getHandle, NODE(node).getHandle())
CN_RET(uint16_t, getSizeDiff, NODE(node).getSizeDiff())
CN_RET(int16_t, getType, NODE(node).getType())
CN_VOID(setSize, NODE(node).setSize((int32_t)arg))
CN_VOID(setSum, NODE(node).setSum((int32_t)arg))
CN_VOID(setNext, NODE(node).setNext(CacheNodePtr(arg)))
CN_VOID(setPrev, NODE(node).setPrev(CacheNodePtr(arg)))
CN_VOID(setType, NODE(node).setType((CacheNodeType)(int16_t)arg))
CN_VOID(setSizeDiff, NODE(node).setSizeDiff((uint8_t)arg))
CN_VOID(setHandle, NODE(node).setHandle((uint16_t)arg))
CN_VOID(shiftFreeBlock, NODE(node).shiftFreeBlock((int32_t)arg))

// The pointer returned (memBase + the moved node's type word) as its offset from memBase.
FZ_EXPORT uint32_t fz_cn_shiftUpAsm(uint8_t *block, uint8_t *node, uint32_t arg)
{
	CacheNodePtr::memBase = block;
	return (uint32_t)((char *)NODE(node).shiftUpAsm((int32_t)arg) - (char *)block);
}
