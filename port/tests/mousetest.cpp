/* mousetest.cpp: a test of the mouse driver (port/mousedrv.cpp) without the game: tools/porttest.py
   builds and runs it. */
extern "C" {
#include "port.h"
#include "platform/plat.h"
}
#include "mousedrv.h"

#undef main
#undef printf

static int failures, checks, rows;

#define CHECK(x) (checks++, (x) ? (void)0 : (void)(failures++, printf("mousetest: line %d: %s\n", __LINE__, #x)))

uint16_t port_es;
extern "C" int vga_text_rows(void) { return rows; }
extern "C" void vga_text_pointer(int, uint16_t, uint16_t) {}
extern "C" void port_log(const char *, ...) {}

static uint16_t b, x, y;

static void event(int px, int py, unsigned held)
{
	PlatPointer p;

	memset(&p, 0, sizeof p);
	p.absolute = 1;
	p.x = (float)px;
	p.y = (float)py;
	p.buttons = held;
	mouse_event(&p);
}

static int poll(int buttons, int px, int py)
{
	mouse_poll(&b, &x, &y);
	return b == buttons && x == px * 2 && y == py;
}

static void now(void)
{
	uint16_t ax = 3;

	b = x = y = 0;
	mouse_int33(&ax, &b, &x, &y);
}

int main(void)
{
	int i, presses = 0, last = 0;

	event(10, 20, 0);
	CHECK(poll(0, 10, 20));

	/* ten clicks at once: a press and a release each, a change a poll, where each was made */
	for (i = 0; i < 10; i++) {
		event(100 + i, 50, 1);
		event(100 + i, 51, 0);
	}
	event(200, 60, 0);
	for (i = 0; i < 10; i++) {
		CHECK(poll(1, 100 + i, 50));
		presses += b && !last;
		last = b;
		CHECK(poll(0, 100 + i, 51));
		last = b;
	}
	CHECK(presses == 10);
	CHECK(poll(0, 200, 60));

	/* int 33h tells how the mouse is now, and takes no change from the poll */
	event(30, 30, 2);
	event(40, 30, 0);
	now();
	CHECK(b == 0 && x == 80);
	CHECK(poll(2, 30, 30));
	CHECK(poll(0, 40, 30));

	/* too many: the poll ends at how the mouse is */
	for (i = 0; i < 201; i++)
		event(50, 50, !(i & 1));
	for (i = 0; i < 300; i++)
		mouse_poll(&b, &x, &y);
	CHECK(b == 1 && x == 100);
	event(50, 50, 0);
	CHECK(poll(0, 50, 50));

	/* a new mode: the changes made on the other screen are gone, the buttons are as they are */
	event(50, 50, 1);
	rows = 50;
	mouse_poll(&b, &x, &y);
	CHECK(b == 1);
	mouse_poll(&b, &x, &y);
	CHECK(b == 1);
	printf("mousetest: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}
