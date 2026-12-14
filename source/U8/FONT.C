// flags: -P -3 -O -Ob -Oe -Og -Oi -Ol -Om -Ov -Z -G -k- -d
// name: FONT.C

#include <dos.h>
#include <stdarg.h>
#include <stdio.h>
#include "CRECT.H"
#include "CVPORT.H"
#include "CGLOBVP.H"
#include "SYSTEM.H"
#include "FONT.H"
#include "PORTCPP.H"

Font *GlobalFont::main_font = 0;
Font *GlobalFont::global_ptr = 0;

Font::~Font(void)
{
}

Font::Font(void)
{
	gotoXY(0, 0);
	setXSpacing(0);
	setYSpacing(0);
}

void Font::print(unsigned char c)
{
	int16 width, height;
	dim(c, width, height);
	drawChar(cursorX, cursorY, c);
	if (c == '\n')
	{
		cursorY += height;
		cursorX = GlobalVport::global_ptr->getRect()->f_00;
	}
	else if (c == '\r')
		cursorX = GlobalVport::global_ptr->getRect()->f_00;
	else
		cursorX += width;
}

void Font::print(char *text)
{
	while (*text)
	{
		print(*text);
		text++;
	}
}

// Prints as much of text as fits in maxWidth; returns the count printed.
int16 Font::print(int16 maxWidth, char *text)
{
	int16 startX = cursorX;
	int16 count = 0;
	int16 width, height;
	while (*text)
	{
		dim(*text, width, height);
		if (cursorX + width > startX + maxWidth)
			break;
		print(*text);
		text++;
		count++;
	}
	return count;
}

void Font::dim(char *text, int16 &width, int16 &height)
{
	int16 lineWidth = 0;
	int16 maxWidth = 0;
	int16 totalHeight = 0;
	int16 charHeight = 0;
	while (*text)
	{
		dim(*text, width, charHeight);
		if (*text == '\n')
		{
			totalHeight += charHeight;
			if (lineWidth > maxWidth)
				maxWidth = lineWidth;
			lineWidth = 0;
		}
		lineWidth += width;
		text++;
	}
	totalHeight += charHeight;
	if (lineWidth > maxWidth)
		maxWidth = lineWidth;
	width = maxWidth;
	height = totalHeight;
}

int16 Font::height(char *text)
{
	int16 height, width;
	dim(text, width, height);
	return height;
}

int16 Font::width(char *text)
{
	int16 height, width;
	dim(text, width, height);
	return width;
}

// The argument list is found by hand: C++ va_start (args = ...) would give
// every later function in the file a stack frame, getRomFontPtr included.

// align: 'c' centres on the screen, 'l' starts at the left edge.
void Font::printf(int16 x, int16 y, char align, char *format, ...)
{
	va_list args;
	if (format && *format && format != (char *)WorkString)
	{
		VA_FROM(args, format);
		vsprintf(WorkString, format, args);
	}
	else
		*(char *)WorkString = 0;
	int16 left;
	if (align == 'c')
		left = (320 - width(WorkString)) >> 1;
	else if (align == 'l')
		left = 0;
	else
		left = x;
	gotoXY(left, y);
	print(WorkString);
}

int16 Font::printf(int16 x, int16 y, char *format, ...)
{
	va_list args;
	if (format && *format && format != (char *)WorkString)
	{
		VA_FROM(args, format);
		vsprintf(WorkString, format, args);
	}
	else
		*(char *)WorkString = 0;
	gotoXY(x, y);
	print(WorkString);
	HOST_RETURN(0)	// no caller reads it
}

void Font::printf(int16 x, int16 y, int16 maxWidth, char *format, ...)
{
	va_list args;
	if (format && *format && format != (char *)WorkString)
	{
		VA_FROM(args, format);
		vsprintf(WorkString, format, args);
	}
	else
		*(char *)WorkString = 0;
	gotoXY(x, y);
	print(maxWidth, WorkString);
}

void Font::printf(char *format, ...)
{
	va_list args;
	if (format && *format && format != (char *)WorkString)
	{
		VA_FROM(args, format);
		vsprintf(WorkString, format, args);
	}
	else
		*(char *)WorkString = 0;
	print(WorkString);
}

void Font::getRect(Rect &rect, int16 x, int16 y, char *text)
{
	rect.f_00 = rect.f_02 = 0;
	dim(text, rect.f_04, rect.f_06);
	rect.moveto(x, y);
	rect.moverel(0, -getBaseLine());
}

void GlobalFont::setMainFont(Font *font)
{
	global_ptr = main_font = font;
}

CurrentFont::CurrentFont(Font *font)
{
	oldFont = GlobalFont::global_ptr;
	GlobalFont::global_ptr = font;
}

CurrentFont::~CurrentFont(void)
{
	GlobalFont::global_ptr = oldFont;
}

void Font::gotoXY(int16 x, int16 y)
{
	cursorX = x;
	cursorY = y;
}

void Font::setXSpacing(int16 spacing)
{
	xSpacing = spacing;
}

// Writes xSpacing, as the shipped code does.
void Font::setYSpacing(int16 spacing)
{
	xSpacing = spacing;
}

// Returns the address of a VGA BIOS ROM font. The caller passes the font
// number, which is read straight off the stack.
#ifdef __TURBOC__
void *getRomFontPtr(void)
{
	asm enter 0, 0
	asm push es
	asm push bp
	_AH = 0x11;
	_AL = 0x30;
	asm mov bh, [bp + 6]
	geninterrupt(0x10);
	_DX = _ES;
	_AX = _BP;
	asm pop bp
	asm pop es
	asm leave
}
#else
// The port takes the font number as the parameter it is (chargen.c declares it so) and returns
// ES:BP from the BIOS call as the pointer, where DOS left it in DX:AX.
void *getRomFontPtr(int16 font)
{
	_AH = 0x11;
	_AL = 0x30;
	_BH = font;
	geninterrupt(0x10);
	return MK_FP(_ES, _BP);
}
#endif
