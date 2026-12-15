#ifndef UPROCESS_H
#define UPROCESS_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"
#include "INTER.H"

class BaseFile;
class FastFlex;
class Item;

// A usecode process: runs one event routine of a unit (usecode class).
class UnkProcess : public Process
{
public:
	uint16 unit;
	Routine routine;
	uint32 *resultDest;	// receives the result when the routine returns
	uint16 thisOffset;		// stack offset of the pushed this pointer
	unsigned char thisSize;
	unsigned char finished;
	unsigned char running;
	char *killed;			// set while running when the process is freed

	UnkProcess(uint32 *, void *, unsigned short, unsigned short, unsigned short, unsigned char, char *, int16);
	virtual void process(void);
	virtual void freeMemory(void);
	virtual void load(BaseFile *);
	virtual void save(BaseFile *);
};

// Record 1 of the usecode file: one entry per unit.
class Overload
{
public:
	uint32 events;	// bit n set: the unit handles event n
	char name[9];
};
SIZE_IS(Overload, 13);

// A unit's code, loaded on demand and cached.
class UnitIndex
{
public:
	uint16 unit;
	char *code;
	uint16 useCount;
	uint16 size;
};

#define MAX_UNITS	30

class RoutineIndex
{
public:
	RoutineIndex(void);
	~RoutineIndex(void);
	static UnitIndex *findUnit(unsigned short, UnitIndex *&);
	static int16 getNumFree(void);
	static char *getCode(unsigned short, unsigned short, unsigned char, int32);
	static void markUnused(unsigned short);
	static unsigned char cacheOut(int16);
	static Overload *overloadTable;
	static int32 unkMemoryUsed;
	static int32 maxUnkMemory;
	static UnitIndex unitIndex[MAX_UNITS];
};

unsigned char mangleName(char *, char *);
void enumMangle(char *, const char *);
void initCFunctions(void);
void initUnk(void);
void reloadUnk(void);
unsigned char spawnUnk(Item *, uint32, unsigned short, unsigned short &, uint32);
void resetRef(unsigned short, unsigned short);
void setRef(unsigned short, unsigned short, unsigned short);

extern FastFlex *usecodeFile;
extern unsigned char failedInit;
extern unsigned char unkInitted;
extern void **cTable;
extern uint16 numCFunctions;

#endif
