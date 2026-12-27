/* livestate.cpp: the live view's look at the game (live.h), once a pass of the main loop, and the one thing it
   changes, where the Avatar is.

   Looking takes no memory from the game's heap, no random number, and nothing of the clock, the keys or the
   mouse, so a replay is the same with an editor watching. */
#include "PORTCPP.H"
#include "NPC.H"
#include "ITEMCACH.H"
#include "GAMETIME.H"
#include "CAMERA.H"
#include "FLAG.H"
#include "live.h"
#include "drive.h"

extern Avatar avatar;

static unsigned char playing(void)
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

void port_live_pass(void)
{
	int v[LIVE_FIELDS];

	if (!live_started())
		return;
	drive_pass();
	live_commands();
	if (!live_on() || !playing())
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
	if (live_due(LIVE_STATE))
		sendState();
}

// As the cheat menu's teleport (WORLD.C), at a moment when no process is running.
const char *live_goto(int map, int x, int y, int z)
{
	if (map < 1 || map > 254 || x < 0 || x > 0x7fff || y < 0 || y > 0x7fff || z < 0 || z >= 250)
		return "no such place";
	if (!playing())
		return "no game is on";
	if (avatar.isDead())
		return "the Avatar is dead";
	if (avatar.inStasis)
		return "the Avatar cannot act now";
	if (theGameTime->isPaused())
		return "the game is paused";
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
