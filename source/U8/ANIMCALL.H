#ifndef ANIMCALL_H
#define ANIMCALL_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"
#include "MLIST.H"

// Makes an item and pops it at a spot.
class ItemCreator : public ProcessInterrupt
{
public:
	uint16 type;
	uint16 frame;
	uint16 x;
	uint16 y;
	unsigned char z;

	ItemCreator(unsigned short, unsigned short, unsigned short, unsigned short, unsigned short, unsigned char);
	virtual void process(void);
};

// Destroys its item, or the item another process made.
class ItemDestroyer : public ProcessInterrupt
{
public:

	ItemDestroyer(unsigned short);
	virtual void process(void);
	virtual void interruptHandler(uint32, uint32);
};

// Makes an item at a spot and runs its frames to the last one.
class FutureAnim : public ProcessInterrupt
{
public:
	uint16 firstFrame;
	uint16 lastFrame;
	uint16 type;
	uint16 x;
	uint16 y;
	unsigned char z;
	unsigned char started;

	FutureAnim(unsigned short, unsigned short, unsigned short, unsigned short, unsigned short, unsigned char);
	virtual void process(void);
};

int16 createItem(unsigned short, unsigned short, unsigned short);
void generalAnimCall(unsigned short);
void deathAnimCall(unsigned short);
void hitAnimCall(unsigned short, unsigned short);

#endif
