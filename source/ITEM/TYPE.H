#ifndef TYPE_H
#define TYPE_H
#include "PORTCPP.H"

class TypeFlag;

#define NUM_TYPES		2048
#define NUM_FRAMES		256
#define TYPE_NAME_LEN	32

// One bit per frame of a shape.
class FrameSet
{
public:
	unsigned char bits[NUM_FRAMES / 8];

	FrameSet(void) { init(); }
	void init(void);
	void add(unsigned short);
	char contains(unsigned short);
};

// Marks every shape and frame placed on the map, so they can be loaded in one pass.
class ShapePreloader
{
public:
	static char init(void);
	static char uninit(void);
	static FrameSet *getFrameSet(unsigned short);
	static void add(unsigned short, unsigned short);
	static char contains(unsigned short, unsigned short);
	static char make(void);
	static void preload(unsigned char);
	static FrameSet *type[2];
};

// Shape families, from the high nibble of a type's second flag byte.
#define GENERIC_FAMILY		0
#define QUAL_FAMILY			1
#define QUAN_FAMILY			2
#define GLOBEGG_FAMILY		3
#define UNKEGG_FAMILY		4
#define BREAKABLE_FAMILY	5
#define CONTAINER_FAMILY	6
#define MONSTEREGG_FAMILY	7
#define TELEPORTEGG_FAMILY	8
#define REAGENT_FAMILY		9

// One record of typeflag.dat.
class TypeFlag
{
public:
	uint16 fixed : 1;
	uint16 solid : 1;
	uint16 sea : 1;
	uint16 land : 1;
	uint16 occl : 1;
	uint16 bag : 1;
	uint16 damaging : 1;
	uint16 noisy : 1;
	uint16 draw : 1;
	uint16 ignore : 1;
	uint16 roof : 1;
	uint16 trans : 1;
	uint16 family : 4;
	uint16 equipType : 4;
	uint16 xSize : 4;
	uint16 ySize : 4;
	uint16 zSize : 4;
	uint16 animType : 4;
	uint16 animData : 4;
	uint16 animSpeed : 4;
	uint16 editor : 1;
	uint16 explode : 1;
	uint16 unknown1 : 1;
	uint16 unknown2 : 1;
	unsigned char weight;
	unsigned char volume;

	void init(void);

	// Footpad size in world units; a non-fixed shape is never flat.
	void getWorldSize(int16 &x, int16 &y, int16 &z)
	{
		x = xSize * 32;
		y = ySize * 32;
		z = zSize * 8;
		z == 0 && !fixed ? z = 1 : 0;
	}

	// The same in display list units, a quarter of world x and y.
	void getFootpad(int16 &x, int16 &y, int16 &z)
	{
		x = xSize * 8;
		y = ySize * 8;
		z = zSize * 8;
		z == 0 && !fixed ? z = 1 : 0;
	}
};
SIZE_IS(TypeFlag, 8);

class TypeObject
{
public:
	char *typeNames;
	TypeFlag *typeFlags;

	TypeObject(void);
	void loadTypes(void);
	TypeFlag getTypeFlag(unsigned short);
	void loadTypeNames(void);
	char *getTypeName(short);
};

class WorldPoint
{
public:
	uint16 x;
	uint16 y;
	unsigned char z;

	WorldPoint(void) {}
	WorldPoint(uint16 px, uint16 py, unsigned char pz) { x = px; y = py; z = pz; }
	void set(uint16 px, uint16 py, unsigned char pz) { x = px; y = py; z = pz; }
	unsigned char operator==(WorldPoint &);
};
SIZE_IS(WorldPoint, 5);

int16 getFamilyOfType(unsigned short);
int16 guardianBark(int16);

extern char *typeFlagFileName;
extern char *typeNameFile;
extern TypeObject GlobalTypes;

#endif
