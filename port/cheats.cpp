/* cheats.cpp: whether the game's cheats are on, for the settings screen (f11menu.h, docs/CHEATS.md). In DOS it takes
   sixteen clicks in a corner with three keys held (ANIM.C, handleTracker), or a cheat of the usecode's. */
#include "PORTCPP.H"
#include "NPC.H"
#include "ITEMCACH.H"
#include "DISPATCH.H"
#include "GAMETIME.H"
#include "f11menu.h"

extern Avatar avatar;

int cheats_on(void)
{
	return avatar.canCheat != 0;
}

// A saved game has the switch in it, and a new game begins without: the row's choice outlives both.
static volatile unsigned char keepOn;

void cheats_set(int on)
{
	keepOn = on != 0;
	avatar.canCheat = keepOn;
}

void cheats_pass(void)
{
	if (keepOn)
		avatar.canCheat = 1;
}

// Where World::commandKeyboard would not come to the cheats.
const char *cheats_not_now(void)
{
	if (!Npc::npcData || !theAnimation || ItemCache::mapIn <= 0 || avatar.referent != 1)
		return "No game is on";
	if (avatar.inStasis || Dispatcher::baseSP > 0)
		return "Not now";
	return 0;
}
