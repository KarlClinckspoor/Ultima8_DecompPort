/* debug.cpp: stopping the game's scripts (debug.h, docs/LIVE-VIEW.md, "Stopping scripts").

   The interpreter (source/U8/INTER.C) asks here before each instruction, only when an editor started the game. To stop
   is to not come back from that: the game's thread waits, its clock stands still as under F11, and the window goes on
   being drawn. Nothing of the game is changed. */
#include <stdio.h>
#include <string.h>
#include "PORTCPP.H"
#include "KERNEL.H"
#include "UPROCESS.H"
#include "YAMM.H"
#include "live.h"
#include "drive.h"
#include "debug.h"
extern "C" {
#include "port.h"
#include "platform/plat.h"
#include "ui/settings.h"
}

extern "C" int16_t rp_request;

enum { LOCALS = 0x5a, CALL = 0x10, CALLFAR = 0x11, INTRINSIC = 0x0f, SPAWN = 0x57, SPAWNINLINE = 0x58, RETURN = 0x50 };
enum { GO, INTO, OVER, OUT };
enum { MAX_BREAKS = 256, LONG_RUN = 300000 };

unsigned char port_debug_on;

static struct { uint16 unit, offset; } breaks[MAX_BREAKS];
static int breakCount;
static unsigned char stopped, wantPause, atBreak;	// atBreak: at a routine's first instruction, which makes its frame: stop after it
static int leaving;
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

extern "C" void debug_start(void)
{
	port_debug_on = !rp_request;
}

extern "C" void debug_pass(void)
{
	ran = 0;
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
static void tell(Routine *r, const char *why)
{
	char text[2000];
	int n;
	char *ip = r->ip;
	uint16 bp = r->bp, unit, offset;

	n = snprintf(text, sizeof text, "stopped %s %d %d\nstack %u %d\n", why, r->process->pid, port_script_item(r->process),
		(unsigned)port_far_long(r->buffer), (int)(r->sp - r->buffer));
	while (n < (int)sizeof text - 40 && port_script_place(ip, &unit, &offset))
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
	text[n++] = '\n';
	const LivePart parts[] = {{text, (unsigned long long)n}, {r->buffer, sizeof r->buffer}, {Yamm::buffer, YAMM_SIZE}};
	live_parts('D', parts, 3);
}

static void nestedCommands(void)
{
	int was = drive_nested;

	drive_nested = 1;
	live_commands();
	drive_nested = was;
}

static void stop(Routine *r, const char *why)
{
	step.how = GO;
	wantPause = atBreak = 0;
	step.of = r;
	step.pid = r->process->pid;
	stopped = 1;
	port_live_now();
	tell(r, why);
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
		breakCount = 0;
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

void port_debug_step(Routine *r)
{
	uint16 unit = 0, offset = 0;
	int i;

	// A script that never lets go: the main loop does not come to read what the editor says.
	if (++ran >= LONG_RUN)
	{
		ran = 0;
		nestedCommands();
	}
	if (!breakCount && step.how == GO && !wantPause && !atBreak)
		return;
	if (!live_on())
	{
		breakCount = 0;
		step.how = GO;
		wantPause = atBreak = 0;
		return;
	}
	if (!port_script_place(r->ip, &unit, &offset))
		return;
	unsigned char hit = atBreak;
	for (i = 0; i < breakCount && !hit; i++)
		hit = breaks[i].unit == unit && breaks[i].offset == offset;
	unsigned char done = step.how != GO && stepped(r, unit, offset);
	if ((hit || wantPause) && *r->ip == LOCALS)
	{
		atBreak = hit;
		return;
	}
	if (hit)
		stop(r, "break");
	else if (done)
		stop(r, "step");
	else if (wantPause)
		stop(r, "pause");
}

extern "C" int debug_command(const char *line, char *why, int size)
{
	uint16 a, b;		// the game's sscanf stores a %u in 16 bits (u8compat.h)
	char kind[12], how[8];
	int i;

	*why = 0;
	if (sscanf(line, "%11s", kind) != 1 || strcmp(kind, "break") && strcmp(kind, "unbreak") && strcmp(kind, "pause") && strcmp(kind, "continue") && strcmp(kind, "step"))
		return 0;
	if (rp_request)
		snprintf(why, size, "a session being recorded or replayed is not stopped");
	else if (sscanf(line, "break %u %u", &a, &b) == 2)
	{
		for (i = 0; i < breakCount; i++)
			if (breaks[i].unit == a && breaks[i].offset == b)
				return 1;
		if (breakCount == MAX_BREAKS)
			snprintf(why, size, "there are %d already", MAX_BREAKS);
		else
		{
			breaks[breakCount].unit = a;
			breaks[breakCount++].offset = b;
		}
	}
	else if (sscanf(line, "unbreak %u %u", &a, &b) == 2)
	{
		for (i = 0; i < breakCount; i++)
			if (breaks[i].unit == a && breaks[i].offset == b)
				breaks[i] = breaks[--breakCount];
	}
	else if (!strcmp(line, "pause"))
		wantPause = !stopped;
	else if (!strcmp(line, "continue"))
	{
		stopped = wantPause = 0;
		step.how = GO;
	}
	else if (sscanf(line, "step %7s %u %u", how, &a, &b) == 3 && (!strcmp(how, "into") || !strcmp(how, "over") || !strcmp(how, "out")))
	{
		if (!stopped)
			snprintf(why, size, "no script is stopped");
		else
		{
			Routine *r = step.of;
			uint16 offset;

			step.how = !strcmp(how, "into") ? INTO : !strcmp(how, "over") ? OVER : OUT;
			step.bp = r->bp;
			step.from = a;
			step.to = b;
			step.entering = 0;
			step.last = *r->ip;		// it runs as soon as this returns
			port_script_place(r->ip, &step.unit, &offset);
			stopped = 0;
		}
	}
	else
		snprintf(why, size, "the line is not well formed");
	return 1;
}
