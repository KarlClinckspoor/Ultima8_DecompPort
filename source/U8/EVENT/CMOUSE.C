// flags: -P -3 -O -Ob -Oe -Og -Oi -Ol -Om -Ov -Z -G -k- -d
// name: EVENT\CMOUSE.C
// port: dos-only (the mouse driver (int 33h)). The native port never compiles this file; port/ replaces it.

#include <dos.h>
#include "..\MISC\CEXIT.H"
#include "CMOUSE.H"
#ifdef REPLAY
// The replay build (HOOKGAME.H): no event hook, since the dispatcher hands the mouse's changes to
// the handlers at its poll; the driver's answers at init recorded.
#include "..\PORTCPP.H"
#endif

uint16 MouseDevice::original_handler_mask = 0;
uint16 MouseDevice::original_handler[2] = {0, 0};
unsigned char MouseDevice::installed_flag;
uint16 MouseDevice::number_of_buttons;
uint16 MouseDevice::mouseLastX;
uint16 MouseDevice::mouseLastY;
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
	uint16 answer, buttons;

	_AX = 0;
	geninterrupt(0x33);
	answer = _AX;
	buttons = _BX;
	if (RECORDED(RV_MOUSE_DRIVER, answer) == 0xFFFF)
		installed_flag = 1;
	else
		installed_flag = 0;
	number_of_buttons = (uint16)RECORDED(RV_MOUSE_BUTTONS, buttons);
#else
	_AX = 0;
	geninterrupt(0x33);
	if (_AX == 0xFFFF)
		installed_flag = 1;
	else
		installed_flag = 0;
	number_of_buttons = _BX;
#endif
	move_to(0, 0);
	mouseLastX = mouseLastY = 0;
	// Mickeys per 8 pixels.
	_AX = 0x0F;
	_CX = 3;
	_DX = 0x10;
	geninterrupt(0x33);
	install_mouse_hook();
}

int16 MouseDevice::reset(void)
{
	_AX = 0;
	geninterrupt(0x33);
	return _AX;
}

// Swaps mouseHook in for every driver event, keeping the old handler.
void MouseDevice::install_mouse_hook(void)
{
#ifdef REPLAY
	return;
#endif
	_ES = FP_SEG(mouseHook);
	_DX = FP_OFF(mouseHook);
	_AX = 0x14;
	_CX = 0x3F;
	geninterrupt(0x33);
	original_handler_mask = _CX;
	original_handler[1] = _ES;
	original_handler[0] = _DX;
}

void MouseDevice::remove_mouse_hook(void)
{
#ifdef REPLAY
	return;
#endif
	_DX = original_handler[0];
	_ES = original_handler[1];
	_AX = 0x14;
	_CX = original_handler_mask;
	geninterrupt(0x33);
}

// These four set only AL, so AH must already be 0.
void MouseDevice::move_to(int16 x, int16 y)
{
	_AL = 4;
	_CX = x;
	_DX = y;
	geninterrupt(0x33);
}

void MouseDevice::set_x_bounds(int16 min, int16 max)
{
	_AL = 7;
	_CX = min;
	_DX = max;
	geninterrupt(0x33);
}

void MouseDevice::set_y_bounds(int16 min, int16 max)
{
	_AL = 8;
	_CX = min;
	_DX = max;
	geninterrupt(0x33);
}

void MouseDevice::set_speed(int16 x, int16 y)
{
	_AL = 0x0F;
	_CX = x;
	_DX = y;
	geninterrupt(0x33);
}

int16 MouseDevice::get_last_x(void)
{
	if (fakeStackOverflowFlag)
		Fatal("mouse stack overflow");
	return mouseLastX;
}

int16 MouseDevice::get_last_y(void)
{
	if (fakeStackOverflowFlag)
		Fatal("mouse stack overflow");
	return mouseLastY;
}

// Pins the pointer where it is by shrinking both ranges to its position.
void MouseDevice::freeze(void)
{
	int16 x, y;

#ifdef REPLAY
	x = u8RpMouseX;	// where the last poll left the pointer, as recorded
	y = u8RpMouseY;
	asm {
#else
	asm {
		mov ax, 3
		int 33h
		mov x, cx
		mov y, dx
#endif
		mov ax, 7
		mov cx, x
		mov dx, x
		int 33h
		mov ax, 8
		mov cx, y
		mov dx, y
		int 33h
	}
}

void MouseDevice::release(void)
{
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
}

char MouseDevice::is_installed(void)
{
	return installed_flag;
}

int16 MouseDevice::get_number_of_buttons(void)
{
	return number_of_buttons;
}

void MouseDevice::set_bounds(int16 left, int16 top, int16 right, int16 bottom)
{
	set_x_bounds(left, right);
	set_y_bounds(top, bottom);
}

MouseHandler::MouseHandler(uint16 m)
{
	for (int16 i = 0; i < 4; i++) {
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
