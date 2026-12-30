/* debug.cpp: stopping the game's scripts (debug.h, docs/LIVE-VIEW.md, "Stopping scripts").

   The interpreter (source/U8/INTER.C) asks here before each instruction, only when an editor started the game. To stop
   is to not come back from that: the game's thread waits, its clock stands still as under F11, and the window goes on
   being drawn. Nothing of the game is changed. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "PORTCPP.H"
#include "KERNEL.H"
#include "UPROCESS.H"
#include "YAMM.H"
#include "ITEM.H"
#include "ITEMDATA.H"
#include "TYPE.H"
#include "FLAG.H"
#include "live.h"
#include "drive.h"
#include "debug.h"
extern "C" {
#include "port.h"
#include "platform/plat.h"
#include "ui/settings.h"
#include "sys/cheat.h"
}

extern "C" int16_t rp_request;

enum { LOCALS = 0x5a, CALL = 0x10, CALLFAR = 0x11, INTRINSIC = 0x0f, SPAWN = 0x57, SPAWNINLINE = 0x58, RETURN = 0x50, SUSPEND = 0x53, EXCLUSIVE = 0x78 };
enum { GO, INTO, OVER, OUT };
enum { MAX_POINTS = 256, MAX_LOGS = 8, HISTORY = 2048, LONG_RUN = 300000 };

unsigned char port_debug_on;

static unsigned char stopped, wantPause;
static int leaving;
static long testEvery, testCount, testStops;
static long ran;		// instructions since the main loop came round

// The step being taken: from where, and in which script. A script is known by its number too, since memory is given again.
static struct
{
	int how;
	Routine *of, *parent;	// parent: the script that started it, when the step went in there
	uint16 pid, parentPid, bp, unit, from, to;
	unsigned char last;		// the instruction it ran last
	unsigned char entering;	// that was a call: the frame is not made yet
} step;

// Something of the game's that holds a value: what is watched, compared, written down and changed.
enum { NOTHING, LOCAL, STRING, FLAG, ITEM };
enum { AT_X, AT_Y, AT_Z, SHAPE, FRAME, STATUS, QUALITY, NPC, MAP, FIELDS };

struct Holder
{
	unsigned char kind;
	int a, b;		// LOCAL: from the call's frame, bytes; STRING: from the frame; FLAG: bit, width; ITEM: slot (0: the script's), field
};

struct Held
{
	long n;
	char s[256];	// a STRING's, else empty
};

// Where and when to stop, or to write down values and go on
enum { AT, ON_ITEM, ON_EVENT, ON_CALL, WATCH };
struct StopPoint
{
	int id;
	unsigned char kind, armed, waiting;	// waiting: at a routine's first instruction, which makes its frame: looked at after it
	unsigned char quiet, logs;			// quiet: does not stop
	unsigned char known;				// a watch's: there is a value to compare with
	uint16 a, b;						// AT: class, offset; ON_...: which
	Holder watch;
	const Routine *of;					// of a LOCAL or STRING watched: the script, and the call
	uint16 pid, bp;
	Held was;
	Holder when;							// NOTHING: always
	unsigned char op;
	Held than;
	long count, hits;					// only the hit of this number; 0: each
	Holder log[MAX_LOGS];
};
static StopPoint points[MAX_POINTS];
static int pointCount;

// What ran last, each instruction
static struct Ran { uint16 unit, offset, pid, bp; } history[HISTORY];
static unsigned long recorded;
static unsigned char betweenPasses = 1;		// the main loop has come round since the last instruction
static unsigned char lastOp;

static unsigned char read(const Holder &p, const Routine *r, int bp, Held *v)
{
	v->s[0] = 0;
	v->n = 0;
	switch (p.kind)
	{
	case LOCAL:
	case STRING:
	{
		int at = bp + p.a, size = p.kind == STRING ? 2 : p.b;

		if (at < 0 || at + size > (int)sizeof r->buffer)
			return 0;
		const char *from = r->buffer + at;
		v->n = size == 1 ? *(const signed char *)from : size == 2 ? *(const int16 *)from : *(const int32 *)from;
		if (p.kind == STRING)
		{
			uint16 handle = (uint16)v->n;

			v->n = 0;
			if (handle && handle < YAMM_SIZE)
				snprintf(v->s, sizeof v->s, "%.*s", (int)(YAMM_SIZE - handle), Yamm::buffer + handle);
		}
		return 1;
	}
	case FLAG:
		for (int i = p.b - 1; i >= 0; i--)
			v->n = v->n << 1 | (GlobalFlag::bits[(p.a + i) >> 3] >> ((p.a + i) & 7) & 1);
		return 1;
	case ITEM:
	{
		int i = p.a ? p.a : port_script_item(r->process);

		if (i <= 0 || i >= MAX_ITEMS)
			return 0;
		switch (p.b)
		{
		case AT_X: v->n = ItemData::xArray[i]; break;
		case AT_Y: v->n = ItemData::yArray[i]; break;
		case AT_Z: v->n = ItemData::zArray[i]; break;
		case SHAPE: v->n = ItemData::typeArray[i]; break;
		case FRAME: v->n = (unsigned short)Item(i).getFrame(); break;
		case STATUS: v->n = ItemData::statusArray[i]; break;
		case QUALITY: v->n = ItemData::qArray[i]; break;
		case NPC: v->n = ItemData::npcNumArray[i]; break;
		case MAP: v->n = ItemData::mapNumArray[i]; break;
		}
		return 1;
	}
	}
	return 0;
}

static unsigned char holds(const StopPoint &p, const Routine *r)
{
	Held v;
	int d;

	if (p.when.kind == NOTHING)
		return 1;
	if (!read(p.when, r, p.kind == WATCH && p.of ? p.bp : r->bp, &v))
		return 0;
	d = p.when.kind == STRING ? strcmp(v.s, p.than.s) : v.n < p.than.n ? -1 : v.n > p.than.n;
	switch (p.op)
	{
	case 0: return d == 0;
	case 1: return d != 0;
	case 2: return d < 0;
	case 3: return d <= 0;
	case 4: return d > 0;
	default: return d >= 0;
	}
}

static int put(char *to, int size, const Holder &p, const Held &v)
{
	int n = p.kind == STRING ? snprintf(to, size, "%s", v.s) : snprintf(to, size, "%ld", v.n);

	n = n < size ? n : size - 1;
	for (int i = 0; i < n; i++)		// one line, whatever a text holds
		if ((unsigned char)to[i] < ' ')
			to[i] = ' ';
	return n;
}

extern "C" void debug_start(void)
{
	port_debug_on = !rp_request;
}

static void testEnd(void)
{
	fprintf(stderr, "u8port: test: scripts stopped %ld times in %ld instructions\n", testStops, testCount);
}

extern "C" void debug_test_stops(void)
{
	const char *n = getenv("U8PORT_TEST_STOPS");

	if (!n || !cheat_allowed() || (testEvery = atol(n)) < 1)
		return;
	port_debug_on = 1;
	atexit(testEnd);
}

extern "C" void debug_pass(void)
{
	ran = 0;
	betweenPasses = 1;
}

extern "C" int debug_stopped(void)
{
	return stopped;
}

extern "C" void debug_leave(void)
{
	__atomic_store_n(&leaving, 1, __ATOMIC_RELEASE);
}

// Which class's code this is in, and where
unsigned char port_script_place(const char *ip, uint16 *unit, uint16 *offset)
{
	static int last;

	for (int n = -1; n < MAX_UNITS; n++)
	{
		int i = n < 0 ? last : n;
		const UnitIndex &u = RoutineIndex::unitIndex[i];

		if (u.unit && u.code && ip >= u.code && ip < u.code + u.size)
		{
			last = i;
			*unit = u.unit;
			*offset = ip - u.code;
			return 1;
		}
	}
	return 0;
}

int port_script_item(const UnkProcess *p)
{
	return p->ref || p->thisSize != 2 ? p->ref : *(const uint16 *)(p->routine.buffer + sizeof p->routine.buffer - 2);
}

// Why, the script, its calls from the innermost out, then its stack and the heap of strings and lists as they are.
static void tell(Routine *r, const char *why, const char *more = "")
{
	static struct Ran last[HISTORY];
	unsigned long k, from = recorded > HISTORY ? recorded - HISTORY : 0;
	char text[4000];
	int n;
	char *ip = r->ip;
	uint16 bp = r->bp, unit, offset;

	for (k = from; k < recorded; k++)
		last[k - from] = history[k % HISTORY];
	const LivePart ranParts[] = {{last, (unsigned long long)(recorded - from) * sizeof *last}};
	live_parts('R', ranParts, 1);

	n = snprintf(text, sizeof text, "stopped %s %d %d\n%sstack %u %d\n", why, r->process->pid, port_script_item(r->process), more,
		(unsigned)port_far_long(r->buffer), (int)(r->sp - r->buffer));
	while (n < (int)sizeof text - 160 && port_script_place(ip, &unit, &offset))
	{
		n += snprintf(text + n, sizeof text - n, "at %d %d %d\n", unit, offset, bp);
		if (bp + 6 > (int)sizeof r->buffer)
			break;
		int32 back = *(int32 *)(r->buffer + bp + 2);
		if (!back)
			break;
		ip = FAR_PTR(back);
		bp = *(uint16 *)(r->buffer + bp);
	}
	const int item = port_script_item(r->process);
	if (item > 0 && item < MAX_ITEMS)
	{
		Holder field = {ITEM, item, 0};
		Held v;

		n += snprintf(text + n, sizeof text - n, "item");
		for (field.b = 0; field.b < FIELDS; field.b++)
			if (read(field, r, 0, &v))
				n += snprintf(text + n, sizeof text - n, " %ld", v.n);
		text[n++] = '\n';
	}
	text[n++] = '\n';
	const LivePart parts[] = {{text, (unsigned long long)n}, {r->buffer, sizeof r->buffer}, {Yamm::buffer, YAMM_SIZE}, {GlobalFlag::bits, 0x400}};
	live_parts('D', parts, GlobalFlag::bits ? 4 : 3);
}

static void nestedCommands(void)
{
	int was = drive_nested;

	drive_nested = 1;
	live_commands();
	drive_nested = was;
}

static void stop(Routine *r, const char *why, const char *more = "")
{
	step.how = GO;
	wantPause = 0;
	step.of = r;
	step.pid = r->process->pid;
	stopped = 1;
	port_live_now();
	tell(r, why, more);
	while (stopped && live_on() && !__atomic_load_n(&leaving, __ATOMIC_ACQUIRE))
	{
		port_pause(1);		// again each time: the settings screen, closed, lets the clock go
		nestedCommands();
		if (stopped)
			plat_sleep_ns(2000000);
	}
	if (__atomic_load_n(&leaving, __ATOMIC_ACQUIRE))
	{
		port_pause(1);
		port_pause_wait();
	}
	stopped = 0;
	if (!live_on())		// the editor is gone: play on
	{
		pointCount = 0;
		step.how = GO;
	}
	if (!settings_open())	// else its closing does it
		port_pause(0);
	live_text('D', "running\n", 8);
}

// Is the step done, before this instruction?
static unsigned char stepped(Routine *r, uint16 unit, uint16 offset)
{
	const unsigned char op = *r->ip;

	if (r != step.of || r->process->pid != step.pid)
	{
		if (op == LOCALS)
			return 0;
		// The script it was in has ended, and the one that started that goes on.
		if (step.last == RETURN)
		{
			step.how = GO;
			return r == step.parent && r->process->pid == step.parentPid;
		}
		// Started by the instruction the step is at.
		if (step.how == INTO && (step.last == SPAWN || step.last == SPAWNINLINE || step.last == INTRINSIC))
		{
			step.parent = step.of;
			step.parentPid = step.pid;
			return 1;
		}
		return 0;
	}
	if (step.last == CALL || step.last == CALLFAR)
		step.entering = 1;
	else if (op == LOCALS)		// a routine begins, and nothing called it: a new script, with the number and memory of the one that ended
	{
		step.how = GO;
		return 0;
	}
	step.last = op;
	if (step.entering)
	{
		if (op == LOCALS)
			return 0;
		step.entering = 0;
		return step.how == INTO;
	}
	if (r->bp > step.bp)		// back in what called it
		return 1;
	if (r->bp < step.bp || step.how == OUT)
		return 0;
	return unit != step.unit || offset < step.from || offset >= step.to || offset == step.from;
}

// The point comes true here: written down, or a reason to stop (1)
static unsigned char hit(StopPoint &p, Routine *r, uint16 unit, uint16 offset, char *more, int size)
{
	if (!holds(p, r) || p.count && ++p.hits != p.count)
		return 0;
	if (!p.quiet)
	{
		int n = (int)strlen(more);
		snprintf(more + n, size - n, "point %d\n", p.id);
		return 1;
	}
	char text[2600];
	int n = snprintf(text, sizeof text, "%d %d %d %d %d", p.id, r->process->pid, port_script_item(r->process), unit, offset);
	for (int i = 0; i < p.logs; i++)
	{
		Held v;

		text[n++] = 0;
		if (read(p.log[i], r, p.kind == WATCH && p.of ? p.bp : r->bp, &v))
			n += put(text + n, sizeof text - n - 1, p.log[i], v);
	}
	live_text('L', text, n);
	return 0;
}

static void endWatch(StopPoint &p)
{
	char text[40];

	live_text('E', text, snprintf(text, sizeof text, "ended %d", p.id));
	p.armed = 0;
}

// A watch: has it changed since the last instruction?
static unsigned char changed(StopPoint &p, Routine *r, char *more, int size)
{
	Held now;

	if (p.of)
	{
		if (r != p.of)
			return 0;
		if (r->process->pid != p.pid || r->bp > p.bp)		// ended in a way not seen below, and this is another in its place
		{
			endWatch(p);
			return 0;
		}
	}
	if (!read(p.watch, r, p.bp, &now))
		return 0;
	if (p.of && r->bp == p.bp && *r->ip == RETURN)		// the call's last instruction: looked at once more
		endWatch(p);
	if (!p.known)
	{
		p.was = now;
		p.known = 1;
		return 0;
	}
	if ((now.n == p.was.n && !strcmp(now.s, p.was.s)))
		return 0;
	int n = snprintf(more, size, "old ");
	n += put(more + n, size - n, p.watch, p.was);
	n += snprintf(more + n, size - n, "\nnew ");
	n += put(more + n, size - n, p.watch, now);
	// The engine ran since then, if the last script had let go.
	if (betweenPasses || recorded < 2 || lastOp == SUSPEND
		|| (lastOp == RETURN || lastOp == EXCLUSIVE) && history[(recorded - 2) % HISTORY].pid != r->process->pid)
		snprintf(more + n, size - n, "\nby engine\n");
	else
	{
		const Ran &by = history[(recorded - 2) % HISTORY];		// the last is the one about to run
		snprintf(more + n, size - n, "\nby %d %d %d\n", by.unit, by.offset, by.pid);
	}
	p.was = now;
	return 1;
}

static unsigned char comesTo(const StopPoint &p, const Routine *r, uint16 unit, uint16 offset)
{
	const unsigned char op = *r->ip;

	switch (p.kind)
	{
	case AT:
		return p.a == unit && p.b == offset;
	case ON_CALL:
		return op == INTRINSIC && *(const uint16 *)(r->ip + 2) == p.a;
	case ON_ITEM:		// a script begins: nothing is under its frame but the end
		return op == LOCALS && *(const int32 *)r->sp == 0 && port_script_item(r->process) == p.a;
	case ON_EVENT:
		return op == LOCALS && *(const int32 *)r->sp == 0 && *(const uint32 *)(r->ip - offset + 4 * p.a) == offset;
	}
	return 0;
}

static void record(const Routine *r, uint16 unit, uint16 offset)
{
	Ran &h = history[recorded++ % HISTORY];

	h.unit = unit;
	h.offset = offset;
	h.pid = r->process->pid;
	h.bp = r->bp;
}

void port_debug_step(Routine *r)
{
	uint16 unit = 0, offset = 0;
	unsigned char stopHere = 0, watched = 0;
	char more[1200], one[1200];
	int i;

	if (testEvery)
	{
		if (port_script_place(r->ip, &unit, &offset))
			record(r, unit, offset);
		if (++testCount % testEvery == 0)
		{
			testStops++;
			port_pause(1);
			tell(r, "test");
			plat_sleep_ns(200000);
			port_pause(0);
		}
		return;
	}
	// A script that never lets go: the main loop does not come to read what the editor says.
	if (++ran >= LONG_RUN)
	{
		ran = 0;
		nestedCommands();
	}
	if (!live_on())
	{
		pointCount = 0;
		step.how = GO;
		wantPause = 0;
		return;
	}
	if (!port_script_place(r->ip, &unit, &offset))
		return;
	record(r, unit, offset);
	const unsigned char begins = *r->ip == LOCALS;
	more[0] = 0;
	for (i = 0; i < pointCount; i++)
	{
		StopPoint &p = points[i];

		if (!p.armed)
			continue;
		one[0] = 0;
		if (p.kind == WATCH)
		{
			if (changed(p, r, one, sizeof one) && hit(p, r, unit, offset, one, sizeof one) && !watched)
			{
				watched = 1;
				strcpy(more, one);
			}
			continue;
		}
		if (!p.waiting && !comesTo(p, r, unit, offset))
			continue;
		p.waiting = begins;
		if (!begins && hit(p, r, unit, offset, one, sizeof one) && !stopHere && !watched)
		{
			stopHere = 1;
			strcpy(more, one);
		}
	}
	betweenPasses = 0;
	lastOp = *r->ip;
	unsigned char done = step.how != GO && stepped(r, unit, offset);
	if (watched)
		stop(r, "watch", more);
	else if (stopHere)
		stop(r, "break", more);
	else if (done)
		stop(r, "step");
	else if (wantPause && !begins)
		stop(r, "pause");
}

// ---- What the editor says ----

static long number(const char *&p, unsigned char *ok)
{
	char *end;
	long v = strtol(p, &end, 10);

	if (end == p)
		*ok = 0;
	p = end;
	return v;
}

static unsigned char word(const char *&p, char *to, int size)
{
	int n = 0;

	while (*p == ' ')
		p++;
	while (*p && *p != ' ' && n < size - 1)
		to[n++] = *p++;
	to[n] = 0;
	return n > 0;
}

// KIND A B
static unsigned char place(const char *&p, Holder *to)
{
	char kind[8];
	unsigned char ok = word(p, kind, sizeof kind);

	to->a = (int)number(p, &ok);
	to->b = (int)number(p, &ok);
	to->kind = !strcmp(kind, "local") ? LOCAL : !strcmp(kind, "string") ? STRING : !strcmp(kind, "flag") ? FLAG : !strcmp(kind, "item") ? ITEM : NOTHING;
	if (!ok)
		return 0;
	switch (to->kind)
	{
	case LOCAL: return to->b == 1 || to->b == 2 || to->b == 4;
	case STRING: return 1;
	case FLAG: return to->a >= 0 && to->b >= 1 && to->b <= 16 && to->a + to->b <= 8192;
	case ITEM: return to->a >= 0 && to->a < MAX_ITEMS && to->b >= 0 && to->b < FIELDS;
	}
	return 0;
}

// The rest of the line: a number, or a STRING's text after one space
static unsigned char value(const char *p, const Holder &of, Held *v)
{
	unsigned char ok = 1;

	v->n = 0;
	v->s[0] = 0;
	if (of.kind == STRING)
	{
		if (*p == ' ')
			p++;
		snprintf(v->s, sizeof v->s, "%s", p);
		return strlen(p) < sizeof v->s;
	}
	v->n = number(p, &ok);
	return ok && !*p;
}

static StopPoint *pointOf(int id)
{
	for (int i = 0; i < pointCount; i++)
		if (points[i].id == id)
			return &points[i];
	return 0;
}

static const char *const BAD = "the line is not well formed";

// point ID at CLASS OFFSET | item SLOT | event N | call N | watch BP PLACE
static const char *newPoint(int id, const char *p)
{
	StopPoint t;
	char kind[8];
	unsigned char ok = word(p, kind, sizeof kind);

	if (pointOf(id))
		return "there is one of that number";
	if (pointCount == MAX_POINTS)
		return "there are too many";
	memset(&t, 0, sizeof t);
	t.id = id;
	if (!strcmp(kind, "watch"))
	{
		t.kind = WATCH;
		t.bp = (uint16)number(p, &ok);
		if (!ok || !place(p, &t.watch))
			return BAD;
		if (t.watch.kind == LOCAL || t.watch.kind == STRING)
		{
			if (!stopped)
				return "a variable can be watched only while its script is stopped";
			t.of = step.of;
			t.pid = step.pid;
		}
		else if (t.watch.kind == ITEM && !t.watch.a)
			return BAD;
		if (t.of && !read(t.watch, t.of, t.bp, &t.was))
			return "there is no such place";
		t.known = t.of != 0;		// else from the next instruction: there may be no game yet
	}
	else
	{
		t.kind = !strcmp(kind, "at") ? AT : !strcmp(kind, "item") ? ON_ITEM : !strcmp(kind, "event") ? ON_EVENT : ON_CALL;
		if (t.kind == ON_CALL && strcmp(kind, "call"))
			return BAD;
		t.a = (uint16)number(p, &ok);
		if (t.kind == AT)
			t.b = (uint16)number(p, &ok);
		if (!ok || t.kind == ON_EVENT && t.a > 31)
			return BAD;
	}
	points[pointCount++] = t;
	return 0;
}

// Another value in the stopped script or the game. BP is the call's, for its variables.
static const char *setValue(const char *p)
{
	unsigned char ok = 1;
	int bp = (int)number(p, &ok);
	Holder to;
	Held v, old;
	Routine *r = step.of;

	if (!stopped)
		return "no script is stopped";
	if (!ok || !place(p, &to))
		return BAD;
	if (!value(p, to, &v))
		return to.kind == STRING ? "the text is too long" : BAD;
	if (!read(to, r, bp, &old))
		return "there is no such place";
	switch (to.kind)
	{
	case LOCAL:
	{
		char *at = r->buffer + bp + to.a;

		if (to.b == 1 && (v.n < -128 || v.n > 255) || to.b == 2 && (v.n < -32768 || v.n > 65535) || v.n < -2147483647L - 1 || v.n > 4294967295L)
			return "the number does not fit";
		if (to.b == 1)
			*at = (char)v.n;
		else if (to.b == 2)
			*(int16 *)at = (int16)v.n;
		else
			*(int32 *)at = (int32)v.n;
		break;
	}
	case STRING:
	{
		uint16 *slot = (uint16 *)(r->buffer + bp + to.a);
		uint16 was = *slot, need = (uint16)(strlen(v.s) + 1), at;
		unsigned char room = 0;
		int i;

		// The line being run may have taken the text's handle, or its address, already: its text must stay.
		for (i = r->sp - r->buffer; was && i + 2 <= (int)sizeof r->buffer; i++)
			if (r->buffer + i != (char *)slot && *(uint16 *)(r->buffer + i) == was
				|| i + 4 <= (int)sizeof r->buffer && *(int32 *)(r->buffer + i) == (int32)port_far_long(Yamm::buffer + was))
				return "the script is using that text now; stop at the start of a line";
		// Yamm halts the game when it is full. Some is left for the script.
		for (at = Yamm::head->next; at != 1 && !room; at = ((YammBlock *)(Yamm::buffer + at))->next)
		{
			const YammBlock *b = (YammBlock *)(Yamm::buffer + at);
			room = (b->size & 0x8000) && (b->size & 0x7fff) >= need + 512;
		}
		if (!room)
			return "the game has no room for the text";
		uint16 pid = was ? ((YammBlock *)(Yamm::buffer + was) - 1)->pid : r->process->pid;
		*slot = Yamm::flimFlam(v.s);
		((YammBlock *)(Yamm::buffer + *slot) - 1)->pid = pid;
		Yamm::scram(was);
		break;
	}
	case FLAG:
		if (v.n < 0 || v.n >= 1L << to.b)
			return "the number does not fit";
		for (int i = 0; i < to.b; i++)
		{
			char &byte = GlobalFlag::bits[(to.a + i) >> 3];
			char bit = (char)(1 << ((to.a + i) & 7));
			byte = v.n >> i & 1 ? byte | bit : byte & ~bit;
		}
		break;
	case ITEM:
	{
		Item item(to.a ? to.a : port_script_item(r->process));

		if (ItemData::zArray[item.referent] >= 0xfb)
			return "there is no such item now";
		if (v.n < 0 || v.n > (to.b == QUALITY || to.b == FRAME && item.isNpc() ? 65535 : 255))
			return "the number does not fit";
		if (to.b == FRAME)
			item.setFrame((unsigned short)v.n);
		else if (to.b == QUALITY)
		{
			if (item.getFamily() == CONTAINER_FAMILY || item.isNpc())
				return "that is what it holds, not a quality";
			item.setQ((uint16)v.n);
		}
		else if (to.b == NPC)
			item.setNpcArray((short)v.n);
		else if (to.b == MAP && !item.isNpc())
			item.setMapArray((short)v.n);
		else
			return "that is not changed this way";
		break;
	}
	}
	// A change of the user's own is not what a watch waits for.
	for (int i = 0; i < pointCount; i++)
		if (points[i].kind == WATCH && (!points[i].of || points[i].of == r))
			read(points[i].watch, r, points[i].bp, &points[i].was);
	port_live_now();
	tell(r, "set");
	return 0;
}

extern "C" int debug_command(const char *line, char *why, int size)
{
	static const char *const KINDS[] = {"point", "when", "count", "log", "quiet", "arm", "unpoint", "set", "pause", "continue", "step"};
	static const char *const OPS[] = {"==", "!=", "<", "<=", ">", ">="};
	const char *p = line, *no = 0;
	char kind[12], how[8];
	unsigned char ok = 1;
	int i;

	*why = 0;
	word(p, kind, sizeof kind);
	for (i = 0; i < 11 && strcmp(kind, KINDS[i]); i++)
		;
	if (i == 11)
		return 0;
	if (rp_request)
		no = "a session being recorded or replayed is not stopped";
	else if (i <= 6)
	{
		int id = (int)number(p, &ok);
		StopPoint *of = pointOf(id);

		if (!ok)
			no = BAD;
		else if (i == 0)
			no = newPoint(id, p);
		else if (!of)
			;		// refused when it was made, or gone
		else if (i == 1)
		{
			Holder t;
			int op;

			ok = place(p, &t) && word(p, how, sizeof how);
			for (op = 0; op < 6 && strcmp(how, OPS[op]); op++)
				;
			if (!ok || op == 6 || !value(p, t, &of->than))
				no = BAD;
			else
			{
				of->when = t;
				of->op = (unsigned char)op;
			}
		}
		else if (i == 2)
			of->count = number(p, &ok);
		else if (i == 3)
		{
			if (of->logs == MAX_LOGS)
				no = "too many values";
			else if (place(p, &of->log[of->logs]))
				of->logs++;
			else
				no = BAD;
		}
		else if (i == 4)
			of->quiet = 1;
		else if (i == 5)
			of->armed = 1;
		else
			*of = points[--pointCount];
	}
	else if (i == 7)
		no = setValue(p);
	else if (i == 8)
		wantPause = !stopped;
	else if (i == 9)
	{
		stopped = wantPause = 0;
		step.how = GO;
	}
	else
	{
		word(p, how, sizeof how);
		long from = number(p, &ok), to = number(p, &ok);
		if (!ok || strcmp(how, "into") && strcmp(how, "over") && strcmp(how, "out"))
			no = BAD;
		else if (!stopped)
			no = "no script is stopped";
		else
		{
			Routine *r = step.of;
			uint16 offset;

			step.how = !strcmp(how, "into") ? INTO : !strcmp(how, "over") ? OVER : OUT;
			step.bp = r->bp;
			step.from = (uint16)from;
			step.to = (uint16)to;
			step.entering = 0;
			step.last = *r->ip;		// it runs as soon as this returns
			port_script_place(r->ip, &step.unit, &offset);
			stopped = 0;
		}
	}
	if (no)
		snprintf(why, size, "%s", no);
	return 1;
}
