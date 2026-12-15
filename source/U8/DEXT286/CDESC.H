#ifndef CDESC_H
#define CDESC_H
#include "PORTCPP.H"

#include "CYTABLE.H"

// An 8-byte 286/386 segment descriptor.
class Desc
{
public:
	unsigned short limit;
	unsigned short baseLow;
	unsigned char baseMid;
	unsigned char access;
	unsigned char limitHigh;	// limit bits 16-19 in the low nibble
	unsigned char baseHigh;

	int32 getBase(void);
	void setBase(uint32 base)
	{
		baseLow = base;
		baseMid = base >> 16;
		baseHigh = base >> 24;
	}
	void setLimit(uint32);
	void display(unsigned short);
};

#define RESERVED_SELECTORS 32

// Saves the bases of the reserved selectors and puts them back.
class HoldPointers
{
public:
	uint32 base[RESERVED_SELECTORS];

	HoldPointers(void);
	~HoldPointers(void);
};

class LocalDescriptorTable
{
public:
	static void initialize(void);
	static Desc *getDesc(unsigned short sel) { return &table[sel >> 3]; }
	static uint32 limit;
	static unsigned short mappedSelector;
	static Desc *table;
};

class GlobalDescriptorTable
{
public:
	static void initialize(void);
	static uint32 limit;
	static unsigned short mappedSelector;
	static Desc *table;
};

void GetBiosSegment(void);
void SetVgaScreenDescriptor(void);
unsigned short MapSegment(unsigned short, unsigned short);
int16 pascal MERGEBYTEARRAY(char *, char *, short);
unsigned short getLDT(void);
void initReservedSelectors(void);
void *makePtr(uint32);

extern int16 init;
extern unsigned short TextSelector;
extern char *error;
extern char *delta;
extern char *vector;
extern int16 major;
extern int16 iterations;

#endif
