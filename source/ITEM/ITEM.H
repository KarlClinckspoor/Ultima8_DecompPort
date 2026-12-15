#ifndef ITEM_H
#define ITEM_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"
#include "ANIMPRIM.H"
#include "DISPATCH.H"

class Event;
class WorldPoint;

#ifndef TRUE
#define TRUE 1
#define FALSE 0
#endif

typedef unsigned char Boolean;
typedef unsigned short Referent;
typedef unsigned short Type;
typedef unsigned short Frame;
typedef unsigned short Quality;
typedef short Quantity;

// Item status bits (Origin's usecode names where known).
#define IN_DISPLAY_LIST		0x0001
#define DISPOSABLE			0x0002
#define OWNED				0x0004
#define CONTAINED			0x0008
#define INVISIBLE			0x0010
#define FLIPPED				0x0020
#define FAST_ONLY			0x0080
#define CONTAINER_GUMP_OPEN	0x0100
#define ETHEREAL			0x0800
#define FAST_AREA			0x2000

class Item
{
public:
	Referent referent;

	Item(void) { referent = 0; }
	Item(Referent r) { referent = r; }
	Item &operator=(Item item) { referent = item.referent; return *this; }
	Boolean isValid(void) { return referent != 0; }
	void set(Referent r) { referent = r; }
	Boolean isAvatar(void) { return referent == 1; }
	// z 254 marks an item taken off the map.
	Boolean isOffMap(void) { return getZ() == 0xfe; }
	Boolean isFastOnly(void) { return (getStatus() & FAST_ONLY) ? TRUE : FALSE; }

	int16 hurl(short, short, short, short);
	void fall(void);
	void getScreenXY(unsigned short &, unsigned short &);
	int16 getX(void);
	int16 getY(void);
	int16 getGumpX(void);
	int16 getGumpY(void);
	void setGumpXY(short, short);
	unsigned char getZ(void);
	int16 getCX(void);
	int16 getCY(void);
	char getCZ(void);
	void setX(unsigned short);
	void setY(unsigned short);
	void setZ(unsigned char);
	WorldPoint getLoc(void);
	int16 getNext(void);
	int16 getWeight(void);
	int16 getWeightIncludingContents(void);
	int16 getVolume(void);
	int16 getCapacity(void);
	int16 getSurfaceWeight(void);
	void setNext(unsigned short);
	int16 getType(void);
	void setType(unsigned short);
	int16 getFrame(void);
	void setFrame(unsigned short);
	void setNpcNum(short);
	void setNpcArray(short);
	int16 getNpcArray(void);
	void setMapArray(short);
	int16 getMapArray(void);
	int16 getQ(void);
	int16 getQuality(void);
	void setQuality(short);
	int16 getUnkEggType(void);
	void setUnkEggType(short);
	int16 getQuantity(void);
	void setQuantity(short);
	int16 getContents(void);
	int16 getContainer(void);
	int16 getRootContainer(void);
	int16 getGlobNum(void);
	void setGlobNum(uint16);
	void setQ(uint16);
	void setContents(unsigned short);
	int16 getFamily(void);
	char getTypeFlag(short);
	int16 getStatus(void);
	Boolean legal_create(Type, Frame, WorldPoint &);
	Boolean legal_create(Type, Frame, unsigned short, unsigned short, unsigned short);
	Boolean legal_create(Type, Frame, Referent, Quantity);
	Boolean create(Type, Frame);
	void pop(unsigned short, unsigned short, unsigned char);
	void pop(unsigned short);
	void pop(void);
	void pop(const WorldPoint &);
	void popToEnd(unsigned short);
	void push(void);
	void destroy(void);
	void destroyContents(void);
	void removeContents(void);
	void move(unsigned short, unsigned short, unsigned char);
	void move(unsigned short);
	Boolean legal_move(const WorldPoint &, unsigned short, unsigned short);
	Boolean legal_move(Referent &, unsigned short);
	Boolean superlegal_move(WorldPoint &, unsigned short, unsigned short, unsigned short, Boolean *, Referent *);
	void move(const WorldPoint &);
	void move(char);
	char getDirToCoords(unsigned short, unsigned short);
	int16 getDirFromCoords(unsigned short, unsigned short);
	int16 getDirFromItem(Referent);
	char getDirToItem(Referent);
	void getFootpad(short &, short &, short &);
	Boolean touches(Referent);
	Boolean overlaps(Referent);
	Boolean overlapsXY(Referent);
	Boolean isOn(Referent);
	Boolean isCompletelyOn(Referent);
	Boolean isAbove(Referent);
	Boolean isUnder(Referent);
	Boolean ascend(short);
	void getPoint(WorldPoint &);
	Boolean isNpc(void);
	Boolean isInNpc(void);
	void touch(void);
	void setStatus(short);
	void orStatus(short);
	void andStatus(short);
	int16 look(void);
	int16 use(void);
	int16 hit(Referent, short);
	int16 gotHit(Referent, short);
	int16 anim(void);
	int16 bark(char *);
	void grab(void);
	int16 release(void);
	int16 equip(void);
	int16 unequip(void);
	int16 cachein(void);
	int16 combine(void);
	int16 calledFromAnim(void);
	int16 enterFastArea(void);
	int16 leaveFastArea(void);
	int16 cast(unsigned short);
	int16 justMoved(void);
	int16 animGetHit(unsigned short);
	int16 guardianBark(int16);
	int16 AvatarStoleSomething(Referent);
	Boolean findTarget(int16, int16);
	int32 getSliderInput(int16, int16, int16);	// the slider's process: usecode waits on it
	unsigned short ask(unsigned short);		// the answer gump's process, the same
	void openGump(short);
	void closeGump(void);
	Boolean isGumpOpen(void);
	int16 getDamageType(void);
	void receiveHit(Referent, char, short, unsigned short);
	Boolean isExplosive(void);
	Boolean isFixed(void);
	int16 explode(void);
	Boolean canReach(Referent, short, const WorldPoint *, Boolean);
	Boolean canReach(Referent, short);
	void preload(void);
	int16 getRange(Referent);
	int16 getRange(Type, unsigned short, unsigned short);
	int16 getQHi(void);
	void setQHi(short);
	int16 getQLo(void);
	void setQLo(short);
	void shoot(WorldPoint &, short, short);
};

// The item found under a screen point.
class FastItem : public Item
{
public:
	FastItem(void) {}
	FastItem(Referent r) { referent = r; }
};

class ReleaseTrigger : public Process
{
public:
	ReleaseTrigger(Referent);
	virtual void process(void);
};

class SpeechProcess : public Process
{
public:
	SpeechProcess(void);
	virtual void process(void);
};

class Enliven : public Process
{
public:
	Enliven(Referent);
	virtual void process(void);
};

class WaitForKeyGump : public NewGump
{
public:
	uint16 f_34;

	WaitForKeyGump(unsigned short);
	virtual void commandKeyboard(Event &);
};

class DeathGumpProcess : public Process
{
public:
	DeathGumpProcess(void);
	virtual void process(void);
};

class AvatarDeathWatch : public Process
{
public:
	unsigned char f_2a;
	NewGump *gump;

	AvatarDeathWatch(void);
	virtual void process(void);
	void setGump(NewGump *g) { gump = g; }
};

class UnstunNpc : public Process
{
public:
	UnstunNpc(Referent);
	virtual void process(void) { pop(0); }
	virtual void pop(int32);
	virtual void fail(int32);
};

class GetUp : public AnimPrimitive
{
public:
	GetUp(void) : AnimPrimitive(0, (AnimSet)0, 0, 0, 0, 0) {}
	GetUp(Referent npc, char dir) : AnimPrimitive(npc, (AnimSet)4, dir, 0, 0, 0) {}
};

class FallDown : public AnimPrimitive
{
public:
	FallDown(void) : AnimPrimitive(0, (AnimSet)0, 0, 0, 0, 0) {}
	FallDown(Referent npc, char dir) : AnimPrimitive(npc, (AnimSet)14, dir, 0, 0, 0) {}
};

void checkReferent(unsigned short, char *, short);
void selectiveProcessKill(Referent);
Boolean killAllButDeathAnim(Referent, Boolean, Boolean);
void checkForVictoryMusic(void);

extern uint16 dirToXOffset[8];
extern uint16 dirToYOffset[8];
extern char *AvatarDeathYell[3];

#endif
