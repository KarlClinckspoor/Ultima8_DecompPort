/* exetables.cpp: the weapon, armour and monster tables, taken from the player's U8.EXE.

   DOS U8.EXE holds them in its data segment (source/U8/WPNCACHE.C, ARMORDAT.C, MONDATA.C), and u8edit
   changes them there, so an edited U8.EXE plays with other numbers in DOS. This gives the port the same
   numbers. The file is known to be version 2.13 but for these three blocks (portmain.c's
   port_check_exe), so their places are fixed. With the shipped file nothing changes: the port's own
   copies are the same bytes. */
#include <string.h>
#include "STDINT.H"
#include "COMBATBR.H"
#include "WPNCACHE.H"
extern "C" {
#include "portgame.h"
}

/* the structures are read as they lie in the file */
typedef char weapons_fit[sizeof(WeaponCache::typeIndirectionArray) == U8_WEAPONS_SIZE ? 1 : -1];
typedef char monsters_fit[sizeof(DataTable::data) == U8_MONSTERS_SIZE ? 1 : -1];

static int take(void *to, const unsigned char *from, unsigned n)
{
	if (!memcmp(to, from, n)) return 0;
	memcpy(to, from, n);
	return 1;
}

/* The tables as they lie in the file. 1 when they are not the shipped ones, 0 when they are, -1 when the
   armour's are no tables (nothing is taken). */
extern "C" int u8_exe_tables(const unsigned char *armour, const unsigned char *weapons, const unsigned char *monsters)
{
	const unsigned char *p = armour;
	int changed = 0, i;
	/* in the order they lie in the file */
	char *lists[12] = {ArmorData::shieldBonus, ArmorData::leggingBonus, ArmorData::helmetBonus,
		ArmorData::armourBonus, ArmorData::armGuardsBonus, ArmorData::magArmorBonus,
		ArmorData::magArmorTwoBonus, ArmorData::magShieldBonus, ArmorData::magArmsBonus,
		ArmorData::magLegsBonus, ArmorData::magHelmBonus, ArmorData::clothesBonus};
	static const unsigned lengths[12] = {3, 3, 6, 4, 5, 2, 2, 2, 2, 2, 2, 14};
	for (i = 0; i < 12; i++) {
		if (p[lengths[i] - 1] != 0x80) return -1;	/* a list without its end: not a table to play with */
		p += lengths[i];
	}
	for (p = armour, i = 0; i < 12; p += lengths[i++])
		changed |= take(lists[i], p, lengths[i]);
	changed |= take(WeaponCache::typeIndirectionArray, weapons, U8_WEAPONS_SIZE);
	changed |= take(DataTable::data, monsters, U8_MONSTERS_SIZE);
	return changed;
}
