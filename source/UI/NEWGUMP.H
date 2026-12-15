#ifndef NEWGUMP_H
#define NEWGUMP_H
#include "PORTCPP.H"

#include <stddef.h>
#include "CDLIST.H"
#include "CRECT.H"

class NewGump;

enum EventType ENUM16
{
	EventType_0,
	EVENT_NONE,
	EVENT_PRIVATE = 0x10
};

class NewGumpList : public DoubleLinkedList
{
public:
	NewGumpList(void);
	virtual ~NewGumpList(void);
	NewGump *hasType(unsigned char);
	NewGump *getHead(void);
	void attach(NewGump *);
	void moveToTail(NewGump *);
	unsigned char detach(NewGump *);
	unsigned char remove(NewGump *);
	NewGump *operator[](int16);
	NewGump *hasInstance(unsigned char);
	NewGump *hasType(unsigned char, NewGump *&);
	NewGump *hasGump(unsigned char, unsigned char);
};

class Event
{
public:
	int16 type;
	int16 x;
	int16 y;
	int32 data;
	void *extra;
	uint16 f_0e;
	NewGump *to;
	NewGump *from;

	Event(EventType = EVENT_NONE, int16 = 0, int16 = 0, int32 = 0, NewGump * = 0, NewGump * = 0, void * = 0);
	unsigned char isSingle(void);
	unsigned char isDouble(void);
	unsigned char isRelease(void);
	char isShift(void);
	char isCtrl(void);
	char isAlt(void);
};

// Type in the high byte, instance in the low; f_02 holds the complement as a check.
class NewGumpId
{
public:
	uint16 instance;
	uint16 f_02;
	unsigned char f_04;

	DECL_INLINE NewGumpId(unsigned char, unsigned char);
	NewGumpId(uint16 = 0);
	unsigned char getType(void);
	int16 operator==(NewGumpId);
	unsigned char getInstance(void);
	int16 get(void);
	unsigned char check(void);
};

class NewGump : public DoubleLink
{
public:
	NewGumpId newGumpId;
	NewGumpList newGumpList;
	NewGump *parent;
	uint32 f_1d;
	Rect rect;
	int32 visibilityStack;	// two bits per level, top in the low bits
	unsigned char f_2d;
	unsigned char f_2e;
	unsigned char f_2f;
	int16 *hotKeys;

	NewGump(NewGumpId, NewGump *, int32);
	virtual ~NewGump(void);
	virtual void commandNoEvents(Event &) {}
	virtual void commandMouseLeft(Event &) {}
	virtual void commandMouseRight(Event &) {}
	virtual void commandMouseMovement(Event &) {}
	virtual void commandPrivate(Event &) {}
	virtual void commandKeyboard(Event &);
	virtual void commandBroadCast(Event &) {}
	virtual void commandMouseEscape(Event &) {}
	virtual void commandMouseBoth(Event &) {}
	virtual void commandJoystick(Event &) {}
	virtual unsigned char commandAsk(Event &) { return 0; }
	virtual void draw(short, short) { drew = 0; }
	virtual void command(Event &);
	virtual unsigned char collide(Event &event) { return contains(event); }
	virtual void killMyself(void);
	void moveto(short, short);
	void popVisibility(void);
	void attach(NewGump *);
	static void *operator new(size_t);
	static void operator delete(void *);
	unsigned char isInvisible(void);
	void makeInvisible(void);
	void refresh(short, short, Rect);
	void refresh(void);
	NewGump *findTargetedGump(Event);
	unsigned char caresAbout(Event &, NewGump *&, int16);
	unsigned char contains(Event &);
	void pushVisibility(int16);
	unsigned char kidnap(NewGump *, NewGump *);
	int16 get_dx(void);
	int16 get_dy(void);
	int16 getRelX(Event &);
	int16 getRelY(Event &);
#ifdef __TURBOC__
	void registerHotKeys(...);
#else
	void registerHotKeys(int16, ...);	// the port's: C++ reads no ... without a named parameter
#endif
	unsigned char searchHotKeys(Event &);
	void restore(Rect);
	void restore(void);
	void setExclusive(NewGump *);
	void clrExclusive(void);
	void send(const Event &);
	void sendInFuture(const Event &);
	void badEvent(NewGump *, const Event &);
	void check(char *, int16);
	unsigned char brattsApprove(Event &);
	int16 visibility(void);
	void detach(NewGump *);
	static NewGump *prevMouseMoveGump;
	static unsigned char drew;
	static int16 gumpCount;
	static int16 maxGumpCount;
};

// Stands in for "no gump" where a null pointer means "not decided yet".
extern NewGump nullGump;

#endif
