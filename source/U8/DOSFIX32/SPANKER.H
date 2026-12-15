#ifndef SPANKER_H
#define SPANKER_H
#include "PORTCPP.H"

#include <phapi.h>

class Descriptor;

// Hooks every interrupt through a jump table so 32-bit registers survive the
// extender's handlers, and samples cs:ip for the profiler.
class Spanky
{
public:
	static void init(void);
	static void initIdtGate(void);
	static void uninit(void);
	static void dosSetPassToProtVec(short, PIHANDLER, PIHANDLER *, REALPTR *);
	static void dosSetRealProtVec(short, PIHANDLER, REALPTR, PIHANDLER *, REALPTR *);
	static void setIdtrToOriginal(void);
	static void setIdtrToIntercept(void);
	static unsigned char isIntact(void);
	static void bufferProfileData(void);
	static int32 getNextCsIp(void);
	static void setOriginalIdtAddress(uint32);
	static void checkProfiler(void);
	static void toggleProfiler(void);
	static unsigned char haveCsIps(void) { return numCsIpPtrs != 0; }
	static uint32 *csIpPtrArray;
	static uint32 *csIpPtrRetrievalArray;
	static unsigned short numCsIpPtrs;
	static unsigned short numCsIpRetrievalPtrs;
	static unsigned short currentCsIpRetrievalPtr;
	static unsigned char csIpPtrOverflow;
	static unsigned char csIpPtrRetrievalOverflow;
	static unsigned char profiling;
	static uint32 *profilePtr;
	static int32 nextProfileSlot;
	static unsigned char profilerInitialized;
	static unsigned char intercepting;
	static unsigned char initialized;
	static Descriptor *interceptorBuffer;
	static Descriptor *origBuffer;
	static void *intJumpTable;
	static void *patchPointer;
	static unsigned short setRegsCodeSeg;
	static unsigned short setRegsOrigCodeOff;
	static unsigned short setRegsNewCodeOff;
	static uint32 originalIdtAddress;
	static uint32 newIdtAddress;
};

void pascal FREESPANKER(unsigned short);
void initSpanky(void);
void uninitSpanky(void);

extern "C" void getIntJumpTable(void);
extern "C" void getPatchPosition(void);
extern "C" void getSetRegsCodeInfo(void);

extern void (*setOrigIdtrCallGate)(void);
extern void (*setNewIdtrCallGate)(void);

#endif
