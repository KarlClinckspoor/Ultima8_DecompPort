// flags: -P -3 -O -Ob -Oe -Og -Oi -Ol -Om -Ov -Z -G -k- -d -r- -zCKERNEL_TEXT
// name: RPFILM.C
// replay: only; port: dos-only (DOS file calls; the port films itself)

// A replay as a video (tools/replay/film.py, tests/replay/README.md): with U8RPFILM in the
// environment the replay build writes what the player would see and hear to FILM.000, FILM.001 ...,
// each piece with its moment on the recorded clock. A replay runs at whatever speed the emulator
// has; the moments are the recording's, so the video has the game's own pace.
//
// It is called at the pumps (Kernel::rpPump), reads the screen and the mixer's output, and changes
// nothing the game looks at: the dumps are the same with and without it.
//
// The moment is the sum of the PIT's periods over the clock's ticks, in the PIT's 1193182ths of a
// second (it wraps after an hour; film.py unwraps it). Records, all numbers little-endian:
//
//   'F' u32 moment, u32 marks, u8 hasPalette, [768 six-bit values], u8 runs, runs of changed rows:
//       u8 first, u8 count, count * 320 bytes
//   'S' u32 moment, 128 unsigned 8-bit samples: a block the mixer gave the card
//   'X' the file ends here and the next one follows
//
// The music goes out through the MPU-401 from the driver's own code. While it plays, one MIDI
// clock byte (F8h, which the driver never sends) goes out after each tick's work, and `marks`
// counts them: that places every byte DOSBox-X writes down between two ticks.

#include <dos.h>
#include <stdlib.h>
#include <string.h>
#include "AMUSIC.H"
#include "HOOKGAME.H"

extern "C" unsigned u8RpVga(void);

#define FRAME_COUNTS	34091UL		// 1193182 / 35: 35 frames a second
#define FILE_BYTES	0x20000000UL	// a new file after 512 MB

static int filming = -1;
static int handle;
static int fileNumber;
static unsigned long written;
static unsigned long moment;
static unsigned long lastFrame;
static unsigned long marks;
static unsigned long rowSums[200];
static unsigned long paletteSum;
static unsigned char palette[768];

static void put(void far *p, unsigned n)
{
	unsigned done;

	_dos_write(handle, p, n, &done);
	written += n;
}

static void openFile(void)
{
	char name[10];

	strcpy(name, "FILM.000");
	name[5] += fileNumber / 100;
	name[6] += fileNumber / 10 % 10;
	name[7] += fileNumber % 10;
	fileNumber++;
	written = 0;
	if (_dos_creat(name, 0, &handle))
		filming = 0;
}

static unsigned long sum(unsigned long far *p, unsigned n)
{
	unsigned long s = 1;

	while (n--)
		s = (s << 5 | s >> 27) + *p++;
	return s;
}

// One tick of the clock, after its work.
extern "C" void far u8RpFilmTick(unsigned divisor)
{
	int tries;
	int port;

	if (filming < 0)
	{
		filming = getenv("U8RPFILM") != 0;
		if (filming)
			openFile();
	}
	if (!filming)
		return;
	moment += divisor ? divisor : 0x10000L;
	if (Music::initialized && Music::mpu_401_device)
	{
		port = Music::music_port;
		for (tries = 0; tries < 2000 && (inportb(port + 1) & 0x40); tries++)
			;
		outportb(port, 0xF8);
		marks++;
	}
}

extern "C" void far u8RpFilmSound(unsigned char far *block)
{
	unsigned char head[5];

	if (filming <= 0)
		return;
	head[0] = 'S';
	*(unsigned long *) (head + 1) = moment;
	put(head, 5);
	put(block, 128);
}

// The screen, when the next frame is due.
extern "C" void far u8RpFilmFrame(void)
{
	unsigned char head[10];
	unsigned char run[2];
	unsigned char changed[200];
	unsigned char far *screen;
	unsigned long s;
	int i;
	int n;
	unsigned char runs;

	if (filming <= 0 || moment - lastFrame < FRAME_COUNTS)
		return;
	lastFrame = moment;
	if (written > FILE_BYTES)
	{
		put("X", 1);
		_dos_close(handle);
		openFile();
		if (!filming)
			return;
	}
	outportb(0x3C7, 0);
	for (i = 0; i < 768; i++)
		palette[i] = inportb(0x3C9);
	s = sum((unsigned long far *) palette, 192);
	head[0] = 'F';
	*(unsigned long *) (head + 1) = moment;
	*(unsigned long *) (head + 5) = marks;
	head[9] = s != paletteSum;
	paletteSum = s;
	put(head, 10);
	if (head[9])
		put(palette, 768);
	screen = (unsigned char far *) MK_FP(u8RpVga(), 0);
	runs = 0;
	for (i = 0; i < 200; i++)
	{
		s = sum((unsigned long far *) (screen + i * 320U), 80);
		changed[i] = s != rowSums[i];
		rowSums[i] = s;
		if (changed[i] && (i == 0 || !changed[i - 1]))
			runs++;
	}
	put(&runs, 1);
	for (i = 0; i < 200; i += n)
	{
		n = 1;
		if (!changed[i])
			continue;
		while (i + n < 200 && changed[i + n])
			n++;
		run[0] = i;
		run[1] = n;
		put(run, 2);
		put(screen + i * 320U, n * 320U);
	}
}
