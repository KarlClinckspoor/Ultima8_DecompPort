#ifndef CONTAIN_H
#define CONTAIN_H
#include "PORTCPP.H"

#include "ITEM.H"

class Container : public Item
{
public:
	Container(Referent r) : Item(r) {}

	Boolean holds(unsigned short);
	Boolean can_hold(Referent);
	Boolean can_hold(unsigned short, short);
	Boolean tooHeavy(short);
	int16 findItem(short, short);
	void removeContents(void);
	void destroyContents(void);
	int16 getContentsWeight(void);
	int16 getTotalContentsVolume(void);
	int16 getContentsVolume(void);
	int16 countItems(void);
};

extern uint16 dragWeightHack;

#endif
