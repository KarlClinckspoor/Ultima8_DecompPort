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
   pixels, which only scale the hardware's motion: accepted, nothing to apply), 14h (swap the
   event handler: the port has none, as the replay build installs none), and in text mode 1, 2 and
   0Ah (show, hide and shape the pointer that the driver draws itself).

   In text mode (BASECAM.C's textVideoMode: the cheat menu, the hardware test, the debugger) the
   range is 8 units a character, 640 by 400 for 50 rows, as a driver sets it when the mode changes;
   the position keeps its place on the screen.

   DOS's driver called the game for every press and release (NEWHOOK.ASM's mouseHook). Here the
   dispatcher compares one poll with the next, so a press and its release between two polls would
   cancel out: each change of the buttons waits in a queue, with its position, and a poll takes one
   (mouse_poll). */
extern "C" {
#include "port.h"
#include "platform/plat.h"
}
#include "mousedrv.h"

/* the position, x high and y low, as the driver reports it before the box: the host's pointer
   or the game's own move, whichever came last */
static unsigned pos = 320u << 16 | 100u;
static unsigned buttons;
static float frac_x, frac_y;            /* the backend's: captured motion's fractions */

/* the changes of the buttons that no poll has taken, oldest first; the lock keeps them, pos and
   buttons together for a poll. A full queue drops the newest: what the mouse is now follows it. */
enum { CHANGES = 64 };
static struct { unsigned pos, buttons; } changes[CHANGES];
static unsigned first_change, waiting;
static char change_lock;

static void take_lock(void) { while (__atomic_test_and_set(&change_lock, __ATOMIC_ACQUIRE)) ; }
static void give_lock(void) { __atomic_clear(&change_lock, __ATOMIC_RELEASE); }

/* the box, the game's thread's own */
static int16_t min_x = 0, max_x = 639, min_y = 0, max_y = 199;

/* the text rows the range is for (0: mode 13h), and the text pointer: shown at 0 */
static int range_rows;
static int hidden = -1;
static uint16_t and_mask = 0xFFFF, xor_mask = 0x7700;

static int max_line(int rows) { return rows ? rows * 8 - 1 : 199; }

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static unsigned pack(int x, int y) { return (unsigned)clampi(x, 0, 639) << 16 | (unsigned)clampi(y, 0, max_line(vga_text_rows())); }
static unsigned get(unsigned *v) { return __atomic_load_n(v, __ATOMIC_ACQUIRE); }
static void put(unsigned *v, unsigned x) { __atomic_store_n(v, x, __ATOMIC_RELEASE); }

/* the pointer goes to the picture (vga.c); from either thread */
static void show_pointer(void)
{
	unsigned p = get(&pos);
	int on = vga_text_rows() && __atomic_load_n(&hidden, __ATOMIC_ACQUIRE) == 0;

	vga_text_pointer(on ? (int)((p & 0xFFFF) / 8 * 80 + (p >> 16) / 8) : -1, and_mask, xor_mask);
}

/* the mode has changed: the whole of the new range, the pointer hidden */
static void follow_mode(void)
{
	int rows = vga_text_rows();
	unsigned p;

	if (rows == range_rows)
		return;
	take_lock();                        /* the changes were at places on the other screen */
	waiting = 0;
	p = get(&pos);
	put(&pos, pack((int)(p >> 16), (int)(p & 0xFFFF) * (max_line(rows) + 1) / (max_line(range_rows) + 1)));
	give_lock();
	if (!rows != !range_rows)
		__atomic_store_n(&hidden, -1, __ATOMIC_RELEASE);
	range_rows = rows;
	min_x = 0; max_x = 639; min_y = 0; max_y = (int16_t)max_line(rows);
}

extern "C" void mouse_event(const PlatPointer *ev)
{
	/* a pixel of the picture in the driver's units: mode 13h's are 2 by 1, a text one's 1 by 1 for
	   50 rows and 1 by a half for 25 */
	int rows = vga_text_rows();
	float across = rows ? 1.0f : 2.0f, down = rows ? (float)rows / 50.0f : 1.0f;

	take_lock();
	if (ev->absolute)
		put(&pos, pack((int)(ev->x * across), (int)(ev->y * down)));
	else {
		unsigned p = get(&pos);
		float mx = ev->dx * across + frac_x, my = ev->dy * down + frac_y;
		int ix = (int)mx, iy = (int)my;
		frac_x = mx - (float)ix;
		frac_y = my - (float)iy;
		/* a move of the game's own between the load and the store is lost to the motion, as a
		   driver's interrupt would have overtaken it */
		put(&pos, pack((int)(p >> 16) + ix, (int)(p & 0xFFFF) + iy));
	}
	if ((ev->buttons & 3) != get(&buttons) && waiting < CHANGES) {
		unsigned at = (first_change + waiting++) % CHANGES;

		changes[at].pos = get(&pos);
		changes[at].buttons = ev->buttons & 3;
	}
	put(&buttons, ev->buttons & 3);
	give_lock();
	show_pointer();
}

static void bounds(int16_t *lo, int16_t *hi, uint16_t a, uint16_t b)
{
	int16_t x = (int16_t)a, y = (int16_t)b;

	*lo = x < y ? x : y;
	*hi = x < y ? y : x;
}

extern "C" void mouse_poll(uint16_t *b, uint16_t *x, uint16_t *y)
{
	unsigned p, held;

	follow_mode();
	take_lock();
	if (waiting) {
		p = changes[first_change].pos;
		held = changes[first_change].buttons;
		first_change = (first_change + 1) % CHANGES;
		waiting--;
	} else {
		p = get(&pos);
		held = get(&buttons);
	}
	give_lock();
	*b = (uint16_t)held;
	*x = (uint16_t)clampi((int)(p >> 16), min_x, max_x);
	*y = (uint16_t)clampi((int)(p & 0xFFFF), min_y, max_y);
}

/* int 33h: AX the function; its results in the registers, as the driver gave them. 0 for a
   function the port does not have. */
extern "C" int mouse_int33(uint16_t *ax, uint16_t *bx, uint16_t *cx, uint16_t *dx)
{
	unsigned p;

	follow_mode();
	switch (*ax) {
	case 0x00:                          /* reset: the centre, the whole screen */
		min_x = 0; max_x = 639; min_y = 0; max_y = (int16_t)max_line(range_rows);
		put(&pos, pack(320, (max_y + 1) / 2));
		__atomic_store_n(&hidden, -1, __ATOMIC_RELEASE);
		show_pointer();
		*ax = 0xFFFF;
		*bx = 2;
		return 1;
	case 0x01:                          /* show the text pointer */
		if (hidden < 0)
			__atomic_add_fetch(&hidden, 1, __ATOMIC_ACQ_REL);
		show_pointer();
		return 1;
	case 0x02:                          /* hide it, as many times as it is to be shown again */
		__atomic_sub_fetch(&hidden, 1, __ATOMIC_ACQ_REL);
		show_pointer();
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
	case 0x0A:                          /* the text pointer's masks (BX 1, the hardware's cursor, is not used) */
		and_mask = *cx;
		xor_mask = *dx;
		show_pointer();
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
