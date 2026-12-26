/* savecheck.cpp: whether a saved game can be loaded. It replaces nothing: DOS loads what it finds.

   U8SAVE.nnn is "Ultima 8 SaveGame File." and its 0, a count, and for each file the length of its name
   with its 0, the name, its size and its bytes: the files of GAMEDAT, which a load deletes before it
   writes these. The game then reads each into memory of a fixed size and follows the item numbers it
   finds. A save cut short by a full disk, or damaged, would take the game in progress with it and stop
   the game, at each start from then on. So all that is looked at first, in memory of the host's own,
   by the host's own calls: port_check_gamedat runs before the game has any.

   What every one of a hundred and more real saves has is asked for, and no more. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "savecheck.h"
extern "C" {
#include "platform/plat.h"
}
/* the host's own, by host names */
#undef malloc
#undef free
#undef fopen
#undef fclose
#undef fread
#undef fseek
#undef ftell
#undef rename
#undef remove

#define SAVE_ID "Ultima 8 SaveGame File."

enum { ITEMS = 9216, FLAGS = 1024, NPCS = 12621, AVATAR = 77, REGIONS_RECORD = 16410, ITEM_BYTES = ITEMS * 16,
	FLEX_COUNT = 0x54, FLEX_INDEX = 0x80, LARGEST = 64 << 20 };

static uint32_t u16(const unsigned char *p) { return p[0] | p[1] << 8; }
static uint32_t u32(const unsigned char *p) { return u16(p) | u16(p + 2) << 16; }

/* The record of a flex file, or 0 when it does not lie in it. */
static const unsigned char *record(const unsigned char *b, uint32_t n, uint32_t i, uint32_t *size)
{
	uint32_t at;

	if (n < FLEX_INDEX || i >= u32(b + FLEX_COUNT) || u32(b + FLEX_COUNT) > (n - FLEX_INDEX) / 8)
		return 0;
	at = u32(b + FLEX_INDEX + i * 8);
	*size = u32(b + FLEX_INDEX + i * 8 + 4);
	return *size == 0 ? b : at <= n && *size <= n - at ? b + at : 0;
}

/* ITEMCACH.DAT: each item's next is an item, and no list goes round. */
static const char *items(const unsigned char *b, uint32_t n)
{
	static unsigned char seen[ITEMS];
	uint32_t size, i, at, k;
	const unsigned char *next, *r = record(b, n, 0, &size);

	if (!r || size != ITEM_BYTES)
		return "its list of items is cut short";
	next = r + ITEMS * 14;
	r += ITEMS * 8;		/* the status; bit 3, inside another item, whose number is then its x */
	for (i = 0; i < ITEMS; i++)
		if (u16(next + i * 2) >= ITEMS || (u16(r + i * 2) & 8 && u16(r - ITEMS * 8 + i * 2) >= ITEMS))
			return "its list of items is damaged";
	memset(seen, 0, sizeof seen);
	for (i = 1; i < ITEMS; i++) {
		for (at = i; at && !seen[at]; at = u16(next + at * 2))
			seen[at] = 1;		/* on this walk */
		if (at && seen[at] == 1)
			return "its list of items goes round in a circle";
		for (at = i, k = 0; at && seen[at] == 1; at = u16(next + at * 2), k++)
			seen[at] = 2;		/* on an earlier one */
	}
	r = record(b, n, 1, &size);
	return r && size == REGIONS_RECORD ? 0 : "its list of items is cut short";
}

/* NONFIXED.DAT: 16 bytes an item, 256 maps. */
static const char *maps(const unsigned char *b, uint32_t n)
{
	uint32_t i, size;

	if (n < FLEX_INDEX || u32(b + FLEX_COUNT) != 256)
		return "its maps are cut short";
	for (i = 0; i < 256; i++)
		if (!record(b, n, i, &size) || size % 16)
			return "its maps are damaged";
	return 0;
}

extern "C" const char *port_save_file_problem(const char *name, const unsigned char *b, long n)
{
	uint32_t size;

	if (!strcasecmp(name, "FLAG.DAT"))
		return n > FLAGS ? "it has more flags than the game" : 0;
	if (!strcasecmp(name, "AVATAR.DAT"))
		return n != AVATAR ? "what it knows of the Avatar has the wrong size" : 0;
	if (!strcasecmp(name, "NPCDATA.DAT"))
		return !record(b, n, 0, &size) || size != NPCS ? "its characters are cut short" : 0;
	if (!strcasecmp(name, "ITEMCACH.DAT"))
		return items(b, n);
	if (!strcasecmp(name, "NONFIXED.DAT"))
		return maps(b, n);
	if (!strcasecmp(name, "KERNEL.DAT"))
		return port_kernel_problem(b, n);
	return 0;
}

/* A name of 8 and 3 characters, and nothing that leads out of the folder. */
static int plain(const char *name)
{
	const char *dot = strchr(name, '.'), *p;
	size_t n = dot ? (size_t)(dot - name) : strlen(name);

	for (p = name; *p; p++)
		if (*p <= ' ' || strchr("\\/:*?\"<>|", *p))
			return 0;
	return n >= 1 && n <= 8 && (!dot || (strlen(dot + 1) <= 3 && !strchr(dot + 1, '.')));
}

static unsigned char *whole_host(const char *host, long *size)
{
	unsigned char *b = 0;
	FILE *f = fopen(host, "rb");

	if (!f)
		return 0;
	if (!fseek(f, 0, SEEK_END) && (*size = ftell(f)) >= 0 && *size <= LARGEST && !fseek(f, 0, SEEK_SET)
		&& (b = (unsigned char *)malloc(*size + 1)) && fread(b, 1, *size, f) != (size_t)*size) {
		free(b);
		b = 0;
	}
	fclose(f);
	return b;
}

static unsigned char *whole(const char *dospath, long *size)
{
	char host[1200];

	return plat_resolve(dospath, PLAT_READ, host, sizeof host) ? 0 : whole_host(host, size);
}

static const char *packed(const unsigned char *b, long n)
{
	static const char *const needed[] = { "ITEMCACH.DAT", "NONFIXED.DAT", "NPCDATA.DAT", "AVATAR.DAT" };
	const char *why = 0, *name;
	long at = sizeof SAVE_ID + 2, size;
	unsigned count, i, k, has = 0;

	if (n < at || memcmp(b, SAVE_ID, sizeof SAVE_ID))
		return "it is not a saved game of Ultima VIII";
	count = u16(b + sizeof SAVE_ID);
	for (i = 0; i < count && !why; i++) {
		if (n - at < 4 || (size = (int32_t)u32(b + at)) < 2 || size > 13 || n - at - 4 < size + 4 || b[at + 4 + size - 1])
			return "it is cut short or damaged";
		name = (const char *)b + at + 4;
		if (!plain(name))
			return "it is damaged: a file in it has a strange name";
		for (k = 0; k < 4; k++)
			has |= !strcasecmp(name, needed[k]) << k;
		at += 4 + size;
		size = (int32_t)u32(b + at);
		at += 4;
		if (size < 0 || size > n - at)
			return "it is cut short";
		why = port_save_file_problem(name, b + at, size);
		at += size;
	}
	return why ? why : has == 15 ? 0 : "a part of it is missing";
}

extern "C" const char *port_save_file(const char *path)
{
	long n;
	unsigned char *b = whole_host(path, &n);
	const char *why = b ? packed(b, n) : "it cannot be read";

	free(b);
	return why;
}

extern "C" const char *port_save_problem(int slot)
{
	char path[40], host[1200];

	snprintf(path, sizeof path, "SAVEGAME\\U8SAVE.%03d", slot);
	return plat_resolve(path, PLAT_READ, host, sizeof host) ? "it cannot be read" : port_save_file(host);
}

static int aside(const char *from, const char *to)
{
	char a[1200], b[1200], c[1220];
	int i;

	if (plat_resolve(from, PLAT_CREATE, a, sizeof a) || plat_resolve(to, PLAT_CREATE, b, sizeof b))
		return -1;
	for (i = 1; i < 100; i++) {
		FILE *f;

		snprintf(c, sizeof c, "%s-%d", b, i);
		if (!(f = fopen(c, "rb")))
			return rename(a, c);
		fclose(f);
	}
	return -1;
}

extern "C" const char *port_check_gamedat(void)
{
	static const char *const files[] = { "KERNEL.DAT", "ITEMCACH.DAT", "NONFIXED.DAT", "NPCDATA.DAT", "AVATAR.DAT", "FLAG.DAT" };
	static char text[400];
	const char *why;
	char path[40];
	unsigned i;

	for (i = 0; i < sizeof files / sizeof *files; i++) {
		long n;
		unsigned char *b;

		snprintf(path, sizeof path, "GAMEDAT\\%s", files[i]);
		if (!(b = whole(path, &n)))
			continue;
		why = port_save_file_problem(files[i], b, n);
		free(b);
		if (!why)
			continue;
		if (i == 0 && !aside(path, "GAMEDAT\\KERNEL.BAD"))
			snprintf(text, sizeof text, "The game in progress could not be read: %s. Its running scripts were set aside, as "
				"KERNEL.BAD in the folder GAMEDAT. Load a saved game to go on.", why);
		else if (i && !aside("GAMEDAT", "GAMEDAT.BAD"))
			snprintf(text, sizeof text, "The game in progress could not be read: %s. It was set aside, as the folder "
				"GAMEDAT.BAD. Load a saved game to go on.", why);
		else
			snprintf(text, sizeof text, "The game in progress cannot be read: %s. It is in the folder GAMEDAT, which "
				"could not be set aside.", why);
		if (i || !strstr(text, "KERNEL.BAD"))
			return text;
	}
	return *text ? text : 0;
}

extern "C" int port_replace_file(const char *from, const char *to)
{
	char a[1200], b[1200];

	if (plat_resolve(from, PLAT_CREATE, a, sizeof a) || plat_resolve(to, PLAT_CREATE, b, sizeof b))
		return -1;
#ifdef _WIN32
	remove(b);
#endif
	return rename(a, b);
}
