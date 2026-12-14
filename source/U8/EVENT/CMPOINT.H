#ifndef CMPOINT_H
#define CMPOINT_H
#include "PORTCPP.H"

#include "CMOUSE.H"

// Whether the mouse interrupt may draw the pointer.
enum CatState ENUM16
{
	CAT_BUSY,
	CAT_FREE
};

enum MouseButton ENUM16
{
	NO_BUTTON,
	LEFT_BUTTON,
	RIGHT_BUTTON,
	BOTH_BUTTONS
};

enum MouseSelectCommand ENUM16
{
	NO_SELECT,
	SELECT_CLICK,
	SELECT_DOUBLE_CLICK,
	SELECT_RELEASE,
	SELECT_MOVE
};

class MousePointer : public MouseHandler
{
public:
	MousePointer(void);
	static void pushCat(CatState);
	static void popCat(void);
	static uint16 old_x;
	static uint16 old_y;
	static unsigned char visible;
	static uint16 catSP;
	static CatState cat[5];
};

#endif
