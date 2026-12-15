/* cmouse.cpp: the mouse device and its handlers, EVENT/CMOUSE.C onto the port's int 33h driver
   (port/mousedrv.cpp). It is CMOUSE.C's replay build (HOOKED, HOOKGAME.H): no event hook, since the
   dispatcher hands the mouse's changes to the handlers at its poll (DISPATCH.C's rpMouse), and the
   driver's answers at init recorded (RV_MOUSE_DRIVER, RV_MOUSE_BUTTONS), so that a recording made
   here and one made in DOS replay alike. CMOUSE.C's register loads and int 33h become mouse_int33's
   arguments. */
#include "CEXIT.H"
#include "CMOUSE.H"
#include "PORTCPP.H"
extern "C" {
#include "port.h"
}

uint16 MouseDevice::original_handler_mask = 0;
uint16 MouseDevice::original_handler[2] = {0, 0};
unsigned char MouseDevice::installed_flag;
uint16 MouseDevice::number_of_buttons;
uint16 MouseDevice::mouseLastX;
uint16 MouseDevice::mouseLastY;
MouseHandler *MouseHandler::handlers[4];

// int 33h: function ax with cx and dx; ax and bx as the driver left them.
static void int33(uint16_t &ax, uint16_t &bx, uint16_t cx, uint16_t dx)
{
	mouse_int33(&ax, &bx, &cx, &dx);
}

static void int33(uint16_t ax, uint16_t cx, uint16_t dx)
{
	uint16_t bx = 0;

	mouse_int33(&ax, &bx, &cx, &dx);
}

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
	uint16_t answer = 0, buttons = 0;

	int33(answer, buttons, 0, 0);
	if (RECORDED(RV_MOUSE_DRIVER, answer) == 0xFFFF)
		installed_flag = 1;
	else
		installed_flag = 0;
	number_of_buttons = (uint16)RECORDED(RV_MOUSE_BUTTONS, buttons);
	move_to(0, 0);
	mouseLastX = mouseLastY = 0;
	// Mickeys per 8 pixels.
	int33(0x0F, 3, 0x10);
	install_mouse_hook();
}

int16 MouseDevice::reset(void)
{
	uint16_t ax = 0, bx = 0;

	int33(ax, bx, 0, 0);
	return ax;
}

// The replay build's: the dispatcher's poll hands the events on.
void MouseDevice::install_mouse_hook(void)
{
}

void MouseDevice::remove_mouse_hook(void)
{
}

void MouseDevice::move_to(int16 x, int16 y)
{
	int33(4, x, y);
}

void MouseDevice::set_x_bounds(int16 min, int16 max)
{
	int33(7, min, max);
}

void MouseDevice::set_y_bounds(int16 min, int16 max)
{
	int33(8, min, max);
}

void MouseDevice::set_speed(int16 x, int16 y)
{
	int33(0x0F, x, y);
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

// Pins the pointer where the last poll left it, as recorded, by shrinking both ranges to it.
void MouseDevice::freeze(void)
{
	int16 x, y;

	x = u8RpMouseX;
	y = u8RpMouseY;
	int33(7, x, x);
	int33(8, y, y);
}

void MouseDevice::release(void)
{
	int33(7, 0, 639);
	int33(8, 0, 199);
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
