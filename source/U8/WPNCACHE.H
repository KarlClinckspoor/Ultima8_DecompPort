#ifndef WPNCACHE_H
#define WPNCACHE_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"
#include "ANIMCACH.H"
#include "..\POLIB\INC\FLEX.H"
#include "SPRITE.H"

// One weapon type: its overlay in wpnovlay.dat and its combat numbers.
struct WeaponInfo
{
	uint16 type;
	unsigned char overlay;
	unsigned char damageModifier;
	unsigned char baseDamage;
	char dexAttackBonus;
	char dexDefendBonus;
	char armorClassBonus;
	uint16 damageType;
};

// Where the weapon overlay sits in one Avatar animation frame.
struct WeaponOffset
{
	char x;
	char y;
	uint16 frame;
};

// The overlay offsets of the current weapon for each of the Avatar's animations.
class WeaponCache
{
public:
	static void load(unsigned short);
	static void unload(void);
	static int16 getWeaponIndex(unsigned short);
	static int16 getWeaponOverlayIndex(unsigned short);
	static void setWeaponType(unsigned short);
	static void setOverlayIndex(unsigned short);
	static void getOffsets(unsigned short, AnimSet, char, unsigned char, unsigned short &, char &, char &, unsigned short &);
	static unsigned char isWeaponDrawn(unsigned short, AnimSet);
	static int16 getDamageModifier(unsigned short);
	static int16 getBaseDamage(unsigned short);
	static int16 getDexAttackBonus(unsigned short);
	static int16 getDexDefendBonus(unsigned short);
	static int16 getArmorClassBonus(unsigned short);
	static int16 getDamageType(unsigned short);
	static void flush(void);
	static uint16 weaponType;
	static uint16 overlayIndex;
	static uint16 typeArray[15];
	static WeaponInfo typeIndirectionArray[15];
	static WeaponOffset *wpnAnimTable[64];
	static FlexFile file;
};

void initAnimCache(void);
void uninitAnimCache(void);

extern char *weaponOverlayFile;
extern char *weaponString[15];

#endif
