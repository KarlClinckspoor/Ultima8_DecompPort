// flags: -P -2 -O -Ob -Oe -Og -Oi -Ol -Om -Ov -Z -G -k- -d -r- -zCKERNEL_TEXT
// name: REPLAY.C
// replay: only

// The replay build's recorder (build.py --replay; never part of the retail link).
//
// It plays a recording the portable port made (SESSION.U8R in the current directory) back into
// the DOS program: every rp_* function of ultima8-portable/docs/EQUIVALENCE.md section 3.5 is
// here, and each serves what the port's platform layer would have served at that call, from the
// same stream and by the same model (section 1.4; events.c, record.c, audio.c, files.c and
// u8port.cpp are the definition, and each function below names the one it copies).
//
// When the replay ends (the recording's END or the end of the file, a divergence, a safety
// stop) RPCALLS.OUT gets the call counts and the reason, and the program leaves through the
// game's Exit(): 0 when the recording ended in step, 2 on a divergence, 3 on a safety stop,
// 1 when the recording cannot be read. While it runs, RPCALLS.OUT is rewritten every ten game
// seconds and every 2^20 pumps with "end running", so a run killed from outside still says how
// far it got.
//
// Environment (diagnostics only): RPLENIENT=1 makes a pump skip VALUE and CHECK operations it
// finds pending instead of diverging (for builds where the value hooks are not in yet);
// RPMAXPUMPS=n stops after n pumps.
//
// Integers: Borland C++ 3.1 has 16-bit ints and no 64-bit type. The port keeps its clocks in
// 64-bit microseconds, which overflow 32 bits after 71 minutes; this file keeps the game clock
// in milliseconds (the quantum is a whole number of them) and the PIT's next time as
// milliseconds plus microseconds, and each formula says why it equals the port's. The clock
// itself holds 2^32 ms, 49 days.
//
// Segments: see the note above the reader's buffers; nothing here may add one.
//
// Host build: the pure parts (the stream reader, the operation parser, the key words, the
// clock, PIT and sound card models, the pump itself) compile with a host C++ compiler too, for
// tools/dos/rptest.cpp, which compares them with the port's own events.c and audio.c. The
// DOS-only parts (file I/O, the directory listings, Exit) are under __BORLANDC__; on the host
// the test supplies rp_host_read, rp_host_report and rp_host_exit.
//
// STATE.OUT (W5): checkpoint() hands each checkpoint to RPDUMP.C (DOS only).
//
// Left for later packages, marked where they sit:
// W3's: the PIT handler is RPKERNEL.C's rp_pit_tick (the port's Kernel::pitTick), given by
// KERNEL.C's RP_PIT_SET sites; the mouse handler is RPASM.ASM's rp_mouse_hook, which enters
// NEWHOOK.ASM's hook with the driver's registers; RPASM.ASM's DAC_* call rp_pcm_*.

#ifdef __BORLANDC__
#include <dos.h>
#include <dir.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "CEXIT.H"
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif
#include "REPLAY.H"
#ifdef __BORLANDC__
#include "RPDUMP.H"
#endif

// RPHOOK.H (W1's) turns these library names into the rp_ ones for the whole program; here
// they must stay the library's.
#undef kbhit
#undef getch
#undef gets
#undef delay
#undef randomize
#undef findfirst
#undef findnext
#undef _dos_findfirst
#undef _dos_findnext

#ifdef __BORLANDC__
typedef unsigned char rp_u8;
typedef unsigned int rp_u16;
typedef int rp_s16;
typedef unsigned long rp_u32;
typedef long rp_s32;
#else
#include <stdint.h>
typedef uint8_t rp_u8;
typedef uint16_t rp_u16;
typedef int16_t rp_s16;
typedef uint32_t rp_u32;
typedef int32_t rp_s32;
RP_C int rp_host_read(unsigned char *buffer, unsigned size);   /* bytes read; 0 at the end; -1: no file */
RP_C void rp_host_report(const char *text);                      /* RPCALLS.OUT's contents */
RP_C void rp_host_exit(int code);                                /* does not return */
#endif

// ------------------------------------------------------------------ constants (record.c, events.c)

enum { OP_PUMP = 1, OP_EVENTS, OP_VALUE, OP_CHECK, OP_END, OP_EOF };
enum { EVENT_KEY, EVENT_MOVE, EVENT_BUTTON, EVENT_FOCUS_LOST };

#define MAX_EVENTS 256          // record.c: operation.events
#define KEY_BUFFER_SIZE 64
#define MAX_CATCH_UP_PERIODS 8
#define MOUSE_WIDTH 640
#define MOUSE_HEIGHT 200
#define CHECK_MS 1000UL         // events.c CHECK_US, 1 000 000 us
#define PCM_BUFFER_SIZE 65536UL // audio.c
#define DMA_HALF 128            // sbdac.cpp
#define BLOCKS_AHEAD 4

// plat.h PLAT_MOUSE_*: the int 33h event mask bits.
#define MOUSE_MOVED 0x01
#define MOUSE_LEFT_DOWN 0x02
#define MOUSE_LEFT_UP 0x04
#define MOUSE_RIGHT_DOWN 0x08
#define MOUSE_RIGHT_UP 0x10

// libmatoya's (matoya.h) MTY_Mod and the MTY_Key codes events.c names.
#define MOD_LSHIFT 0x001
#define MOD_RSHIFT 0x002
#define MOD_SHIFT 0x003
#define MOD_CTRL 0x00C
#define MOD_ALT 0x030
#define MOD_CAPS 0x100
#define MOD_NUM 0x200
#define KEY_NP_ENTER 0x11C
#define KEY_NP_DIVIDE 0x135
#define KEY_HOME 0x147
#define KEY_UP 0x148
#define KEY_PAGE_UP 0x149
#define KEY_LEFT 0x14B
#define KEY_RIGHT 0x14D
#define KEY_END 0x14F
#define KEY_DOWN 0x150
#define KEY_PAGE_DOWN 0x151
#define KEY_INSERT 0x152
#define KEY_DELETE 0x153
#define KEY_NP_EQUAL 0x059

// Exit codes.
#define END_IN_STEP 0
#define END_SETUP 1
#define END_DIVERGED 2
#define END_SAFETY 3

// "end running" is written every ten game seconds, and every 2^20 pumps.
#define SNAPSHOT_MS 10000UL
#define SNAPSHOT_PUMPS 0xFFFFFUL

typedef void (far *rp_pit_fn)(void);
// The mouse handler as rp_pump calls it: a C far function taking the int 33h event mask (AX),
// the buttons (BX), x (CX) and y (DX), like the port's plat_mouse_fn. The game gives
// RPASM.ASM's rp_mouse_hook, which loads AX, BX, CX, DX from these and calls NEWHOOK.ASM's hook
// as the driver did.
typedef void (far *rp_mouse_fn)(unsigned events, unsigned buttons, int x, int y);

struct rp_event
{
	rp_u8 kind;
	rp_u8 pressed;
	rp_u16 a;       // KEY: key; MOVE: x (the 16-bit value as unsigned); BUTTON: number
	rp_u16 b;       // KEY: modifiers; MOVE: y
};

struct rp_operation
{
	int op;
	rp_u32 idle;
	rp_u32 a, b;    // PUMP/EVENTS: step, count; VALUE: tag, value; CHECK: ms; END: exit code
	struct rp_event *events;   // MAX_EVENTS of them
};

// ------------------------------------------------------------------ state

static int started;
static int ending;
static int pumping;
static int lenient;              // RPLENIENT
static rp_u32 maxPumps;          // RPMAXPUMPS (0: none)

// The reader.
#define READ_SIZE 4096
static unsigned char *readBuffer;
static unsigned readLength, readAt;
static int readEnd;
static rp_u32 fileAt;            // bytes of the recording taken so far

// Segments: the bound extender (lib/RUN286B.EXE) refuses an image with more segments than the
// retail one's 149 ("Fatal error 286.2250: Load program failed -- Bad .EXE file"). So this module
// adds none: its code goes into KERNEL_TEXT (-zCKERNEL_TEXT in the flags line; KERNEL_TEXT is a
// physical segment of its own, with room), its few small variables into DGROUP, and its buffers
// are allocated (ensure). A far array here would be a segment of its own.
static struct rp_operation next;
static struct rp_event *taken;
static int damaged;

// The header.
static rp_u32 quantumMs = 1;
static int rpLevel;
static char music = '-';
static int argsSeen, argsDiffer;

// The clock: events.c's game_us is gameMs * 1000 (every step is a whole number of ms), and
// clock_start_us is 0 (events_reset, which would move it, is never called in the port).
static rp_u32 gameMs;
static rp_u32 nextCheckMs = CHECK_MS;
static rp_u32 nextSnapshotMs = SNAPSHOT_MS;

// Counts (RPCALLS.OUT, and STATE.OUT's CALL section).
static rp_u32 pumps;
static rp_u32 eventsTaken;
static rp_u32 values[6];
static rp_u32 checkpoints;
static rp_u32 periodicChecks;
static rp_u32 skipped;
static rp_u32 nested;
static int pumpCounted;           // pumpRead is handling a pump it has counted (record.c pump_in_progress)
static rp_u32 dumpIndex;         // STATE.OUT's index: every checkpoint written
static int finalDone;            // the final checkpoint is written; nothing follows it
static int inGameExit;           // atExit is running: the program is already leaving
static const char far *dumpFailure;   // why STATE.OUT could not be written (rp_dump_failed)

// Keys and mouse (events.c).
static rp_u16 keyBuffer[KEY_BUFFER_SIZE];
static rp_u16 keyHead, keyCount;
static rp_s16 pendingScan = -1;
static rp_u16 modifiers;
static rp_s16 mouseX, mouseY;
static rp_u16 mouseButtons;
static rp_mouse_fn mouseHandler;
static rp_s16 boundLeft = 0, boundTop = 0, boundRight = MOUSE_WIDTH - 1, boundBottom = MOUSE_HEIGHT - 1;

// The PIT (events.c run_pit): pit_next_us = pitNextMs * 1000 + pitNextUs, 0 <= pitNextUs < 1000.
static int pitOn;                // plat_pit_set's fn != NULL
static rp_pit_fn pitHandler;
static rp_u32 pitPeriodUs;
static rp_u32 pitNextMs;
static rp_u16 pitNextUs;

// The sound card (audio.c game_pcm_*): game_pcm_last_us = pcmLastMs * 1000.
static rp_u32 pcmRate;
static rp_u32 pcmCount;
static rp_u32 pcmLastMs;
static rp_u32 pcmPart;           // < 1 000 000

static char reason[200];

#ifndef __BORLANDC__
// The host test's: everything as at the program's start, for another session.
static void resetState(void)
{
	int i;

	started = ending = pumping = lenient = 0;
	maxPumps = 0;
	readLength = readAt = 0;
	readEnd = 0;
	fileAt = 0;
	next.op = OP_EOF;
	next.idle = next.a = next.b = 0;
	damaged = 0;
	quantumMs = 1;
	rpLevel = 0;
	music = '-';
	argsSeen = argsDiffer = 0;
	gameMs = 0;
	nextCheckMs = CHECK_MS;
	nextSnapshotMs = SNAPSHOT_MS;
	pumps = eventsTaken = checkpoints = periodicChecks = skipped = nested = 0;
	pumpCounted = finalDone = inGameExit = 0;
	dumpFailure = 0;
	dumpIndex = 0;
	for (i = 0; i < 6; i++)
		values[i] = 0;
	keyHead = keyCount = 0;
	pendingScan = -1;
	modifiers = 0;
	mouseX = mouseY = 0;
	mouseButtons = 0;
	mouseHandler = 0;
	boundLeft = 0;
	boundTop = 0;
	boundRight = MOUSE_WIDTH - 1;
	boundBottom = MOUSE_HEIGHT - 1;
	pitOn = 0;
	pitHandler = 0;
	pitPeriodUs = 0;
	pitNextMs = 0;
	pitNextUs = 0;
	pcmRate = pcmCount = pcmLastMs = pcmPart = 0;
}
#endif

static void ensure(void);
static void endReplay(int code, const char far *why);
static void checkpoint(int kind);

// ------------------------------------------------------------------ I/O

#ifdef __BORLANDC__

// Plain DOS handle calls: never the game's file classes, never a hooked name.
static int sessionFile = -1;

static int ioOpen(void)
{
	int h;

	if (_dos_open("SESSION.U8R", O_RDONLY, &h) != 0)
		return 0;
	sessionFile = h;
	return 1;
}

static unsigned ioRead(unsigned char far *buffer, unsigned size)
{
	unsigned got = 0;

	if (sessionFile < 0 || _dos_read(sessionFile, buffer, size, &got) != 0)
		return 0;
	return got;
}

static void ioReport(const char far *text)
{
	int h;
	unsigned wrote;

	if (_dos_creat("RPCALLS.OUT", _A_NORMAL, &h) != 0)
		return;
	_dos_write(h, (void far *) text, (unsigned) strlen(text), &wrote);
	_dos_close(h);
}

// The game's way out (MISC\CEXIT.C): it gives back the vectors and the video mode first. A
// bare exit() from inside the kernel loop leaves them taken, and the extender faults.
static void ioExit(int code)
{
	if (sessionFile >= 0)
		_dos_close(sessionFile);
	sessionFile = -1;
	Exit(code);
}

static void readEnvironment(void)
{
	const char *s = getenv("RPLENIENT");

	lenient = s != 0 && *s != 0 && *s != '0';
	s = getenv("RPMAXPUMPS");
	maxPumps = s != 0 ? strtoul(s, 0, 10) : 0;
}

#else

static int ioOpen(void)
{
	return rp_host_read(0, 0) >= 0;
}

static unsigned ioRead(unsigned char *buffer, unsigned size)
{
	int n = rp_host_read(buffer, size);

	return n > 0 ? (unsigned) n : 0;
}

static void ioReport(const char *text)
{
	rp_host_report(text);
}

static void ioExit(int code)
{
	rp_host_exit(code);
}

static void readEnvironment(void)
{
}

#endif

// ------------------------------------------------------------------ the stream (record.c)

// The next byte, or -1 at the end of the file.
static int getByte(void)
{
	if (readAt == readLength)
	{
		if (readEnd)
			return -1;
		readLength = ioRead(readBuffer, READ_SIZE);
		readAt = 0;
		if (readLength == 0)
		{
			readEnd = 1;
			return -1;
		}
	}
	fileAt++;
	return readBuffer[readAt++];
}

// record.c get_number, then get32's truncation: an unsigned LEB128 number of at most ten bytes
// (shift < 64), of which the low 32 bits are kept. The bits from shift 32 up are the ones the
// port's (uint32_t) cast drops, so ignoring them gives the same value.
static rp_u32 get32(int *ok)
{
	rp_u32 v = 0;
	int shift = 0;
	int b;

	while (shift < 64 && (b = getByte()) >= 0)
	{
		if (shift < 32)
			v |= (rp_u32) (b & 0x7F) << shift;
		if (!(b & 0x80))
			return v;
		shift += 7;
	}
	*ok = 0;
	return v;
}

// record.c load_next.
static void loadNext(void)
{
	int ok = 1;
	int b;
	rp_u32 i, v;

	next.op = OP_EOF;
	next.idle = next.a = next.b = 0;
	b = getByte();
	if (b < 0)
		return;
	next.op = b;
	next.idle = get32(&ok);
	switch (next.op)
	{
	case OP_PUMP:
		next.a = get32(&ok);
		break;
	case OP_EVENTS:
		next.a = get32(&ok);
		next.b = get32(&ok);
		if (next.b > MAX_EVENTS)
			ok = 0;
		for (i = 0; ok && i < next.b; i++)
		{
			struct rp_event *e = &next.events[(unsigned) i];

			b = getByte();
			if (b < 0)
				b = 0xFF;
			e->kind = (rp_u8) (b & 0x7F);
			e->pressed = (b & 0x80) != 0;
			e->a = e->b = 0;
			switch (e->kind)
			{
			case EVENT_KEY:
			case EVENT_MOVE:
				e->a = (rp_u16) get32(&ok);
				e->b = (rp_u16) get32(&ok);
				break;
			case EVENT_BUTTON:
				e->a = (rp_u16) get32(&ok);
				break;
			case EVENT_FOCUS_LOST:
				break;
			default:
				ok = 0;
			}
		}
		break;
	case OP_VALUE:
		next.a = get32(&ok);
		next.b = get32(&ok);
		break;
	case OP_CHECK:
		next.a = get32(&ok);
		// The digest: the DOS build does not compare it (rule 3).
		for (i = 0; i < 8; i++)
			if (getByte() < 0)
				ok = 0;
		break;
	case OP_END:
		v = get32(&ok);
		// Zigzag: (v >> 1) ^ -(v & 1).
		next.a = (v >> 1) ^ (~(v & 1) + 1);
		break;
	default:
		ok = 0;
	}
	if (!ok)
	{
		// As record.c: the replay ends there.
		damaged = 1;
		readEnd = 1;
		readAt = readLength;
		next.op = OP_EOF;
		next.idle = 0;
	}
}

static const char *opName(int op)
{
	switch (op)
	{
	case OP_PUMP: case OP_EVENTS: return "an input step";
	case OP_VALUE: return "a value read";
	case OP_CHECK: return "a checkpoint";
	case OP_END: return "the end";
	default: return "the end of the file";
	}
}

// ------------------------------------------------------------------ the header

// One header line into line (at most size - 1 characters kept), without its CR LF; 0 at the end
// of the file before a line feed.
static int readLine(char *line, int size)
{
	int n = 0;
	int c;

	for (;;)
	{
		c = getByte();
		if (c < 0)
			return 0;
		if (c == '\n')
			break;
		if (n < size - 1)
			line[n++] = (char) c;
	}
	if (n > 0 && line[n - 1] == '\r')
		n--;
	line[n] = 0;
	return 1;
}

#ifdef __BORLANDC__
static int sameText(const char *a, const char *b)
{
	for (; *a && *b; a++, b++)
	{
		char x = *a >= 'a' && *a <= 'z' ? (char) (*a - 32) : *a;
		char y = *b >= 'a' && *b <= 'z' ? (char) (*b - 32) : *b;

		if (x != y)
			return 0;
	}
	return *a == *b;
}
#endif

// The recording's game arguments against the program's own (the runner passes them).
static void noteArg(const char *arg)
{
	argsSeen++;
#ifdef __BORLANDC__
	if (argsSeen >= _argc || !sameText(arg, _argv[argsSeen]))
		argsDiffer = 1;
#else
	(void) arg;
#endif
}

// record.c begin_replay's header loop; then the first operation.
static void readHeader(void)
{
	char line[128];

	if (!readLine(line, sizeof line) || strcmp(line, "U8REC 1") != 0)
		endReplay(END_SETUP, "setup: SESSION.U8R is not a recording (no U8REC 1 line)");
	for (;;)
	{
		if (!readLine(line, sizeof line))
			endReplay(END_SETUP, "setup: SESSION.U8R has no complete header");
		if (strcmp(line, "end") == 0)
			break;
		if (strncmp(line, "music=", 6) == 0)
			music = line[6] == 'r' || line[6] == 'a' ? line[6] : '-';
		else if (strncmp(line, "quantum=", 8) == 0)
		{
			rp_u32 q = strtoul(line + 8, 0, 10);

			if (q == 0 || q % 1000 != 0)
				endReplay(END_SETUP, "setup: the recording's quantum is not a whole number of milliseconds");
			quantumMs = q / 1000;
		}
		else if (strncmp(line, "rp=", 3) == 0)
			rpLevel = atoi(line + 3);
		else if (strncmp(line, "arg=", 4) == 0)
			noteArg(line + 4);
	}
#ifdef __BORLANDC__
	if (argsSeen != _argc - 1)
		argsDiffer = 1;
#endif
	loadNext();
}

// ------------------------------------------------------------------ RPCALLS.OUT and the end

static char reportText[640];

static void writeReport(const char far *endLine)
{
	sprintf(reportText,
		"pumps %lu\nevents %lu\nvalue1 %lu\nvalue2 %lu\nvalue3 %lu\nvalue4 %lu\nvalue5 %lu\n"
		"checkpoints %lu\nend %s\nms %lu\n"
		"offset %lu\nskipped %lu\nnested %lu\nmusic %c\nrp %d\nargs %s\n",
		(unsigned long) pumps, (unsigned long) eventsTaken, (unsigned long) values[1],
		(unsigned long) values[2], (unsigned long) values[3], (unsigned long) values[4],
		(unsigned long) values[5], (unsigned long) checkpoints, endLine, (unsigned long) gameMs,
		(unsigned long) fileAt, (unsigned long) skipped, (unsigned long) nested, music, rpLevel,
		argsDiffer ? "differ" : "match");
	ioReport(reportText);
}

static void endReplay(int code, const char far *why)
{
	if (ending)
		return;
	// The final checkpoint, whatever stopped the replay (record.c stop_replay); the kernel is
	// still there.
	checkpoint(3);
	ending = 1;
	writeReport(why);
	ioExit(code);
}

static void diverged(const char far *what)
{
	endReplay(END_DIVERGED, what);
}

// record.c finished(): END or the end of the file at a pump. The final checkpoint first.
static void finished(void)
{
	checkpoint(3);
	if (next.op == OP_END)
	{
		sprintf(reason, "finished: the recording's end (exit code %ld)", (long) (rp_s32) next.a);
		endReplay(END_IN_STEP, reason);
	}
	else
		endReplay(END_IN_STEP, damaged ? "finished: the recording is damaged here" :
			"finished: the end of the file, without an end operation");
}

#ifdef __BORLANDC__
// The game ended by itself (its own exit()): record.c record_finish, without the exit code.
static void atExit(void)
{
	if (ending)
		return;
	// The final checkpoint after a game exit (record.c record_game_exit): Exit() has run the
	// game's exit systems, so the kernel is freed (PROC and UCOD have length 0); the static
	// objects' destructors have not run yet (Borland's exit() calls the atexit functions first).
	// The exit systems have restored text mode, so this final has no screen (contract 1.5).
	inGameExit = 1;
	rp_dump_game_exited();
	checkpoint(3);
	ending = 1;
	if (dumpFailure != 0)
	{
		writeReport(dumpFailure);
		return;
	}
	if (next.idle == 0 && next.op == OP_END)
		sprintf(reason, "game exit where the recording ends (recorded exit code %ld)", (long) (rp_s32) next.a);
	else
		sprintf(reason, "game exit where the recording has %s", next.idle > 0 ? "an input step" : opName(next.op));
	writeReport(reason);
}
#endif

static void ensure(void)
{
	if (started)
		return;
	started = 1;
	readEnvironment();
	readBuffer = (unsigned char *) malloc(READ_SIZE);
	next.events = (struct rp_event *) malloc(MAX_EVENTS * sizeof *next.events);
	taken = (struct rp_event *) malloc(MAX_EVENTS * sizeof *taken);
	if (readBuffer == 0 || next.events == 0 || taken == 0)
		endReplay(END_SETUP, "setup: no memory for the recorder's buffers");
	if (!ioOpen())
		endReplay(END_SETUP, "setup: no SESSION.U8R in the current directory");
#ifdef __BORLANDC__
	atexit(atExit);
#endif
	readHeader();
	writeReport("running");
}

// ------------------------------------------------------------------ clock

// plat_milliseconds: (game_us - start) / 1000 = gameMs.
RP_C unsigned long rp_milliseconds(void)
{
	return gameMs;
}

// plat_ticks: (game_us - start) * 60 / 1000000 = floor(gameMs * 60000 / 1000000)
// = floor(gameMs * 3 / 50). With gameMs = 50q + r: 3q + floor(3r / 50), which cannot overflow.
RP_C unsigned long rp_ticks(void)
{
	return (gameMs / 50) * 3 + (gameMs % 50) * 3 / 50;
}

// ------------------------------------------------------------------ keys (events.c)

// US layout by scan code 0x00-0x39; 0 where the key gives no character.
static const char plainChars[] =
	"\0\033" "1234567890-=\b\t"
	"qwertyuiop[]\r\0"
	"asdfghjkl;'`\0\\"
	"zxcvbnm,./\0*\0 ";
static const char shiftedChars[] =
	"\0\033" "!@#$%^&*()_+\b\t"
	"QWERTYUIOP{}\r\0"
	"ASDFGHJKL:\"~\0|"
	"ZXCVBNM<>?\0*\0 ";
// Keypad scan codes 0x47-0x53 with Num Lock on.
static const char keypadChars[] = "789-456+1230.";

static rp_u16 keyWord(rp_u8 scan, rp_u8 ascii)
{
	return (rp_u16) ((rp_u16) scan << 8 | ascii);
}

// Ctrl with Home, arrows, PgUp and the rest; 0 where BIOS gave nothing.
static rp_u8 ctrlNavigation(rp_u8 scan)
{
	switch (scan)
	{
	case 0x47: return 0x77;
	case 0x48: return 0x8D;
	case 0x49: return 0x84;
	case 0x4B: return 0x73;
	case 0x4D: return 0x74;
	case 0x4F: return 0x75;
	case 0x50: return 0x91;
	case 0x51: return 0x76;
	case 0x52: return 0x92;
	case 0x53: return 0x93;
	default: return 0;
	}
}

static rp_u16 navigationWord(rp_u8 scan, int ctrl, int alt)
{
	if (alt)
		return keyWord((rp_u8) (scan + 0x50), 0);
	if (ctrl)
		return keyWord(ctrlNavigation(scan), 0);
	return keyWord(scan, 0);
}

static rp_u16 mainBlockWord(rp_u8 scan, int shift, int ctrl, int alt, int caps)
{
	char c = plainChars[scan];
	int letter = c >= 'a' && c <= 'z';

	if (alt)
	{
		if (letter)
			return keyWord(scan, 0);
		// Alt-1 .. Alt-= are 0x78 .. 0x83.
		if (scan >= 0x02 && scan <= 0x0D)
			return keyWord((rp_u8) (scan + 0x76), 0);
		return c == ' ' ? keyWord(scan, ' ') : 0;
	}
	if (ctrl)
	{
		if (letter)
			return keyWord(scan, (rp_u8) (c - 'a' + 1));
		switch (c)
		{
		case '\033': return keyWord(scan, 27);
		case '[': return keyWord(scan, 0x1B);
		case '\\': return keyWord(scan, 0x1C);
		case ']': return keyWord(scan, 0x1D);
		case '6': return keyWord(scan, 0x1E);
		case '-': return keyWord(scan, 0x1F);
		case '2': return keyWord(0x03, 0);
		case '\r': return keyWord(scan, '\n');
		case '\b': return keyWord(scan, 0x7F);
		case ' ': return keyWord(scan, ' ');
		default: return 0;
		}
	}
	if (c == '\t' && shift)
		return keyWord(scan, 0);
	if (letter && caps)
		shift = !shift;
	return keyWord(scan, (rp_u8) (shift ? shiftedChars[scan] : c));
}

static rp_u16 functionKeyWord(rp_u8 n, int shift, int ctrl, int alt)
{
	if (n < 10)
	{
		if (alt)
			return keyWord((rp_u8) (0x68 + n), 0);
		if (ctrl)
			return keyWord((rp_u8) (0x5E + n), 0);
		if (shift)
			return keyWord((rp_u8) (0x54 + n), 0);
		return keyWord((rp_u8) (0x3B + n), 0);
	}
	// F11 and F12.
	n -= 10;
	if (alt)
		return keyWord((rp_u8) (0x8B + n), 0);
	if (ctrl)
		return keyWord((rp_u8) (0x89 + n), 0);
	if (shift)
		return keyWord((rp_u8) (0x87 + n), 0);
	return keyWord((rp_u8) (0x85 + n), 0);
}

// events.c keys_bios_word, with the num-lock rule of every system but the Mac.
static rp_u16 keysBiosWord(rp_u16 key, rp_u16 mod)
{
	rp_u8 scan = (rp_u8) (key & 0xFF);
	int extended = (key & 0x100) != 0;
	int shift = (mod & MOD_SHIFT) != 0;
	int ctrl = (mod & MOD_CTRL) != 0;
	int alt = (mod & MOD_ALT) != 0;
	int caps = (mod & MOD_CAPS) != 0;
	int num = (mod & MOD_NUM) != 0;

	if (extended)
	{
		switch (key)
		{
		case KEY_NP_ENTER: return keyWord(0x1C, ctrl ? '\n' : '\r');
		case KEY_NP_DIVIDE: return alt ? 0 : keyWord(0x35, '/');
		case KEY_HOME: case KEY_UP: case KEY_PAGE_UP:
		case KEY_LEFT: case KEY_RIGHT:
		case KEY_END: case KEY_DOWN: case KEY_PAGE_DOWN:
		case KEY_INSERT: case KEY_DELETE:
			return navigationWord(scan, ctrl, alt);
		default: return 0;
		}
	}
	if (scan >= 0x3B && scan <= 0x44)
		return functionKeyWord((rp_u8) (scan - 0x3B), shift, ctrl, alt);
	if (scan == 0x57 || scan == 0x58)
		return functionKeyWord((rp_u8) (scan - 0x57 + 10), shift, ctrl, alt);
	if (scan >= 0x47 && scan <= 0x53)
	{
		char c = keypadChars[scan - 0x47];

		if (c == '-' || c == '+')
			return alt ? 0 : keyWord(scan, (rp_u8) c);
		// Shift flips the keypad between digits and movement, as Num Lock does.
		if (num != shift && !ctrl && !alt)
			return keyWord(scan, (rp_u8) c);
		return scan == 0x4C ? 0 : navigationWord(scan, ctrl, alt);
	}
	if (key == KEY_NP_EQUAL)
		return keyWord(0x0D, '=');
	if (scan < sizeof plainChars - 1 && plainChars[scan] != 0)
		return mainBlockWord(scan, shift, ctrl, alt, caps);
	return 0;
}

// events.c bios_modifiers.
static rp_u16 biosModifiers(rp_u16 mod)
{
	rp_u16 flags = 0;

	if (mod & MOD_RSHIFT)
		flags |= 1;
	if (mod & MOD_LSHIFT)
		flags |= 2;
	if (mod & MOD_CTRL)
		flags |= 4;
	if (mod & MOD_ALT)
		flags |= 8;
	return flags;
}

// ------------------------------------------------------------------ mouse (events.c)

static rp_s16 clamp16(rp_s32 v, rp_s32 low, rp_s32 high)
{
	return (rp_s16) (v < low ? low : v > high ? high : v);
}

static void deliverMouse(rp_u16 events)
{
	// rp_mouse_hook (see rp_mouse_fn).
	if (mouseHandler != 0)
		mouseHandler(events, mouseButtons, mouseX, mouseY);
}

// ------------------------------------------------------------------ the PIT (events.c run_pit)

static void addPeriod(rp_u32 *ms, rp_u16 *us, rp_u32 periodUs)
{
	rp_u32 u = *us + periodUs % 1000;

	*ms += periodUs / 1000 + u / 1000;
	*us = (rp_u16) (u % 1000);
}

// events.c run_pit, with now = gameMs * 1000 and pit_next_us = pitNextMs * 1000 + pitNextUs:
//
//   if (now - next > period * 8) next = now - period * 8;
//     now - next > 8P  <=>  now > next + 8P = L (as Lms * 1000 + Lus, Lus < 1000)
//                      <=>  gameMs * 1000 > Lms * 1000 + Lus  <=>  gameMs > Lms
//     (gameMs == Lms would need 0 > Lus). Then now - 8P > 0, since now > next + 8P >= 8P.
//   while (now >= next && fn && n++ < 8) { next += period; fn(); }
//     now >= next  <=>  gameMs > pitNextMs, or gameMs == pitNextMs and pitNextUs == 0.
//
// The period is read again on each turn, as the port reads pit_period_us, since a handler may
// set the timer.
static void runPit(void)
{
	int n = 0;

	if (!pitOn || pitPeriodUs == 0)
		return;
	{
		rp_u32 eightMs = pitPeriodUs / 1000 * 8;
		rp_u32 eightUs = pitPeriodUs % 1000 * 8;
		rp_u32 limMs, limUs;

		eightMs += eightUs / 1000;
		eightUs %= 1000;
		limMs = pitNextMs + eightMs;
		limUs = pitNextUs + eightUs;
		if (limUs >= 1000)
			limMs++;
		if (gameMs > limMs)
		{
			if (eightUs == 0)
			{
				pitNextMs = gameMs - eightMs;
				pitNextUs = 0;
			}
			else
			{
				pitNextMs = gameMs - eightMs - 1;
				pitNextUs = (rp_u16) (1000 - eightUs);
			}
		}
	}
	while ((gameMs > pitNextMs || (gameMs == pitNextMs && pitNextUs == 0)) && pitOn
		&& n++ < MAX_CATCH_UP_PERIODS)
	{
		addPeriod(&pitNextMs, &pitNextUs, pitPeriodUs);
		// The handler given to rp_pit_set_handler (plat_pit_set's fn): rp_pit_tick.
		if (pitHandler != 0)
			pitHandler();
	}
}

// events.c plat_pit_set(on ? fn : NULL, period_us).
RP_C void rp_pit_set(int on, unsigned long period_us)
{
	int wasRunning;

	ensure();
	wasRunning = pitOn && pitPeriodUs != 0;
	pitOn = period_us ? (on != 0) : 0;
	pitPeriodUs = on ? (rp_u32) period_us : 0;
	if (!wasRunning)
	{
		// pit_next_us = plat_microseconds() + period_us
		pitNextMs = gameMs;
		pitNextUs = 0;
		addPeriod(&pitNextMs, &pitNextUs, (rp_u32) period_us);
	}
}

RP_C void rp_pit_set_handler(void far *handler)
{
	pitHandler = (rp_pit_fn) handler;
}

// ------------------------------------------------------------------ the sound card (audio.c)

// audio.c game_pcm_drain, with now and game_pcm_last_us whole milliseconds (d is their
// difference in ms, r the rate):
//
//   units = d * 1000 * r + part; played = units / 1000000; part = units % 1000000
//
// d * r * 1000 overflows 32 bits; with x = d * r = 1000 * (x / 1000) + x % 1000,
//   units = 1000000 * (x / 1000) + y,  y = 1000 * (x % 1000) + part < 2000000,
// so played = x / 1000 + y / 1000000 and part = y % 1000000. When x >= count * 1000, played
// >= x / 1000 >= count and the queue is empty (count 0, part 0) whatever the rest; testing for
// that first, as d >= ceil(count * 1000 / r), keeps x below count * 1000 + r <= 65536 * 1000 +
// 65535 otherwise, so x fits.
static void pcmDrain(void)
{
	rp_u32 now = gameMs;

	if (pcmRate > 0 && pcmCount > 0 && now > pcmLastMs)
	{
		rp_u32 d = now - pcmLastMs;

		if (d >= (pcmCount * 1000 + pcmRate - 1) / pcmRate)
		{
			pcmCount = 0;
			pcmPart = 0;
		}
		else
		{
			rp_u32 x = d * pcmRate;
			rp_u32 y = x % 1000 * 1000 + pcmPart;
			rp_u32 played = x / 1000 + y / 1000000UL;

			pcmPart = y % 1000000UL;
			pcmCount = played >= pcmCount ? 0 : pcmCount - played;
			if (pcmCount == 0)
				pcmPart = 0;
		}
	}
	pcmLastMs = now;
}

// audio.c plat_pcm_start (plat_pcm_stop is rp_pcm_start(0)). Rates up to 65535.
RP_C void rp_pcm_start(unsigned rate)
{
	ensure();
	pcmRate = rate;
	pcmCount = 0;
	pcmPart = 0;
	pcmLastMs = gameMs;
}

// audio.c plat_pcm_queue: the samples taken (the queue holds at most 65536).
RP_C unsigned rp_pcm_queue(unsigned count)
{
	rp_u32 room;

	ensure();
	pcmDrain();
	room = PCM_BUFFER_SIZE - pcmCount;
	if ((rp_u32) count > room)
		count = (unsigned) room;
	pcmCount += count;
	return count;
}

RP_C unsigned long rp_pcm_pending(void)
{
	ensure();
	pcmDrain();
	return pcmCount;
}

// sbdac.cpp DAC_update's test: a block is due while fewer than BLOCKS_AHEAD blocks are queued.
// (The port's DAC_update mixes up to BLOCKS_AHEAD blocks in one call, DOS's one per call; that
// difference is the hook site's to settle, not this model's.)
RP_C int rp_pcm_hungry(void)
{
	return rp_pcm_pending() < (rp_u32) BLOCKS_AHEAD * DMA_HALF;
}

// ------------------------------------------------------------------ checkpoints (section 5)

// The STATE.OUT dump (RPDUMP.C). kind: 0 light, 1 full, 2 save, 3 final. A periodic checkpoint's
// CHECK operation is still pending (it is taken after the dump, as record.c computes the digest
// before load_next). The final one is written once, and nothing after it.
static void checkpoint(int kind)
{
	if (finalDone)
		return;
	if (kind == 3)
		finalDone = 1;
#ifdef __BORLANDC__
	rp_dump_checkpoint(kind, dumpIndex, gameMs);
	if (kind == 3)
		rp_dump_close();
#endif
	dumpIndex++;
}

// RPDUMP.C could not write STATE.OUT (a write error, no memory, the rand pattern): the replay
// ends here with the reason, exit code 1, rather than going on with a short or wrong file.
// During the game's own exit (atExit) the program is already leaving: the reason goes into
// RPCALLS.OUT there instead.
RP_C void rp_dump_failed(const char far *why)
{
	if (dumpFailure != 0)
		return;
	dumpFailure = why;
	if (inGameExit)
		return;
	if (ending)
	{
		writeReport(why);
		return;
	}
	endReplay(END_SETUP, why);
}

// Contract 6c: as of just before the checkpoint. A checkpoint inside a pump that pumpRead has
// already counted (the final one at the recording's end, or at a divergence found there) does not
// count that pump.
RP_C void rp_call_counts(unsigned long *counts)
{
	int i;

	counts[0] = pumps - (pumping && pumpCounted ? 1 : 0);
	counts[1] = eventsTaken;
	for (i = 1; i <= 5; i++)
		counts[1 + i] = values[i];
	counts[7] = periodicChecks;
}

// RPLENIENT: VALUE (and at a pump CHECK) operations the game did not ask for are dropped.
static void skipUnasked(int checksToo)
{
	while (lenient && next.idle == 0 && (next.op == OP_VALUE || (checksToo && next.op == OP_CHECK)))
	{
		skipped++;
		loadNext();
	}
}

// events.c checkpoints() and record.c record_checkpoint (rule 3).
static void checkpointIfDue(void)
{
	if (gameMs < nextCheckMs)
		return;
	skipUnasked(0);
	// record.c record_checkpoint: the periodic record is written and counted first, then the
	// recording is checked, so a divergence found here still has this checkpoint in the dump
	// (and the final after it).
	checkpoint(periodicChecks % 10 == 0 ? 1 : 0);
	periodicChecks++;
	if (next.idle > 0 || next.op != OP_CHECK)
	{
		sprintf(reason, "diverged: a checkpoint is due where the recording has %s",
			next.idle > 0 ? "an input step" : opName(next.op));
		diverged(reason);
		return;
	}
	// The CHECK carries the port's game_us / 1000, which must be this clock (a recorder check;
	// the digest itself is not compared, rule 3).
	if (next.a != gameMs)
	{
		sprintf(reason, "diverged: the checkpoint at %lu ms is recorded at %lu ms", (unsigned long) gameMs,
			(unsigned long) next.a);
		diverged(reason);
		return;
	}
	checkpoints++;
	loadNext();
	// next_check_us = game_us - game_us % 1000000 + 1000000, all over 1000.
	nextCheckMs = gameMs - gameMs % CHECK_MS + CHECK_MS;
}

RP_C void rp_checkpoint_save(void)
{
	ensure();
	checkpoint(2);
}

// ------------------------------------------------------------------ the pump (events.c plat_pump)

// record.c record_pump_read: the step; the events into taken.
static rp_u32 pumpRead(rp_u16 *count)
{
	rp_u32 step;
	rp_u16 i;

	*count = 0;
	pumps++;
	if (next.idle > 0)
	{
		next.idle--;
		return 0;
	}
	skipUnasked(1);
	if (next.idle > 0)
	{
		next.idle--;
		return 0;
	}
	// record.c pump_in_progress: a final checkpoint written from here is as of before this pump.
	pumpCounted = 1;
	if (next.op == OP_END || next.op == OP_EOF)
	{
		finished();
		return 0;
	}
	if (next.op != OP_PUMP && next.op != OP_EVENTS)
	{
		if (next.op == OP_VALUE)
			sprintf(reason, "diverged: the game took input where the recording has a value read (tag %lu)",
				(unsigned long) next.a);
		else
			sprintf(reason, "diverged: the game took input where the recording has %s", opName(next.op));
		diverged(reason);
		return 0;
	}
	pumpCounted = 0;
	step = next.a;
	if (next.op == OP_EVENTS)
	{
		*count = (rp_u16) next.b;
		for (i = 0; i < *count; i++)
			taken[i] = next.events[i];
	}
	loadNext();
	return step;
}

// events.c handle().
static void handle(const struct rp_event *e)
{
	rp_u16 bios;

	switch (e->kind)
	{
	case EVENT_KEY:
		modifiers = biosModifiers(e->b);
		if (!e->pressed)
			break;
		bios = keysBiosWord(e->a, e->b);
		// A full buffer drops the key, as the BIOS did.
		if (bios != 0 && keyCount < KEY_BUFFER_SIZE)
		{
			keyBuffer[(keyHead + keyCount) % KEY_BUFFER_SIZE] = bios;
			keyCount++;
		}
		break;
	case EVENT_MOVE:
		{
			rp_s16 x = clamp16((rp_s16) e->a, boundLeft, boundRight);
			rp_s16 y = clamp16((rp_s16) e->b, boundTop, boundBottom);

			if (x == mouseX && y == mouseY)
				break;
			mouseX = x;
			mouseY = y;
		}
		deliverMouse(MOUSE_MOVED);
		break;
	case EVENT_BUTTON:
		if ((e->pressed != 0) == ((mouseButtons & e->a) != 0))
			break;
		mouseButtons ^= e->a;
		if (e->a == 1)
			deliverMouse(e->pressed ? MOUSE_LEFT_DOWN : MOUSE_LEFT_UP);
		else
			deliverMouse(e->pressed ? MOUSE_RIGHT_DOWN : MOUSE_RIGHT_UP);
		break;
	case EVENT_FOCUS_LOST:
		modifiers = 0;
		break;
	}
}

RP_PUMP_LINKAGE void rp_pump(void)
{
	rp_u32 step;
	rp_u16 count, i;

	// A timer or mouse handler that polls the keyboard must not pump again.
	if (pumping)
	{
		nested++;
		return;
	}
	ensure();
	if (ending)
		return;
	pumping = 1;
	pumpCounted = 0;
	// The state as the game left it, before this pump changes anything.
	checkpointIfDue();
	step = pumpRead(&count);
	if (ending)
		return;
	gameMs += step * quantumMs;
	eventsTaken += count;
	for (i = 0; i < count; i++)
		handle(&taken[i]);
	runPit();
	pumping = 0;

	// Safety: every pump takes something from the recording (an idle count or an operation), so
	// pumping cannot stall short of its end; a game stuck without pumping is stopped from
	// outside (rprun.py's timeout), and the "running" report says where it stood. RPMAXPUMPS
	// stops a run early on purpose.
	if (maxPumps != 0 && pumps >= maxPumps)
		endReplay(END_SAFETY, "safety stop: RPMAXPUMPS pumps");
	if (gameMs >= nextSnapshotMs || (pumps & SNAPSHOT_PUMPS) == 0)
	{
		nextSnapshotMs = gameMs - gameMs % SNAPSHOT_MS + SNAPSHOT_MS;
		writeReport("running");
	}
}

// events.c plat_yield: one pump. A wait that only pumps cannot end inside a handler, where
// pumps return at once: the port would hang there; this says so instead.
static void yield(const char *what)
{
	if (pumping && !ending)
	{
		sprintf(reason, "diverged: %s inside a timer or mouse handler, which cannot pump", what);
		diverged(reason);
	}
	rp_pump();
}

// ------------------------------------------------------------------ keyboard (events.c, u8port.cpp)

// plat_key_available.
RP_C int rp_key_available(void)
{
	ensure();
	if (pendingScan < 0 && keyCount == 0)
		rp_pump();
	return pendingScan >= 0 || keyCount > 0;
}

// plat_key_get. (Once the replay is ending, waits give up: 0.)
static rp_s16 keyGet(void)
{
	rp_u16 n;

	while (!rp_key_available())
	{
		if (ending)
			return 0;
		yield("a key wait");
	}
	if (pendingScan >= 0)
	{
		n = (rp_u16) pendingScan;
		pendingScan = -1;
		return (rp_s16) n;
	}
	n = keyBuffer[keyHead];
	keyHead = (keyHead + 1) % KEY_BUFFER_SIZE;
	keyCount--;
	if ((n & 0xFF) == 0)
	{
		pendingScan = (rp_s16) (n >> 8);
		return 0;
	}
	return (rp_s16) (n & 0xFF);
}

// plat_key_bios.
RP_C unsigned rp_key_bios(void)
{
	rp_u16 n;

	while (!rp_key_available())
	{
		if (ending)
			return 0;
		yield("a key wait");
	}
	if (pendingScan >= 0)
	{
		// The second half of a getch pair: the key is gone already.
		n = (rp_u16) (pendingScan << 8);
		pendingScan = -1;
		return n;
	}
	n = keyBuffer[keyHead];
	keyHead = (keyHead + 1) % KEY_BUFFER_SIZE;
	keyCount--;
	return n;
}

RP_C unsigned rp_key_modifiers(void)
{
	return modifiers;
}

// u8port.cpp u8_kbhit and u8_getch.
RP_C int rp_kbhit(void)
{
	return rp_key_available();
}

RP_C int rp_getch(void)
{
	return keyGet();
}

// u8port.cpp u8_gets. The port echoes onto its text screen (plat_console_write); this does
// not echo.
RP_C char *rp_gets(char *buffer)
{
	int n = 0;

	for (;;)
	{
		rp_s16 c = keyGet();

		if (ending)
			break;
		if (c == 0)
		{
			keyGet();   // a key without ASCII: its scan code
			continue;
		}
		if (c == '\r')
		{
			buffer[n++] = '\r';
			break;
		}
		if (c == '\b')
		{
			if (n > 0)
				n--;
			continue;
		}
		if (n < 250)
			buffer[n++] = (char) c;
	}
	buffer[n] = 0;
	return buffer;
}

// u8port.cpp u8_delay: until = ms + n; while ((int32_t) (until - ms) > 0) plat_yield();
RP_C void rp_delay(unsigned milliseconds)
{
	rp_u32 until;

	ensure();
	until = gameMs + milliseconds;
	while (!ending && (rp_s32) (until - gameMs) > 0)
		yield("delay()");
}

// ------------------------------------------------------------------ mouse (events.c)

RP_C unsigned rp_mouse_buttons(void)
{
	return mouseButtons;
}

RP_C void rp_mouse_state(int *x, int *y, unsigned *buttons)
{
	if (x != 0)
		*x = mouseX;
	if (y != 0)
		*y = mouseY;
	if (buttons != 0)
		*buttons = mouseButtons;
}

RP_C void rp_mouse_set_handler(void far *handler)
{
	mouseHandler = (rp_mouse_fn) handler;
}

RP_C void rp_mouse_move_to(int x, int y)
{
	mouseX = clamp16(x, boundLeft, boundRight);
	mouseY = clamp16(y, boundTop, boundBottom);
}

RP_C void rp_mouse_set_bounds(int left, int top, int right, int bottom)
{
	if (left >= 0)
		boundLeft = clamp16(left, 0, MOUSE_WIDTH - 1);
	if (right >= 0)
		boundRight = clamp16(right, 0, MOUSE_WIDTH - 1);
	if (top >= 0)
		boundTop = clamp16(top, 0, MOUSE_HEIGHT - 1);
	if (bottom >= 0)
		boundBottom = clamp16(bottom, 0, MOUSE_HEIGHT - 1);
	// The driver swapped the ends given the wrong way round.
	if (boundLeft > boundRight)
	{
		rp_s16 t = boundLeft;
		boundLeft = boundRight;
		boundRight = t;
	}
	if (boundTop > boundBottom)
	{
		rp_s16 t = boundTop;
		boundTop = boundBottom;
		boundBottom = t;
	}
	mouseX = clamp16(mouseX, boundLeft, boundRight);
	mouseY = clamp16(mouseY, boundTop, boundBottom);
}

// ------------------------------------------------------------------ values (record.c record_value)

RP_C unsigned long rp_value(int tag)
{
	rp_u32 v;

	ensure();
	if (ending)
		return 0;
	if (tag == 5 && rpLevel < 2)
	{
		diverged("diverged: the game read the music status, which a recording without rp=2 lacks");
		return 0;
	}
	if (next.idle > 0 || next.op != OP_VALUE || next.a != (rp_u32) tag)
	{
		if (next.idle > 0)
			sprintf(reason, "diverged: the game read value %d where the recording has an input step", tag);
		else if (next.op == OP_VALUE)
			sprintf(reason, "diverged: the game read value %d where the recording has value %lu", tag,
				(unsigned long) next.a);
		else
			sprintf(reason, "diverged: the game read value %d where the recording has %s", tag, opName(next.op));
		diverged(reason);
		return 0;
	}
	v = next.b;
	if (tag >= 1 && tag <= 5)
		values[tag]++;
	loadNext();
	return v;
}

// ------------------------------------------------------------------ directory listings (files.c, u8dos.cpp)

#ifdef __BORLANDC__

// files.c list_matches: every match in the pattern's folder (plain files always, folders when
// asked, never . and ..), listed up front with the real DOS calls and then served in name
// order; the attribute is 0x10 for a folder and 0x20 for a file, as files.c gives it.
// plat_find_next: each entry served reads one FILE_TIME value, its date (high) and time (low).
// u8dos.cpp findfirst/findnext: 16 searches at once, the slot in ff_reserved[0], the oldest
// slot taken over when all are open.

#define SEARCH_SLOTS 16
#define SEARCH_FILES 128

struct rp_found
{
	char name[13];
	char attrib;
	long size;
};

static struct rp_found (*found)[SEARCH_FILES];   // SEARCH_SLOTS of them, allocated at first use
static unsigned foundCount[SEARCH_SLOTS];
static unsigned foundNext[SEARCH_SLOTS];
static char searchOpen[SEARCH_SLOTS];
static rp_u32 searchAge[SEARCH_SLOTS];
static rp_u32 searchClock;

static void listMatches(int slot, const char *pattern, int dirs)
{
	struct find_t f;
	struct rp_found *list;
	unsigned n = 0, i, j;

	if (found == 0)
	{
		found = (struct rp_found (*)[SEARCH_FILES]) malloc(SEARCH_SLOTS * sizeof *found);
		if (found == 0)
		{
			diverged("setup: no memory for the directory listings");
			return;
		}
	}
	list = found[slot];

	if (_dos_findfirst(pattern, dirs ? _A_SUBDIR : _A_NORMAL, &f) == 0)
	{
		do
		{
			if (f.name[0] == '.' && (f.name[1] == 0 || (f.name[1] == '.' && f.name[2] == 0)))
				continue;
			if ((f.attrib & _A_SUBDIR) && !dirs)
				continue;
			if (n == SEARCH_FILES)
			{
				diverged("diverged: a directory listing longer than REPLAY.C holds (128)");
				break;
			}
			strcpy(list[n].name, f.name);
			list[n].attrib = (f.attrib & _A_SUBDIR) ? 0x10 : 0x20;
			list[n].size = (long) f.size;
			n++;
		} while (_dos_findnext(&f) == 0);
	}
	// In name order (strcmp), as files.c's qsort.
	for (i = 1; i < n; i++)
	{
		struct rp_found t = list[i];

		for (j = i; j > 0 && strcmp(list[j - 1].name, t.name) > 0; j--)
			list[j] = list[j - 1];
		list[j] = t;
	}
	foundCount[slot] = n;
	foundNext[slot] = 0;
}

// plat_find_next into an ffblk (u8dos.cpp fill); 0 when the listing is done.
static int findNextEntry(int slot, struct ffblk *ff)
{
	struct rp_found *e;
	rp_u32 t;

	if (foundNext[slot] >= foundCount[slot])
	{
		searchOpen[slot] = 0;
		return 0;
	}
	e = &found[slot][foundNext[slot]];
	memset(ff->ff_name, 0, sizeof ff->ff_name);
	strncpy(ff->ff_name, e->name, 12);
	ff->ff_attrib = e->attrib;
	ff->ff_fsize = e->size;
	t = rp_value(1);
	ff->ff_fdate = (unsigned) (t >> 16);
	ff->ff_ftime = (unsigned) t;
	foundNext[slot]++;
	return 1;
}

RP_C int rp_findfirst(const char *path, struct ffblk *ff, int attrib)
{
	int slot = 0, i;

	ensure();
	for (i = 0; i < SEARCH_SLOTS; i++)
	{
		if (!searchOpen[i])
		{
			slot = i;
			break;
		}
		if (searchAge[i] < searchAge[slot])
			slot = i;
	}
	searchOpen[slot] = 0;
	memset(ff, 0, sizeof *ff);
	ff->ff_reserved[0] = (char) (slot + 1);
	listMatches(slot, path, (attrib & FA_DIREC) != 0);
	if (!findNextEntry(slot, ff))
		return -1;
	searchOpen[slot] = 1;
	searchAge[slot] = ++searchClock;
	return 0;
}

RP_C int rp_findnext(struct ffblk *ff)
{
	int slot = ff->ff_reserved[0] - 1;

	ensure();
	if (slot < 0 || slot >= SEARCH_SLOTS || !searchOpen[slot])
		return -1;
	searchAge[slot] = ++searchClock;
	if (!findNextEntry(slot, ff))
		return -1;
	return 0;
}

// u8dos.cpp to_find_t.
static void toFindT(const struct ffblk *ff, struct find_t *f)
{
	memcpy(f->reserved, ff->ff_reserved, sizeof f->reserved);
	f->attrib = ff->ff_attrib;
	f->wr_time = ff->ff_ftime;
	f->wr_date = ff->ff_fdate;
	f->size = ff->ff_fsize;
	memcpy(f->name, ff->ff_name, sizeof f->name);
}

// u8dos.cpp _dos_findfirst and _dos_findnext: 18 (no more files) on failure.
RP_C unsigned rp_dos_findfirst(const char *path, unsigned attrib, struct find_t *f)
{
	struct ffblk ff;

	if (rp_findfirst(path, &ff, (int) attrib) != 0)
		return 18;
	toFindT(&ff, f);
	return 0;
}

RP_C unsigned rp_dos_findnext(struct find_t *f)
{
	struct ffblk ff;

	memcpy(ff.ff_reserved, f->reserved, sizeof ff.ff_reserved);
	if (rp_findnext(&ff) != 0)
		return 18;
	toFindT(&ff, f);
	return 0;
}

#endif
