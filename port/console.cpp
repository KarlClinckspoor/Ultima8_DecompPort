/* console.cpp: DOS's console on the game's own screen, for the debug keys and windows that print
   with printf and read a line with gets or scanf (U8\WORLD.C's cheat menu, U8\DEBUGUMP.C,
   U8\ANIM.C). It replaces nothing: in DOS both were Borland's library over the BIOS.

   A character goes where the BIOS's cursor is: in text mode into B8000h, its cell keeping its
   colours; in mode 13h, 40 by 25 of the 8 by 8 font drawn white on black, where conio's gotoxy put
   the cursor. Without a screen (before the game sets a mode) there is only the terminal, which
   printf's text goes to as well (port/u8format.cpp).

   A line is read from the game's keyboard as DOS's buffered input did it: Backspace takes a
   character back, Esc the whole line, Enter ends it. Borland's gets leaves the carriage return at
   its end under Phar Lap, and WORLD.C cuts it off, so u8_gets leaves it too. */
#include <conio.h>
#include <dos.h>
#include <string.h>
#include "TEXTGUMP.H"
#include "chargen.H"
extern "C" {
#include "port.h"
#include "platform/plat.h"
}
#include "drive.h"

extern "C" unsigned char *getRomFontPtr(int16);
extern "C" void (*u8_screen_text)(const char *text);

enum { LINE = 128, ACROSS = 80, WHITE = 15 };

static void put_text(char c, int rows)
{
	int at;

	_AH = 3;
	_BH = 0;
	geninterrupt(0x10);
	at = _DH * ACROSS + _DL;
	if (c == '\r')
		at -= at % ACROSS;
	else if (c == '\n')
		at += ACROSS;
	else if (c == '\b')
		at -= at > 0;
	else
		((char *)MK_FP(textBufferSeg, 0))[at++ * 2] = c;
	if (at >= rows * ACROSS)            /* the BIOS scrolls; the windows never print so low */
		at -= ACROSS;
	_AH = 2;
	_BH = 0;
	_DH = (unsigned char)(at / ACROSS);
	_DL = (unsigned char)(at % ACROSS);
	geninterrupt(0x10);
}

static void put_picture(char c)
{
	int x = wherex() - 1, y = wherey() - 1;

	if (c == '\r')
		x = 0;
	else if (c == '\n')
		y++;
	else if (c == '\b')
		x -= x > 0;
	else if (x < 40 && y < 25) {
		unsigned char *glyph = getRomFontPtr(3) + (c & 0x7F) * 8;
		unsigned char *to = charGen.screen + y * 8 * 320 + x * 8;

		for (int i = 0; i < 64; i++)
			to[i / 8 * 320 + i % 8] = glyph[i / 8] & 0x80 >> i % 8 ? WHITE : 0;
		x++;
	}
	gotoxy(x + 1, y + 1);
}

static void put(char c)
{
	int rows = vga_text_rows();

	if (rows)
		put_text(c, rows);
	else if (vgabios_mode() == 0x13)
		put_picture(c);
}

static void put_all(const char *text)
{
	while (*text)
		put(*text++);
}

static struct Console { Console() { u8_screen_text = put_all; } } console;

extern "C" char *u8_gets(char *line)
{
	int n = 0, c;

	for (;;) {
		while (!kbhit()) {
			port_drive_modal();
			port_pause_wait();
			plat_sleep_ns(1000000);
		}
		c = getch();
		if (!c)
			getch();                /* a key with no character: its scan code */
		else if (c == '\r')
			break;
		else if (c == '\b' || c == 27)
			while (n) {
				put_all("\b \b");
				n--;
				if (c == '\b')
					break;
			}
		else if (c >= ' ' && n < LINE - 2) {
			line[n++] = (char)c;
			put((char)c);
		}
	}
	line[n++] = '\r';
	line[n] = 0;
	put('\r');
	return line;
}
