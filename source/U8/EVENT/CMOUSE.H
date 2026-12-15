#ifndef CMOUSE_H
#define CMOUSE_H
#include "PORTCPP.H"

extern "C" void far mouseHook(void);
extern int16 fakeStackOverflowFlag;

class MouseDevice
{
public:
	MouseDevice(void);
	~MouseDevice(void);
	static void init(void);
	static int16 reset(void);
	static void install_mouse_hook(void);
	static void remove_mouse_hook(void);
	static void move_to(int16, int16);
	static void set_x_bounds(int16, int16);
	static void set_y_bounds(int16, int16);
	static void set_speed(int16, int16);
	static int16 get_last_x(void);
	static int16 get_last_y(void);
	static void freeze(void);
	static void release(void);
	static char is_installed(void);
	static int16 get_number_of_buttons(void);
	static void set_bounds(int16, int16, int16, int16);
	static uint16 original_handler_mask;
	static uint16 original_handler[2];
	static unsigned char installed_flag;
	static uint16 number_of_buttons;
	static uint16 mouseLastX;
	static uint16 mouseLastY;
};

class MouseHandler
{
public:
	uint16 slot;
	uint16 mask;

	MouseHandler(uint16);
	~MouseHandler(void);
	virtual void handle(int16, int16, int16, int16) = 0;
	void suspend(void);
	void resume(void);
	static MouseHandler *handlers[4];
};

#endif
