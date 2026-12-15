#ifndef ANIMPRIM_H
#define ANIMPRIM_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"
#include "ANIMCACH.H"
#include "ANODE.H"
#include "MLIST.H"
#include "TYPE.H"

// The value an AnimPrimitive ends with, read back by the process it notifies.
struct AnimResult
{
	uint16 hit : 1;			// the attack hit something
	uint16 reachedTarget : 1;	// the move touched its target
	uint16 done : 1;			// the animation ran to its end
	uint16 hitTarget : 1;		// the attack hit the target
	uint16 fell : 1;			// the move would leave the NPC unsupported
	uint16 flags : 11;
	uint16 high;

	AnimResult(void) {}
	AnimResult(int32 value) { *(int32 *)this = value; }
	AnimResult &operator=(int32 value) { *(int32 *)this = value; return *this; }
	void clear(void) { *(int32 *)this = 0; }
};
SIZE_IS(AnimResult, 4);

// One animation of an NPC, played a frame per tick; moving ones also move the NPC.
class AnimPrimitive : public ProcessInterrupt
{
public:
	AnimSet anim;
	char dir;
	unsigned char frames;
	unsigned char started;
	unsigned char stopMoving;
	unsigned char collided;
	unsigned char blocked;
	unsigned char standAfter;
	unsigned char trySideways;
	unsigned char failNext;
	AnimResult result;
	uint16 f_3d;
	uint16 target;
	WorldPoint *dest;			// set when only testing a move
	unsigned char savedFirstStep;
	int16 savedLastAnimSet;
	char savedDir;
	unsigned char savedFlipped;
	unsigned char savedFlags2F_5;
	unsigned char savedAnimFrame;

	AnimPrimitive(unsigned short, AnimSet, char, WorldPoint *, unsigned short, unsigned short);
	virtual void process(void);
	virtual void pop(int32);
	virtual void fail(int32);
	virtual void interruptHandler(uint32, uint32);
	virtual WorldPoint getPoint(WorldPoint, char, AnimNode);
	virtual void failFunction(void);
	void initialize(void);
	void figureStartingPhase(void);
	void legalStore(void);
	void legalRevert(void);
	void cleanUp(void);
	void weaponCheck(AnimStreamHeader *, WorldPoint *, AnimNode *);
	void collideWithItem(unsigned short);
	unsigned char checkGravity(WorldPoint, WorldPoint, unsigned short);
};

#endif
