#ifndef FONT_H
#define FONT_H
#include "PORTCPP.H"

class Font;
class Rect;

class Font
{
public:
	int16 cursorX;
	int16 cursorY;
	int16 xSpacing;
	int16 ySpacing;

	Font(void);
	virtual void drawChar(int16, int16, unsigned char) = 0;
	virtual ~Font(void);
	virtual int16 height(char *);
	virtual int16 width(char *);
	virtual void dim(char *, int16 &, int16 &);
	virtual int16 height(char) = 0;
	virtual int16 width(char) = 0;
	virtual void dim(char, int16 &, int16 &) = 0;
	virtual int16 getBaseLine(void) = 0;
	void print(unsigned char);
	void print(char *);
	int16 print(int16, char *);
	void printf(int16, int16, char, char *, ...);
	int16 printf(int16, int16, char *, ...);
	void printf(int16, int16, int16, char *, ...);
	void printf(char *, ...);
	void getRect(Rect &, int16, int16, char *);
	void gotoXY(int16, int16);
	void setXSpacing(int16);
	void setYSpacing(int16);
};

class GlobalFont
{
public:
	static void setMainFont(Font *);
	static Font *main_font;
	static Font *global_ptr;
};

// Makes a font current for the life of a scope.
class CurrentFont
{
public:
	Font *oldFont;

	CurrentFont(Font *);
	~CurrentFont(void);
};

#ifdef __TURBOC__
extern "C" void *getRomFontPtr(void);
#else
extern "C" void *getRomFontPtr(int16);
#endif

#endif
