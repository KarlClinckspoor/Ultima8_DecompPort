/* mousedrv.cpp: the DOS mouse driver under int 33h, as Ultima 8 uses it, for Exhume's port (port.h:
   the driver is the project's, since it needs to know how the game reads the mouse). Its state is
   built from the platform's pointer events (mouse_event, on the backend's thread) and read by the
   game's thread through mouse_int33 (EVENT/CMOUSE.C's calls, port/cmouse.cpp; DISPATCH.C's read
   behind the MOUSE hook, port/u8reads.cpp; HARDWARE.C's check, port/hardware.cpp).

   Ultima 8 reads the position (function 3) and draws its own cursor there, so the position is the
   host pointer's: in mode 13h the driver's range is 640 by 200, x doubled. The game confines it to
   a box (functions 7 and 8; CMOUSE.C's freeze shrinks the box to a point to pin it) and moves it
   (function 4); a move of its own holds until the host's pointer moves. Captured (the pointer lock
   option), the host's motion moves the position, a game pixel a host pixel at the window's scale.

   The functions it calls: 0 (reset: there, two buttons), 3, 4, 7, 8, 0Fh (the mickeys per 8
   pixels, which only scale the hardware's motion: accepted, nothing to apply) and 14h (swap the
   event handler: the port has none, as the replay build installs none). */
extern "C" {
#include "port.h"
#include "platform/plat.h"
}

/* the position, x high and y low, as the driver reports it before the box: the host's pointer
   or the game's own move, whichever came last */
static unsigned pos = 320u << 16 | 100u;
static unsigned buttons;
static float frac_x, frac_y;            /* the backend's: captured motion's fractions */

/* the box, the game's thread's own */
static int16_t min_x = 0, max_x = 639, min_y = 0, max_y = 199;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static unsigned pack(int x, int y) { return (unsigned)clampi(x, 0, 639) << 16 | (unsigned)clampi(y, 0, 199); }
static unsigned get(unsigned *v) { return __atomic_load_n(v, __ATOMIC_ACQUIRE); }
static void put(unsigned *v, unsigned x) { __atomic_store_n(v, x, __ATOMIC_RELEASE); }

extern "C" void mouse_event(const PlatPointer *ev)
{
	if (ev->absolute)
		put(&pos, pack((int)(ev->x * 2.0f), (int)ev->y));
	else {
		unsigned p = get(&pos);
		float mx = ev->dx + frac_x, my = ev->dy + frac_y;
		int ix = (int)mx, iy = (int)my;
		frac_x = mx - (float)ix;
		frac_y = my - (float)iy;
		/* a move of the game's own between the load and the store is lost to the motion, as a
		   driver's interrupt would have overtaken it */
		put(&pos, pack((int)(p >> 16) + ix * 2, (int)(p & 0xFFFF) + iy));
	}
	put(&buttons, ev->buttons & 3);
}

static void bounds(int16_t *lo, int16_t *hi, uint16_t a, uint16_t b)
{
	int16_t x = (int16_t)a, y = (int16_t)b;

	*lo = x < y ? x : y;
	*hi = x < y ? y : x;
}

/* int 33h: AX the function; its results in the registers, as the driver gave them. 0 for a
   function the port does not have. */
extern "C" int mouse_int33(uint16_t *ax, uint16_t *bx, uint16_t *cx, uint16_t *dx)
{
	unsigned p;

	switch (*ax) {
	case 0x00:                          /* reset: the centre, the whole screen */
		min_x = 0; max_x = 639; min_y = 0; max_y = 199;
		put(&pos, pack(320, 100));
		*ax = 0xFFFF;
		*bx = 2;
		return 1;
	case 0x03:                          /* buttons and position, inside the box */
		p = get(&pos);
		*bx = (uint16_t)get(&buttons);
		*cx = (uint16_t)clampi((int)(p >> 16), min_x, max_x);
		*dx = (uint16_t)clampi((int)(p & 0xFFFF), min_y, max_y);
		return 1;
	case 0x04:                          /* set the position */
		put(&pos, pack(clampi((int16_t)*cx, min_x, max_x), clampi((int16_t)*dx, min_y, max_y)));
		return 1;
	case 0x07:                          /* the box across */
		bounds(&min_x, &max_x, *cx, *dx);
		return 1;
	case 0x08:                          /* the box down */
		bounds(&min_y, &max_y, *cx, *dx);
		return 1;
	case 0x0F:                          /* mickeys per 8 pixels */
		return 1;
	case 0x14:                          /* swap the event handler: none was installed */
		*cx = 0;
		*dx = 0;
		_ES = 0;
		return 1;
	default:
		port_log("int 33h function %04Xh not emulated\n", *ax);
		return 0;
	}
}
