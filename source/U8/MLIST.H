#ifndef MLIST_H
#define MLIST_H
#include "PORTCPP.H"

#ifndef __TURBOC__
#include <stdarg.h>
#endif

class BaseFile;
class PidEntry;

// A list word: a pid with flag bits above it, or an operator (0x400 set).
class PidEntry
{
public:
	uint16 value;

	PidEntry(void) {}
	PidEntry(uint16 v) { value = v; }
	uint16 getPid(void) { return value & 0x3ff; }
	unsigned char isOperator(void) { return (value & 0x400) ? 1 : 0; }
	unsigned char isPid(void) { return !isOperator(); }
	unsigned char isPassiveInt(void) { return (value & 0x800) ? 1 : 0; }
	unsigned char isActiveInt(void) { return (value & 0x1000) ? 1 : 0; }
	unsigned char isPassiveDep(void) { return (value & 0x2000) ? 1 : 0; }
	unsigned char isActiveDep(void) { return (value & 0x4000) ? 1 : 0; }
	unsigned char isUsed(void) { return isPassiveInt() || isActiveInt() || isPassiveDep() || isActiveDep(); }
};

class List
{
public:
	uint16 count;
	uint16 linearType;
	uint16 *data;

	List(void) { count = 0; data = 0; linearType = 0; }
	~List(void);
	virtual void load(BaseFile *);
	virtual void save(BaseFile *);
	int16 constructList(unsigned short, ...);
#ifndef __TURBOC__
	int16 constructListV(unsigned short, va_list);	// the port's: the words from a va_list
#endif
	void clear(void);
	int16 addToList(unsigned short);
	int16 appendToList(unsigned short);
	int16 removeFromList(unsigned short);
	uint16 getMember(unsigned short);
	void setMember(unsigned short, unsigned short);
	int16 isInList(unsigned short);
	PidEntry isPidInList(unsigned short);
	PidEntry isPidInList(unsigned short, unsigned short &);
	void setListSize(unsigned short);
	unsigned char isAllocated(void) { return data != 0; }
	void setLinearType(uint16 type) { linearType = type; }
};

#endif
