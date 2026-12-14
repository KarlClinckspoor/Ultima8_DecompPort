#ifndef DISPATCH_H
#define DISPATCH_H
#include "PORTCPP.H"

#include "..\UI\NEWGUMP.H"
#include "CMPOINT.H"
#include "CMSELECT.H"
#include "CRECT.H"
#include "CDLIST.H"

class AccurateTimer;
class BaseFile;
class Event;
class MouseButtonStatus;
class MouseEvent;
class MouseSelectChronicler;
class MouseSelectEvent;
class NewGump;
class NewGumpId;
class Tracker;
class VGAMouseSelectEvent;
class VGAMouseSelectInspector;

// One event as kept in the record/playback file.
struct RecordedEvent
{
	int16 type;
	int16 x;
	int16 y;
	int32 data;
	uint16 buttons;
	uint32 gameloop;
	uint32 ticks;
};

class Dispatcher
{
public:
	Dispatcher(int16);
	~Dispatcher(void);
	void uninit(void);
	void poll(void);
	void write(const Event &);
	void translateMouse(VGAMouseSelectEvent &, Event *);
	void process(void);
	unsigned char read(void);
	unsigned char readingMyFuture(Event &);
	void send(const Event &);
	void sendInFuture(const Event &);
	void badEvent(NewGump *, const Event &);
	void refresh(Rect);
	void restore(Rect);
	void setExclusive(NewGump *);
	void clrExclusive(void);
	void pushBase(NewGump *);
	void popBase(void);
	NewGump *findGump(NewGumpId *, int16);
	void suspend(void);
	void resume(void);
	unsigned char getNextRecordedEvent(Event &);
	void recordEvent(Event &);
	unsigned char isMouseRightHanded(void);
	void switchHandedness(void);
	NewGump *getBase(void);
	static unsigned char active;
	static uint32 gameloop;
	static int16 reader;
	static int16 writer;
	static int16 futureReader;
	static int16 futureWriter;
	static int16 baseSP;
	static int16 mode;
	static MouseSelectChronicler *theChronicler;
	static VGAMouseSelectInspector *theInspector;
	static Tracker *theTracker;
	static VGAMouseSelectEvent *mouseEventBuffer;
	static BaseFile *eventFile;
	static Event *eventBuffer;
	static Event *futureEventBuffer;
	static Event *event;
	static RecordedEvent *dispatcherMemory;
	static int32 eventCounter;
	static NewGump *exclusive;
	static NewGump *suspended;
	static NewGump **base;
};

// The base gump of a modal loop; its private events hand back the result.
class UncleErnie : public NewGump
{
public:
	int32 *result;

	UncleErnie(int32 *);
	virtual void commandPrivate(Event &);
};

// Runs a gump modally on its own event, restoring the dispatcher afterwards.
class TightDispatcher
{
public:
	NewGump *oldExclusive;
	Event *oldEvent;
	unsigned char pad_08[4];

	TightDispatcher(NewGump *, int32 *);
	~TightDispatcher(void);
	void run(void);
};

class VGAMouseSelectInspector : public MouseSelectInspector
{
public:
	static VGAMouseSelectEvent *get_last_event(void);
};

class MouseButtonStatus
{
public:
	char status;

	MouseButtonStatus(void);
	MouseButtonStatus(int16);
};

class MouseEvent
{
public:
	uint16 _action;
	uint16 _button;
	int16 _x;
	uint16 _y;
	MouseButtonStatus mouseButtonStatus;
	uint16 extraStatus;

	MouseEvent(void);
	int16 get_y(void);
	MouseButtonStatus get_button_status(void);
	uint16 getExtraStatus(void);
	int16 get_button(void);
};

class MouseSelectEvent : public MouseEvent
{
public:
	uint16 _type;
	uint32 _time;

	MouseSelectEvent(MouseSelectCommand, MouseButton, int16, int16);
	MouseSelectEvent(void);
	unsigned char is_valid(void);
	int16 get_type(void);
};

// Mouse coordinates arrive doubled horizontally; get_x halves them for 320 wide.
class VGAMouseSelectEvent : public MouseSelectEvent
{
public:
	VGAMouseSelectEvent(void);
	int16 get_x(void);
};

int16 keyWaiting(void);
int32 Dispatch(NewGump *);

extern Dispatcher *dispatcher;
extern AccurateTimer *atimer;
extern char *eventFileDesc;

#endif
