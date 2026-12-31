/* u8input.cpp: the keyboard, and the reads behind the record and replay hooks (HOOKGAME.H), which
   DISPATCH.C compiles only for the replay DOS build. Ultima 8 reads its keys through the BIOS
   (int 16h), so the platform's scan codes go to Exhume's BIOS keyboard
   (exhume/runtime/port/sys/bioskbd.c), from which DISPATCH.C's keyWaiting (its geninterrupt(0x16))
   and these read as in DOS. */
#include <time.h>
#include "HOOKGAME.H"
extern "C" {
#include "port.h"
}
#include "drive.h"
#include "mousedrv.h"

/* the platform, as the keyboard interrupted the CPU; the PIT thread, for the typematic repeat */
extern "C" void kbd_byte(uint8_t scancode)
{
	bios_kbd_byte(scancode);
}

extern "C" void kbd_tick_ms(uint32_t ms)
{
	bios_kbd_tick_ms(ms);
}

/* RPGAME.H's stand-ins: the key state (Ultima 8 keeps none) and the joystick (it has none) */
extern "C" unsigned char u8RpKeyState[1] = {0};
extern "C" int u8RpJoy[4] = {0, 0, 0, 0};

static uint16_t int16(uint16_t ax, int *none)
{
	uint16_t fl = 0;

	bios_int16(&ax, 0, &fl);
	if (none)
		*none = (fl & 0x40) != 0;
	return ax;
}

/* a test's teleport while a session is recorded: the next key read is the one that asks for it (WORLD.C goTo) */
unsigned u8GotoMapZ, u8GotoXY;
static int gotoAsked;

extern "C" void u8_goto_key(int map, int x, int y, int z)
{
	u8GotoMapZ = (unsigned)map << 8 | (unsigned)z;
	u8GotoXY = (unsigned)x << 16 | (unsigned)y;
	gotoAsked = 1;
}

/* the BIOS key, scan code high and ASCII low, as Dispatcher::poll reads it, or 0 when none waits */
unsigned u8RpKeyRead(void)
{
	int none;

	port_drive_modal();
	if (gotoAsked)
	{
		gotoAsked = 0;
		return (GOTO_KEY & 0xFF) << 8;
	}
	int16(0x0100, &none);
	if (none)
		return 0;
	return int16(0x0000, 0);
}

/* the BIOS shift flags (int 16h AH=2, AL) */
unsigned u8RpShiftRead(void)
{
	return int16(0x0200, 0) & 0xFF;
}

/* the day of the week, 0 Sunday (int 21h AH=2Ah, AL): the host's local date */
unsigned u8RpDayOfWeek(void)
{
	time_t now = (time_t)time(0);
	struct tm *t = localtime(&now);

	return t ? (unsigned)t->tm_wday : 0;
}

/* the mouse for one poll into u8RpMouseX, u8RpMouseY and u8RpButtons: a change of the buttons at a time */
void u8RpMouseRead(void)
{
	uint16_t bx = 0, cx = 0, dx = 0;

	port_drive_modal();
	mouse_poll(&bx, &cx, &dx);
	u8RpButtons = bx;
	u8RpMouseX = cx;
	u8RpMouseY = dx;
}
