// The world family's shared port globals. The modules that define them (itemdata.cpp,
// type.cpp, camera.cpp, ...) bring in most of the game, so they are not linked: their
// definitions are given here, as storage only (no code of theirs runs). The glue functions set
// them from the fuzzer's buffers before each call, as the DOS side's DGROUP far pointers are
// set to the same buffers.
#include "u8port.h"

#include "item.h"
#include "itemdata.h"
#include "type.h"

#include "fuzzhost.h"
#include "glue_world.h"

uint16_t *ItemData::xArray;
uint16_t *ItemData::yArray;
uint8_t *ItemData::zArray;
uint16_t *ItemData::typeArray;
uint8_t *ItemData::frameArray;
uint16_t *ItemData::statusArray;
uint16_t *ItemData::qArray;
uint8_t *ItemData::npcNumArray;
uint8_t *ItemData::mapNumArray;
uint16_t *ItemData::nextArray;

// type.cpp's constructor loads nothing until loadTypes; the object here only holds the
// typeflag pointer the glue sets.
TypeObject::TypeObject(void)
{
	typeNames = 0;
	typeFlags = 0;
}

TypeObject GlobalTypes;

void fz_set_items(uint16_t *x, uint16_t *y, uint8_t *z, uint16_t *type, uint16_t *status, uint16_t *next)
{
	ItemData::xArray = x;
	ItemData::yArray = y;
	ItemData::zArray = z;
	ItemData::typeArray = type;
	ItemData::statusArray = status;
	ItemData::nextArray = next;
}
