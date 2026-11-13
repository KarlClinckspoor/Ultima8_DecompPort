// flags: -P -3 -O -Ob -Oe -Og -Oi -Ol -Om -Ov -Z -G -k- -d
// name: EVENT\CMOUSE.C

#include <dos.h>
#include "..\MISC\CEXIT.H"
#include "CMOUSE.H"
#include "RPHOOK.H"

unsigned MouseDevice::original_handler_mask = 0;
unsigned MouseDevice::original_handler[2] = {0, 0};
unsigned char MouseDevice::installed_flag;
unsigned MouseDevice::number_of_buttons;
unsigned MouseDevice::mouseLastX;
unsigned MouseDevice::mouseLastY;
MouseHandler *MouseHandler::handlers[4];

MouseDevice::MouseDevice(void)
{
	init();
}

MouseDevice::~MouseDevice(void)
{
	remove_mouse_hook();
}

void MouseDevice::init(void)
{
#ifdef REPLAY
	RP_MOUSE_INIT;
	move_to(0, 0);
	mouseLastX = mouseLastY = 0;
#else
	_AX = 0;
	geninterrupt(0x33);
	if (_AX == 0xFFFF)
		installed_flag = 1;
	else
		installed_flag = 0;
	number_of_buttons = _BX;
	move_to(0, 0);
	mouseLastX = mouseLastY = 0;
	// Mickeys per 8 pixels.
	_AX = 0x0F;
	_CX = 3;
	_DX = 0x10;
	geninterrupt(0x33);
#endif
	install_mouse_hook();
}

int MouseDevice::reset(void)
{
#ifdef REPLAY
	RP_MOUSE_RESET;
#else
	_AX = 0;
	geninterrupt(0x33);
	return _AX;
#endif
}

// Swaps mouseHook in for every driver event, keeping the old handler.
void MouseDevice::install_mouse_hook(void)
{
#ifdef REPLAY
	original_handler_mask = 0;
	original_handler[0] = original_handler[1] = 0;
	RP_MOUSE_SET_HANDLER((void far *)rp_mouse_hook);
#else
	_ES = FP_SEG(mouseHook);
	_DX = FP_OFF(mouseHook);
	_AX = 0x14;
	_CX = 0x3F;
	geninterrupt(0x33);
	original_handler_mask = _CX;
	original_handler[1] = _ES;
	original_handler[0] = _DX;
#endif
}

void MouseDevice::remove_mouse_hook(void)
{
#ifdef REPLAY
	RP_MOUSE_SET_HANDLER(0);
#else
	_DX = original_handler[0];
	_ES = original_handler[1];
	_AX = 0x14;
	_CX = original_handler_mask;
	geninterrupt(0x33);
#endif
}

// These four set only AL, so AH must already be 0.
void MouseDevice::move_to(int x, int y)
{
#ifdef REPLAY
	RP_MOUSE_MOVE_TO(x, y);
#else
	_AL = 4;
	_CX = x;
	_DX = y;
	geninterrupt(0x33);
#endif
}

void MouseDevice::set_x_bounds(int min, int max)
{
#ifdef REPLAY
	RP_MOUSE_SET_BOUNDS(min, -1, max, -1);
#else
	_AL = 7;
	_CX = min;
	_DX = max;
	geninterrupt(0x33);
#endif
}

void MouseDevice::set_y_bounds(int min, int max)
{
#ifdef REPLAY
	RP_MOUSE_SET_BOUNDS(-1, min, -1, max);
#else
	_AL = 8;
	_CX = min;
	_DX = max;
	geninterrupt(0x33);
#endif
}

void MouseDevice::set_speed(int x, int y)
{
	_AL = 0x0F;
	_CX = x;
	_DX = y;
	geninterrupt(0x33);
}

int MouseDevice::get_last_x(void)
{
	if (fakeStackOverflowFlag)
		Fatal("mouse stack overflow");
	return mouseLastX;
}

int MouseDevice::get_last_y(void)
{
	if (fakeStackOverflowFlag)
		Fatal("mouse stack overflow");
	return mouseLastY;
}

// Pins the pointer where it is by shrinking both ranges to its position.
void MouseDevice::freeze(void)
{
	int x, y;

#ifdef REPLAY
	RP_MOUSE_POSITION(&x, &y);
	RP_MOUSE_SET_BOUNDS(x, y, x, y);
#else
	asm {
		mov ax, 3
		int 33h
		mov x, cx
		mov y, dx
		mov ax, 7
		mov cx, x
		mov dx, x
		int 33h
		mov ax, 8
		mov cx, y
		mov dx, y
		int 33h
	}
#endif
}

void MouseDevice::release(void)
{
#ifdef REPLAY
	RP_MOUSE_SET_BOUNDS(0, 0, 639, 199);
#else
	asm {
		mov ax, 7
		mov cx, 0
		mov dx, 639
		int 33h
		mov ax, 8
		mov cx, 0
		mov dx, 199
		int 33h
	}
#endif
}

char MouseDevice::is_installed(void)
{
	return installed_flag;
}

int MouseDevice::get_number_of_buttons(void)
{
	return number_of_buttons;
}

void MouseDevice::set_bounds(int left, int top, int right, int bottom)
{
	set_x_bounds(left, right);
	set_y_bounds(top, bottom);
}

MouseHandler::MouseHandler(unsigned m)
{
	for (int i = 0; i < 4; i++) {
		if (handlers[i] == 0) {
			mask = m;
			slot = i;
			handlers[i] = this;
			return;
		}
	}
	Fatal("Too many handlers");
}

MouseHandler::~MouseHandler(void)
{
	handlers[slot] = 0;
}

void MouseHandler::suspend(void)
{
	handlers[slot] = 0;
}

void MouseHandler::resume(void)
{
	handlers[slot] = this;
}
