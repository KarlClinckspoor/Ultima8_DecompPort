#ifndef DESCRIPT_H
#define DESCRIPT_H
#include "PORTCPP.H"

// A selector: table index, table bit (4: local) and privilege level.
class FullSelector
{
public:
	unsigned short sel;

	int16 isGlobal(void) { return !(sel & 4); }
	unsigned short index(void) { return sel >> 3; }
};

struct SegmentFields
{
	uint16 limitLow : 16;
	uint16 baseLow : 16;
	uint16 baseMid : 8;
	uint16 type : 4;
	uint16 system : 1;
	uint16 dpl : 2;
	uint16 present : 1;
	uint16 limitHigh : 4;
	uint16 available : 1;
	uint16 reserved : 1;
	uint16 big : 1;
	uint16 granular : 1;
	uint16 baseHigh : 8;
};

struct GateFields
{
	unsigned short offsetLow;
	unsigned short selector;
	uint16 count : 5;
	uint16 reserved : 3;
	uint16 type : 4;
	uint16 system : 1;
	uint16 dpl : 2;
	uint16 present : 1;
	unsigned short offsetHigh;
};

// An 8-byte segment or gate descriptor.
class Descriptor
{
public:
	union {
		SegmentFields seg;
		GateFields gate;
	};

	Descriptor(void);
	unsigned char operator==(Descriptor &);
	unsigned char operator!=(Descriptor &d) { return !(*this == d); }
	void setBase(uint32);
	void setLimit(uint32);
	uint32 getBase(void);
	uint32 getLimit(void);
	void setOffset(uint32);
	uint32 getOffset(void);
	// A present, ring 3 gate into code segment sel.
	void setGate(unsigned short sel, uint16 gateType)
	{
		gate.selector = sel;
		gate.count = 0;
		gate.reserved = 0;
		gate.type = gateType;
		gate.system = 0;
		gate.dpl = 3;
		gate.present = 1;
	}
};

// What sgdt and sidt store.
struct TableRegister
{
	unsigned short limit;
	uint32 base;
};

class DescMngr
{
public:
	static void init(void);
	static Descriptor getDescriptor(FullSelector);
	static void setDescriptor(FullSelector, Descriptor);
	static Descriptor getGlobalDescriptor(unsigned short);
	static Descriptor getLocalDescriptor(unsigned short);
	static Descriptor getIntDescriptor(unsigned short);
	static void setGlobalDescriptor(unsigned short, Descriptor &);
	static void setLocalDescriptor(unsigned short, Descriptor &);
	static void setIntDescriptor(unsigned short, Descriptor &);
	static unsigned char dosCreateDSAlias(FullSelector, FullSelector &);
	static Descriptor *globalDescriptorTable;
	static Descriptor *localDescriptorTable;
	static Descriptor *interruptDescriptorTable;
	static TableRegister gdtr;
	static TableRegister idtr;
	static unsigned short ldtr;
	static TableRegister simLdtr;
	static unsigned short gdtSel;
	static unsigned short ldtSel;
	static unsigned short idtSel;
};

extern "C" void getRegisters(TableRegister *gdtr, unsigned short *ldtr, TableRegister *idtr);

#endif
