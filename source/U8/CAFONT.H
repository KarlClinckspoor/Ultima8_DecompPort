#ifndef CAFONT_H
#define CAFONT_H
#include "PORTCPP.H"

#include "FONT.H"

class FlexShapeHandler;

enum FontType ENUM16
{
	FontType_0
};

// A font drawn from the shapes of the fonts flex.
class CacheFont : public Font
{
public:
	uint16 shapeNum;

	CacheFont(FontType);
	CacheFont(void);
	virtual void drawChar(int16, int16, unsigned char);
	virtual ~CacheFont(void);
	virtual int16 height(char *);
	virtual int16 width(char *);
	virtual void dim(char *, int16 &, int16 &);
	virtual int16 height(char);
	virtual int16 width(char);
	virtual void dim(char, int16 &, int16 &);
	virtual int16 getBaseLine(void);
	void setFont(FontType);
	static FlexShapeHandler *theFontHandler;
	static uint16 xSpacingArray[16];
	static uint16 ySpacingArray[16];
};

#endif
