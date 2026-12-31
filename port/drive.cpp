/* drive.cpp: the test's hands and eyes (drive.h, docs/LIVE-VIEW.md). It changes nothing of the game itself. */
#include <stdio.h>
#include <string.h>
#include "PORTCPP.H"
#include "NPC.H"
#include "ITEMCACH.H"
#include "BARK.H"
#include "CONTGUMP.H"
#include "TARGGUMP.H"
#include "SLIDER.H"
#include "DISPATCH.H"
#include "DLIST.H"
#include "WORLD.H"
#include "CAMERA.H"
#include "U8DISPAT.H"
#include "live.h"
#include "drive.h"
#include "f11menu.h"
extern "C" {
#include "port.h"
#include "platform/plat.h"
#include "sys/cheat.h"
}

extern Avatar avatar;
void save(short slot);		// INIT.C: what the diary calls
void load(short slot);

static char text[16000];
static int length;

static void add(const char *fmt, const char *kind, const Rect &r, int ref, const char *s)
{
	if (length < (int)sizeof text - 600)
		length += snprintf(text + length, sizeof text - length, fmt, kind, r.f_00, r.f_02, r.f_04, r.f_06, ref, s ? s : "");
}

// KIND X1 Y1 X2 Y2 ITEM TEXT, a line each, the topmost last
static void gumps(NewGump *of)
{
	NewGump *kid = 0;
	while (of->newGumpList.traverse((DoubleLink *&)kid))
	{
		if (kid->visibilityStack & 1)		// out of sight, as an open container's while its item is moved
			continue;
		Rect r;
		r = kid->rect;
		int w = r.f_04 - r.f_00, h = r.f_06 - r.f_02;
		r.f_00 = kid->get_dx();
		r.f_02 = kid->get_dy();
		r.f_04 = r.f_00 + w;
		r.f_06 = r.f_02 + h;
		const char *kind = "gump", *s = 0;
		int ref = 0;
		if (InputElementGump *e = dynamic_cast<InputElementGump *>(kid)) { kind = "answer"; s = e->text; }
		else if (dynamic_cast<InputGump *>(kid)) kind = "ask";
		else if (BarkGump *b = dynamic_cast<BarkGump *>(kid)) { kind = "bark"; s = b->text; ref = b->item; }
		else if (ContainerGump *c = dynamic_cast<ContainerGump *>(kid)) { kind = "container"; ref = c->containerItem.referent; }
		else if (ContainerGumpBox *c = dynamic_cast<ContainerGumpBox *>(kid)) { kind = "inside"; ref = c->referent; }
		else if (dynamic_cast<TargetGump *>(kid)) kind = "target";
		else if (dynamic_cast<SliderGump *>(kid)) kind = "slider";
		else if (dynamic_cast<World *>(kid)) kind = "world";
		add("%s %d %d %d %d %d %s\n", kind, r, ref, s);
		gumps(kid);
	}
}

// Where a click would be on the item: of the pixels that are, the one nearest their middle
static int find(int ref, int *px, int *py)
{
	static unsigned char hit[200][320];
	long sx = 0, sy = 0, n = 0, best = 0x7fffffff;
	for (int y = 0; y < 200; y++)
		for (int x = 0; x < 320; x++)
		{
			Item item;
			hit[y][x] = 0;
			Event at((EventType)2, x, y, 0, 0, 0, 0);
			NewGump *gump = Dispatcher::base[0]->findTargetedGump(at);
			if (!gump || !(dynamic_cast<World *>(gump) || dynamic_cast<ContainerGumpBox *>(gump)))
				continue;
			if (item.findTarget(x, y) && item.referent == ref)
				hit[y][x] = 1, sx += x, sy += y, n++;
		}
	if (!n)
		return 0;
	for (int y = 0; y < 200; y++)
		for (int x = 0; x < 320; x++)
			if (hit[y][x])
			{
				long dx = x - sx / n, dy = y - sy / n, d = dx * dx + dy * dy;
				if (d < best)
					best = d, *px = x, *py = y;
			}
	return (int)n;
}

static void pointer(int x, int y, unsigned held)
{
	PlatPointer p;
	memset(&p, 0, sizeof p);
	p.x = (float)x;
	p.y = (float)y;
	p.absolute = 1;
	p.buttons = held;
	mouse_event(&p);
}

int drive_command(const char *line, char *why, int size)
{
	int16 a, b, c;		// the game's sscanf stores a %d in 16 bits, as Borland's did (u8compat.h)
	int px = -1, py = -1;
	char kind[8];

	if (sscanf(line, "%7s", kind) != 1 || !(!strcmp(kind, "mouse") || !strcmp(kind, "key") || !strcmp(kind, "gumps") || !strcmp(kind, "find") || !strcmp(kind, "shot") || !strcmp(kind, "save") || !strcmp(kind, "load")))
		return 0;
	if (!cheat_allowed())
		snprintf(why, size, "refused %s is a test's, without EXHUME_TEST_CHEATS=1", kind);
	else if (sscanf(line, "mouse %d %d %d", &a, &b, &c) == 3)
	{
		pointer(a, b, (unsigned)c & 3);
		snprintf(why, size, "done mouse");
	}
	else if (sscanf(line, "key %d %d", &a, &b) == 2)		// a set-1 scan code, +256 after E0; 1 down, 0 up
	{
		if (a & 256)
			kbd_byte(0xE0);
		kbd_byte((uint8_t)((a & 0x7F) | (b ? 0 : 0x80)));
		snprintf(why, size, "done key");
	}
	else if (!strcmp(kind, "gumps"))
	{
		length = 0;
		for (int i = 0; i <= Dispatcher::baseSP; i++)
		{
			if (i)
				length += snprintf(text + length, sizeof text - length, "modal\n");
			gumps(Dispatcher::base[i]);
		}
		if (ContainerGumpBox::targetModeHack)		// a script waits for a target (World::getTarget)
			length += snprintf(text + length, sizeof text - length, "target 0 0 319 199 0 \n");
		live_text('G', text, length);
		snprintf(why, size, "done gumps");
	}
	else if (sscanf(line, "find %d", &a) == 1)
	{
		int n = Dispatcher::base && Npc::npcData && ItemCache::mapIn > 0 ? find(a, &px, &py) : 0;
		snprintf(why, size, "found %d %d %d %d", a, px, py, n);
	}
	else if (!strcmp(kind, "shot") && line[4] == ' ')
	{
		static unsigned char pixels[640 * 480], rgb[768];
		int w, h;
		vga_scanout_now(pixels, &w, &h, rgb);
		snprintf(why, size, "%s shot", plat_write_png(line + 5, pixels, w, h, rgb) ? "refused" : "done");
	}
	else if (sscanf(line, "save %d", &a) == 1 || sscanf(line, "load %d", &a) == 1)
	{
		if (drive_nested || Dispatcher::baseSP > 0 || avatar.isDead() && *kind == 's' || !theCameraProcess || !(theCameraProcess->flags & theU8Dispatcher->flags & PROC_DAEMON))	// the title (PREAMBLE.C)
			snprintf(why, size, "refused %s now", kind);
		else
		{
			if (*kind == 's')
				save(a);
			else
				load(a);
			snprintf(why, size, "done %s", kind);
		}
	}
	else
		snprintf(why, size, "refused %.60s is not well formed", line);
	return 1;
}

int drive_nested;
static uint64_t lastPass;

void drive_pass(void)
{
	lastPass = plat_counter();
}

void port_drive_modal(void)
{
	editor_pass();
	if (!live_started() || drive_nested || plat_counter() - lastPass < plat_counter_hz() / 10)
		return;
	drive_nested = 1;
	live_commands();
	drive_nested = 0;
}
