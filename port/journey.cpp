/* journey.cpp: what the Hero's journey logs (journey.h). Where the Avatar is, what they carry, their hit
   points and statistics are looked at once a pass of the main loop and compared with the last look;
   the rest is told by the game's source. */
#include "PORTCPP.H"
#include "NPC.H"
#include "ITEMCACH.H"
#include "GAMETIME.H"
#include "TYPE.H"
#include "journey.h"

extern Avatar avatar;

#define TILE 7			// a tile is 128 units: what a floor tile of 4 by 4 covers
#define FAR_STEP 512	// more than any step or jump of one pass
#define CLIMB 16		// a change of height that is an entry without one of tile
#define MAX_CARRIED 600
#define REAGENT_FAMILY 9
#define MAX_DEPTH 12

struct Carried
{
	int32 id;
	int32 count;
};

struct Look
{
	int32 level, x, y, z, hp;
	int32 stat[3];			// strength, intelligence, dexterity
	unsigned char dead;
	Carried carried[MAX_CARRIED];
	int16 kinds;
};

static Look last, now;
static unsigned char begun, isNew;
static unsigned short speaker, partner;	// who spoke last, and with whom the conversation is
static int32 partnerUntil;
static int32 height;		// the last entry's

static void entry(const char *event, const Look &at, int32 a = 0, int32 b = 0)
{
	int v[8];
	v[0] = at.level;
	v[1] = at.x >> TILE;
	v[2] = at.y >> TILE;
	v[3] = height = at.z;
	v[4] = theAnimation ? theAnimation->f_40 / 30 : 0;
	v[5] = at.hp;
	v[6] = a;
	v[7] = b;
	journey_entry(event, v);
}

static void carry(Look &look, int32 id, int32 count)
{
	int16 i;
	for (i = 0; i < look.kinds; i++)
		if (look.carried[i].id == id)
		{
			look.carried[i].count += count;
			return;
		}
	if (look.kinds < MAX_CARRIED)
	{
		look.carried[look.kinds].id = id;
		look.carried[look.kinds++].count = count;
	}
}

// Reagents share two shapes, and a heap of one has other frames than a pinch: the first frame of its kind,
// as the usecode of shapes 395 and 398 names them.
static int16 reagentOf(int16 type, int16 frame)
{
	static const unsigned char living[] = {0, 6, 8, 9, 10, 13, 14, 16, 255};
	static const unsigned char mineral[] = {0, 2, 6, 10, 14, 18, 255};
	const unsigned char *k = type == 395 ? living : type == 398 ? mineral : 0;
	if (!k)
		return frame;
	while (k[1] <= frame)
		k++;
	return *k;
}

static void carriedBy(Look &look, unsigned short holder, int16 depth)
{
	unsigned short r = Item(holder).getContents();
	int16 most = 1000;
	while (r && most-- > 0)
	{
		Item item(r);
		int16 family = item.getFamily();
		int32 id = (unsigned short)item.getType();
		int32 count = 1;
		if (family == REAGENT_FAMILY)
			id |= (int32)reagentOf(item.getType(), item.getFrame()) << 16;
		if (family == REAGENT_FAMILY || family == QUAN_FAMILY)
			count = (unsigned short)item.getQuality();
		carry(look, id, count > 0 ? count : 1);
		if (family == CONTAINER_FAMILY && depth < MAX_DEPTH)
			carriedBy(look, r, depth + 1);
		r = item.getNext();
	}
}

// 0 while no map is loaded or the Avatar is on none.
static unsigned char take(Look &look)
{
	if (!Npc::npcData || !theAnimation || ItemCache::mapIn <= 0 || avatar.referent != 1)
		return 0;
	look.z = avatar.getZ();
	if (look.z >= 0xfb)
		return 0;
	look.level = ItemCache::mapIn;
	look.x = (unsigned short)avatar.getX();
	look.y = (unsigned short)avatar.getY();
	look.hp = avatar.getHp();
	look.stat[0] = avatar.getStr();
	look.stat[1] = avatar.getInt();
	look.stat[2] = avatar.getDex();
	look.dead = avatar.isDead();
	look.kinds = 0;
	carriedBy(look, avatar.referent, 0);
	return 1;
}

static int32 countOf(const Look &look, int32 id)
{
	int16 i;
	for (i = 0; i < look.kinds; i++)
		if (look.carried[i].id == id)
			return look.carried[i].count;
	return 0;
}

static int32 apart(int32 a, int32 b)
{
	return a > b ? a - b : b - a;
}

void port_journey_pass(void)
{
	int16 i;
	if (!journey_on())
	{
		begun = 0;		// turned off: when it is on again it goes on with a "start"
		return;
	}
	if (!take(now))
		return;
	if (!begun)
	{
		begun = 1;
		entry(isNew ? "new" : "start", now);
		isNew = 0;
		last = now;
		return;
	}
	if (now.level != last.level)
		entry("level", now);
	else if (apart(now.x, last.x) > FAR_STEP || apart(now.y, last.y) > FAR_STEP)
		entry("teleport", now);
	else if (now.x >> TILE != last.x >> TILE || now.y >> TILE != last.y >> TILE || apart(now.z, height) >= CLIMB)
		entry("step", now);
	for (i = 0; i < last.kinds; i++)
	{
		int32 less = last.carried[i].count - countOf(now, last.carried[i].id);
		if (less > 0)
			entry("lose", now, last.carried[i].id, less);
	}
	for (i = 0; i < now.kinds; i++)
	{
		int32 more = now.carried[i].count - countOf(last, now.carried[i].id);
		if (more > 0)
			entry("get", now, now.carried[i].id, more);
	}
	for (i = 0; i < 3; i++)
		if (now.stat[i] > last.stat[i])
			entry("stat", now, i + 1, now.stat[i]);
	if (now.hp < last.hp)
		entry("hurt", now, last.hp - now.hp);
	if (now.dead && !last.dead)
		entry("death", now);
	else if (!now.dead && last.dead)
		entry("resurrect", now);
	last = now;
}

void port_journey_new(void)
{
	isNew = 1;
}

void port_journey_saved(short slot)
{
	if (!journey_on() || !begun || slot < 0 || !take(now))
		return;
	entry("save", now, slot);
}

void port_journey_loaded(short slot)
{
	if (!journey_on())
	{
		isNew = slot == 0;
		return;
	}
	if (!take(now))
		return;
	begun = 1;
	isNew = 0;
	partner = speaker = 0;
	if (slot == 0)
		entry("new", now);
	else
		entry("restore", now, slot);
	last = now;
}

void port_journey_killed(unsigned short npc, unsigned short by)
{
	if (!journey_on() || !begun || by != 1 || npc == 1 || !take(now))
		return;
	entry("kill", now, (unsigned short)Item(npc).getType(), npc);
}

void port_journey_barked(unsigned short item)
{
	if (item > 1 && item < 256)
		speaker = item;
}

// A conversation is one entry, however many questions it has.
void port_journey_asked(void)
{
	int32 t;
	if (!journey_on() || !begun || !speaker || !take(now))
		return;
	t = theAnimation->f_40;
	if (speaker != partner || t > partnerUntil || t < partnerUntil - 60 * 30L)
		entry("talk", now, (unsigned short)Item(speaker).getType(), speaker);
	partner = speaker;
	partnerUntil = t + 60 * 30L;	// a minute's silence ends it
}

void port_journey_ending(void)
{
	// the main menu, which stops the clock, shows the ending again
	if (journey_on() && begun && theGameTime && theGameTime->pause != -1 && take(now))
		entry("ending", now);
}
