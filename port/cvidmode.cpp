/* cvidmode.cpp: the video mode, as GRAPHICS/CVIDMODE.C set it, onto Exhume's VGA
   (exhume/runtime/port/gfx/vga.c). Its int 10h calls go to the runtime's VGA BIOS (gfx/vgabios.c),
   which keeps the mode. The tweaked modes' register writes are CVIDMODE.C's, port for port, through
   outport and outportb (Exhume's VGA keeps the registers); the game sets only mode 13h, and the
   text mode it found at exit. */
#include "CVIDMODE.H"
extern "C" {
#include "port.h"
}

// CRTC index/value pairs for the tweaked 256-colour modes.
uint16 params[17] =
{
	0x6b00, 0x5901, 0x5a02, 0x8e03, 0x5e04, 0x8a05, 0x4009, 0x0014,
	0xe317, 0x0d06, 0x3e07, 0xea10, 0xac11, 0xe715, 0x0616, 0x4109,
	0x0000
};

// int 10h AH=0 (exhume/runtime/port/gfx/vgabios.c)
static void setMode(unsigned char m)
{
	vgabios_set_mode(m);
}

void VideoMode::grab(void)
{
	mode = vgabios_mode();
}

void VideoMode::activate(void)
{
	unsigned char crtc;
	int16 i;
	int16 wanted = mode;

	grab();
	if (mode == wanted)
		return;
	mode = wanted;

	switch (mode)
	{
	case 0:
	case 1:
	case 2:
	case 3:
	case 4:
	case 5:
	case 6:
	case 7:
	case 0x13:
		setMode((unsigned char)mode);
		break;

	case 0x60:
		setMode(0x13);
		outport(0x3c4, 0x0604);
		outport(0x3c4, 0x0100);
		outportb(0x3c2, 0xc3);
		outport(0x3c4, 0x0300);
		outportb(0x3d4, 0x11);
		crtc = inportb(0x3d5);
		outportb(0x3d4, crtc & 0x7f);
		for (i = 7; i < 17; i++)
			outport(0x3d4, params[i]);
		break;

	case 0x61:
		setMode(0x13);
		outport(0x3c4, 0x0604);
		outportb(0x3d4, 0x11);
		crtc = inportb(0x3d5);
		outportb(0x3d5, crtc & 0x7f);
		for (i = 6; i < 9; i++)
			outport(0x3d4, params[i]);
		break;

	case 0x62:
		setMode(0x13);
		outport(0x3c4, 0x0604);
		outport(0x3c4, 0x0100);
		outportb(0x3c2, 0xc3);
		outport(0x3c4, 0x0300);
		outportb(0x3d4, 0x11);
		crtc = inportb(0x3d5);
		outportb(0x3d5, crtc & 0x7f);
		for (i = 6; i < 16; i++)
			outport(0x3d4, params[i]);
		outport(0x3d4, 0x4009);
		break;

	case 0x63:
		setMode(0x13);
		outport(0x3c4, 0x0604);
		outport(0x3c4, 0x0100);
		outportb(0x3c2, 0x67);
		outport(0x3c4, 0x0300);
		outportb(0x3d4, 0x11);
		crtc = inportb(0x3d5);
		outportb(0x3d5, crtc & 0x7f);
		for (i = 0; i < 9; i++)
			outport(0x3d5, params[i]);
		outport(0x3d4, 0x2d13);
		break;

	case 0x64:
		setMode(0x13);
		outport(0x3c4, 0x0604);
		outport(0x3c4, 0x0100);
		outportb(0x3c2, 0xe7);
		outport(0x3c4, 0x0300);
		outportb(0x3d4, 0x11);
		crtc = inportb(0x3d5);
		outportb(0x3d5, crtc & 0x7f);
		for (i = 0; i < 16; i++)
			outport(0x3d5, params[i]);
		outport(0x3d4, 0x2d13);
		break;

	case 0x7f:
		setMode(3);	// and display page 0 (AX=0500h), the only page the port has
		break;
	}
}
