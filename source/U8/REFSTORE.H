#ifndef REFSTORE_H
#define REFSTORE_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"
#include "KERNEL.H"

class RefStorage;
class StorageData;

// Delivers one hit or got-hit event to an item as a process.
class StorageData : public Process
{
public:
	RefStorage *storage;
	uint16 other;
	short force;
	uint16 index;
	ProcessType event;
	unsigned char invalidated;

	StorageData(RefStorage *, ProcessType, unsigned short, unsigned short, short);
	virtual void process(void);
	virtual ~StorageData(void);
	void setIndex(uint16 i) { index = i; }
};

// The events of one movement, run once it is done.
class RefStorage
{
public:
	StorageData **list;
	int16 size;
	uint16 count;

	RefStorage(short);
	~RefStorage(void);
	void set(StorageData *);
	void invalidate(unsigned short);
	void execute(void);
};

#endif
