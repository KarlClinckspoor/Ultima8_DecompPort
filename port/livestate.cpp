/* livestate.cpp: the live view's look at the game (live.h), once a pass of the main loop, and what it changes when
   the editor asks: where the Avatar is, and items.

   Looking takes no memory from the game's heap, no random number, and nothing of the clock, the keys or the
   mouse, so a replay is the same with an editor watching. */
#include "PORTCPP.H"
#include "NPC.H"
#include "ITEMCACH.H"
#include "GAMETIME.H"
#include "CAMERA.H"
#include "FLAG.H"
#include "CONTAIN.H"
#include "DISPATCH.H"
#include "TYPE.H"
#include "WORLD.H"
#include "KERNEL.H"
#include "UPROCESS.H"
#include "BARK.H"
#include "live.h"
#include "drive.h"
#include "debug.h"
#include "f11menu.h"

extern Avatar avatar;

static unsigned char inPlay(void)
{
	return Npc::npcData && theAnimation && ItemCache::mapIn > 0 && avatar.referent == 1;
}

// What ITEMCACH.DAT holds, in its order (ItemCache::save): the arrays, then the lists; and the flags. The
// link copies it at once.
static void sendState(void)
{
#define ARRAY(name) {ItemData::name, sizeof(*ItemData::name) * MAX_ITEMS}
#define LIST(name) {&ItemCache::name, sizeof(ItemCache::name)}
	const LivePart parts[] =
	{
		ARRAY(xArray), ARRAY(yArray), ARRAY(zArray), ARRAY(typeArray), ARRAY(frameArray),
		ARRAY(statusArray), ARRAY(qArray), ARRAY(npcNumArray), ARRAY(mapNumArray), ARRAY(nextArray),
		LIST(mapIn), LIST(regionsIn),
		{ItemCache::regionStartHash, 64 * 64 * 2}, {ItemCache::itemCount, 64 * 64 * 2},
		LIST(freeCount), LIST(freeNpcCount), LIST(firstFree), LIST(firstFreeNpc),
		LIST(lastFree), LIST(lastFreeNpc), LIST(etherealTop), LIST(etherealCount),
		{GlobalFlag::bits, 1024}
	};
#undef ARRAY
#undef LIST
	live_state(parts, sizeof parts / sizeof *parts);
}

static void sendPeople(void)
{
	static unsigned short all[256 * LIVE_PERSON];
	unsigned short *v = all;
	int r;

	for (r = 1; r < 256; r++)
		if (ItemData::zArray[r] < 0xfb && ItemData::mapNumArray[r] == ItemCache::mapIn && !(ItemData::statusArray[r] & CONTAINED))
		{
			Item it(r);

			*v++ = r;
			*v++ = ItemData::xArray[r];
			*v++ = ItemData::yArray[r];
			*v++ = ItemData::zArray[r];
			*v++ = ItemData::typeArray[r];
			*v++ = it.getFrame();
			*v++ = ItemData::statusArray[r];
		}
	live_people(all, (v - all) / LIVE_PERSON);
}

static void speech(NewGump *of)
{
	NewGump *kid = 0;

	while (of->newGumpList.traverse((DoubleLink *&)kid))
	{
		if (BarkGump *b = dynamic_cast<BarkGump *>(kid))
			if (b->text && b->offset != 0xffff && b->offset < b->textLength)
				live_speech(b->item, b->text + b->offset);	// the page in sight
		speech(kid);
	}
}

// Each usecode process: the class whose code it is in (its own, or one it called), how far, and its item.
static void sendScripts(void)
{
	int pid;
	unsigned short unit, offset;

	for (pid = 3; pid < Kernel::maxProcesses; pid++)
		if (UnkProcess *p = dynamic_cast<UnkProcess *>(Kernel::getProcess(pid)))
			if (!p->finished && port_script_place(p->routine.ip, &unit, &offset))
				live_script(unit, offset, port_script_item(p), pid);
	if (Dispatcher::base[0])
		speech(Dispatcher::base[0]);
	live_told();
}

static void look(void)
{
	int v[LIVE_FIELDS];

	if (!live_on() || !inPlay())
		return;
	if (live_due(LIVE_WHERE))
	{
		v[0] = ItemCache::mapIn;
		v[1] = (unsigned short)avatar.getX();
		v[2] = (unsigned short)avatar.getY();
		v[3] = avatar.getZ();
		v[4] = Camera::getX();
		v[5] = Camera::getY();
		v[6] = Camera::getZ();
		v[7] = theAnimation->f_40 / 30;
		v[9] = avatar.isDead() != 0;
		v[8] = !avatar.inStasis && !v[9];
		live_where(v);
	}
	// The state's characters have their whole frames beside them, of the same moment.
	if (live_due(LIVE_STATE))
	{
		sendPeople();
		sendState();
	}
	else if (live_due(LIVE_PEOPLE))
	{
		sendPeople();
		sendScripts();
	}
}

void port_live_pass(void)
{
	editor_pass();
	cheats_pass();
	if (!live_started())
		return;
	drive_pass();
	debug_pass();
	live_commands();
	look();
}

void port_live_now(void)
{
	live_fresh();
	look();		// the state
	look();		// the scripts
}

static const char *notNow(void)
{
	if (!inPlay())
		return "no game is on";
	if (avatar.isDead())
		return "the Avatar is dead";
	if (avatar.inStasis)
		return "the Avatar cannot act now";
	if (theGameTime->isPaused())
		return "the game is paused";
	return 0;
}

static unsigned char onMap(int x, int y, int z)
{
	return x >= 0 && x <= 0x7fff && y >= 0 && y <= 0x7fff && z >= 0 && z < 250;
}

// As the cheat menu's teleport (WORLD.C), at a moment when no process is running.
const char *live_goto(int map, int x, int y, int z)
{
	if (map < 1 || map > 254 || !onMap(x, y, z))
		return "no such place";
	if (const char *why = notNow())
		return why;
	// Onto another map as the game's TeleporterProcess goes (EGG.C): in two steps, which end the waking that
	// the Avatar's cachein plays at the game's start, and then with their control back (SuspendAvatar), which
	// that waking had taken. They had it before: see above.
	if (map != ItemCache::mapIn)
	{
		avatar.teleport(0, 0, 0, (unsigned char)map);
		avatar.teleport((unsigned short)x, (unsigned short)y, (unsigned char)z, (unsigned char)map);
		avatar.inStasis = 0;
	}
	else
		avatar.teleport((unsigned short)x, (unsigned short)y, (unsigned char)z, (unsigned char)map);
	return 0;
}

const char *live_goto_key(int map, int x, int y, int z)
{
	if (map < 1 || map > 254 || !onMap(x, y, z))
		return "no such place";
	if (const char *why = notNow())
		return why;
	World *world = dynamic_cast<World *>(Dispatcher::base[0]);
	if (!world || world->flags || Dispatcher::baseSP > 0)
		return "the game is busy";	// World::commandKeyboard would not hear the key
	u8_goto_key(map, x, y, z);
	return 0;
}

// The player has a thing in hand (World::startDragging): its slot, and the likeness left in its place, are the
// drag's until it ends.
static unsigned char dragging(void)
{
	NewGump *kid = 0;
	while (Dispatcher::base[0]->newGumpList.traverse((DoubleLink *&)kid))
		if (World *world = dynamic_cast<World *>(kid))
			return world->f_60 != 0;
	return 0;
}

static unsigned char stillThere(int slot, int shape)
{
	return slot > 0 && slot < MAX_ITEMS && ItemData::zArray[slot] < 0xfb && ItemData::typeArray[slot] == shape
		&& !(ItemData::statusArray[slot] & ETHEREAL);
}

// What a thing given to the holder goes in: a character's backpack, else the holder itself; 0 for none.
static Referent bagOf(int holder)
{
	if (holder >= 256)
		return Item(holder).getFamily() == CONTAINER_FAMILY ? holder : 0;
	return Npc(holder).getEquip(6);
}

// At the same moment as live_goto, by the functions a drag and a usecode's create use, so that lists, windows and
// processes follow. Nothing asks whether the place is free: the editor's user put it there. What lies on an item
// moved or taken away falls, as when the player takes it.
const char *live_item(LiveItem *it)
{
	const int OWN_BITS = OWNED | INVISIBLE | FLIPPED;		// what a new item may have of status
	const char *why = notNow();
	Referent bag = 0;

	if (why)
		return why;
	if (Dispatcher::baseSP > 0 || dragging())
		return "the player is busy with something";
	if (it->what == LIVE_MOVE || it->what == LIVE_INTO || it->what == LIVE_REMOVE)
	{
		if (it->slot < 256)
			return "characters are not moved this way";
		if (!stillThere(it->slot, it->shape))
			return "the item is no longer there";
	}
	else
	{
		if (it->shape < 1 || it->shape >= NUM_TYPES)
			return "no such shape";
		int family = GlobalTypes.typeFlags[it->shape].family;
		if (family == GLOBEGG_FAMILY || family == UNKEGG_FAMILY || family == TELEPORTEGG_FAMILY || family == MONSTEREGG_FAMILY)
			return "eggs are only put in the edited game";
		if (ItemCache::countFreeNodes() < 64 || ItemCache::freeCount < 64)
			return "the game has no room for more items";
	}
	if (it->what == LIVE_MOVE || it->what == LIVE_MAKE)
	{
		if (!onMap(it->x, it->y, it->z))
			return "no such place";
	}
	else if (it->what != LIVE_REMOVE)
	{
		if (!stillThere(it->holder, it->holder_shape))
			return "what it goes in is no longer there";
		bag = bagOf(it->holder);
		if (!bag)
			return it->holder < 256 ? "they have no backpack" : "nothing can be put in that";
	}

	Item item(it->slot);
	switch (it->what)
	{
	case LIVE_MOVE:
		if (!(item.getStatus() & CONTAINED))
			item.grab();
		item.move((unsigned short)it->x, (unsigned short)it->y, (unsigned char)it->z);
		break;
	case LIVE_INTO:
	{
		if (!Container(bag).can_hold(item.referent))
			return "it does not fit in there";
		if (!(item.getStatus() & CONTAINED))
			item.grab();
		item.legal_move(bag, 0);
		break;
	}
	case LIVE_MAKE:
	case LIVE_MAKEIN:
	{
		int family = GlobalTypes.typeFlags[it->shape].family;
		if (it->what == LIVE_MAKEIN && !Container(bag).can_hold((unsigned short)it->shape,
			(short)(family == QUAN_FAMILY || family == REAGENT_FAMILY ? it->quality : 1)))
			return "it does not fit in there";
		item.create((Type)it->shape, (Frame)it->frame);
		item.orStatus((short)(it->status & OWN_BITS));
		if (family != CONTAINER_FAMILY)
			item.setQ((uint16)it->quality);
		item.setNpcArray((short)it->npc);
		item.setMapArray((short)it->map);
		if (it->what == LIVE_MAKE)
			item.pop((unsigned short)it->x, (unsigned short)it->y, (unsigned char)it->z);
		else
			item.pop(bag);
		break;
	}
	case LIVE_REMOVE:
	{
		// Some things cannot be lost: the game is not saved after one is destroyed (ItemCache::destroy). Here
		// it is the user's wish.
		unsigned char cantSave = avatar.f_3b;
		if (!(item.getStatus() & CONTAINED))
			item.grab();
		if (item.getStatus() & CONTAINER_GUMP_OPEN)
			item.closeGump();
		item.destroyContents();
		item.destroy();
		avatar.f_3b = cantSave;
		break;
	}
	}
	it->slot = item.referent;
	return 0;
}

/* What the player sees on the Avatar's own page, for a script that plays: when to drink. Nothing is changed. */
int live_hits(int who, int *guarded)
{
	*guarded = 0;
	if (!Npc::npcData || who < 1 || who > 255)
		return -1;
	Npc npc(who);
	*guarded = npc.isInvincible() || npc.isImmortal();
	return npc.getHp();
}
