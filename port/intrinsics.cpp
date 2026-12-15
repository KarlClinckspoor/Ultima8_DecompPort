/* intrinsics.cpp: written by tools/genintrinsics.py from ultima8-portable/tools/data/intrinsics.txt;
   do not edit. Replaces, from the DOS build, U8\INTER.C's far call through UPROCESS.C's table of
   addresses (initCFunctions, unkcoff.dat): usecode's intrinsics, by number, each reading its
   arguments as Borland passed them from the usecode stack (tools/genintrinsics.py says how). */
#include <string.h>
extern "C" {
#include "port.h"
}
#include "AMUSIC.H"
#include "ANIM.H"
#include "BALLS.H"
#include "BOOK.H"
#include "CAMERA.H"
#include "CONTGUMP.H"
#include "CONTRECT.H"
#include "DLITEM.H"
#include "DSFXMAN.H"
#include "EGG.H"
#include "FLICPLAY.H"
#include "GAMETIME.H"
#include "GRANTPEA.H"
#include "GRAVE.H"
#include "INTER.H"
#include "ITEM.H"
#include "ITEMCACH.H"
#include "KERNEL.H"
#include "MONEGG.H"
#include "MOTRAK.H"
#include "NPC.H"
#include "PAL.H"
#include "PATHFIND.H"
#include "SPRITE.H"
#include "STATREST.H"
#include "TYPE.H"
#include "U8POINT.H"
#include "UPROCESS.H"
#include "URANDOM.H"
#include "WORLD.H"

static int16 s16(const char *p) { int16 v; memcpy(&v, p, 2); return v; }
static uint16 u16(const char *p) { uint16 v; memcpy(&v, p, 2); return v; }
static int32 s32(const char *p) { int32 v; memcpy(&v, p, 4); return v; }
static char *farArg(const char *p) { return port_far_ptr(s32(p)); }

// The result as DX:AX held it: a void function's is 0 (the comma is the built-in one, which
// gives the Result), a signed one's is sign-extended, a pointer's is its far pointer.
struct Result { uint32 v; Result() : v(0) {} };
static uint32 dxax(long v) { return (uint32)v; }
static uint32 dxax(unsigned long v) { return (uint32)v; }
static uint32 dxax(int v) { return (uint32)v; }
static uint32 dxax(unsigned v) { return v; }
static uint32 dxax(const void *p) { return (uint32)port_far_long(p); }
template <class T> Result operator,(T v, Result r) { r.v = dxax(v); return r; }

static uint32 noIntrinsic(const char *)
{
	port_fatal("usecode called main, the last entry of the intrinsics table");
	return 0;
}

// 0: target(), 0078:5795; 0 bytes
static uint32 i0(const char *a)
{
	(void)a;
	return ((::target()), Result()).v;
}

// 1: Item::getNext(), 001C:0503; 4 bytes
static uint32 i1(const char *a)
{
	return ((((Item *)farArg(a))->Item::getNext()), Result()).v;
}

// 2: Item::touch(), 001C:1F3F; 4 bytes
static uint32 i2(const char *a)
{
	return ((((Item *)farArg(a))->Item::touch()), Result()).v;
}

// 3: Item::getX(), 001C:01AC; 4 bytes
static uint32 i3(const char *a)
{
	return ((((Item *)farArg(a))->Item::getX()), Result()).v;
}

// 4: Item::getY(), 001C:01F0; 4 bytes
static uint32 i4(const char *a)
{
	return ((((Item *)farArg(a))->Item::getY()), Result()).v;
}

// 5: Item::getZ(), 001C:02FA; 4 bytes
static uint32 i5(const char *a)
{
	return ((((Item *)farArg(a))->Item::getZ()), Result()).v;
}

// 6: Item::getCX(), 001C:033A; 4 bytes
static uint32 i6(const char *a)
{
	return ((((Item *)farArg(a))->Item::getCX()), Result()).v;
}

// 7: Item::getCY(), 001C:0387; 4 bytes
static uint32 i7(const char *a)
{
	return ((((Item *)farArg(a))->Item::getCY()), Result()).v;
}

// 8: Item::getCZ(), 001C:03D1; 4 bytes
static uint32 i8(const char *a)
{
	return ((((Item *)farArg(a))->Item::getCZ()), Result()).v;
}

// 9: Item::getGumpX(), 001C:0234; 4 bytes
static uint32 i9(const char *a)
{
	return ((((Item *)farArg(a))->Item::getGumpX()), Result()).v;
}

// 10: Item::getGumpY(), 001C:026D; 4 bytes
static uint32 i10(const char *a)
{
	return ((((Item *)farArg(a))->Item::getGumpY()), Result()).v;
}

// 11: Item::setGumpXY(short,short), 001C:02A7; 8 bytes
static uint32 i11(const char *a)
{
	return ((((Item *)farArg(a))->Item::setGumpXY(s16(a + 4), s16(a + 6))), Result()).v;
}

// 12: Item::getPoint(WorldPoint far&), 001C:1E82; 8 bytes
static uint32 i12(const char *a)
{
	return ((((Item *)farArg(a))->Item::getPoint(*(WorldPoint *)farArg(a + 4))), Result()).v;
}

// 13: Item::getType(), 001C:07F8; 4 bytes
static uint32 i13(const char *a)
{
	return ((((Item *)farArg(a))->Item::getType()), Result()).v;
}

// 14: Item::setType(unsigned short), 001C:080E; 6 bytes
static uint32 i14(const char *a)
{
	return ((((Item *)farArg(a))->Item::setType(u16(a + 4))), Result()).v;
}

// 15: Item::getFrame(), 001C:0827; 4 bytes
static uint32 i15(const char *a)
{
	return ((((Item *)farArg(a))->Item::getFrame()), Result()).v;
}

// 16: Item::setFrame(unsigned short), 001C:0884; 6 bytes
static uint32 i16(const char *a)
{
	return ((((Item *)farArg(a))->Item::setFrame(u16(a + 4))), Result()).v;
}

// 17: Item::getQuality(), 001C:09F1; 4 bytes
static uint32 i17(const char *a)
{
	return ((((Item *)farArg(a))->Item::getQuality()), Result()).v;
}

// 18: Item::getUnkEggType(), 001C:0A74; 4 bytes
static uint32 i18(const char *a)
{
	return ((((Item *)farArg(a))->Item::getUnkEggType()), Result()).v;
}

// 19: Item::getQuantity(), 001C:0AF7; 4 bytes
static uint32 i19(const char *a)
{
	return ((((Item *)farArg(a))->Item::getQuantity()), Result()).v;
}

// 20: Item::getContents(), 001C:0B9B; 4 bytes
static uint32 i20(const char *a)
{
	return ((((Item *)farArg(a))->Item::getContents()), Result()).v;
}

// 21: Item::getContainer(), 001C:0BDD; 4 bytes
static uint32 i21(const char *a)
{
	return ((((Item *)farArg(a))->Item::getContainer()), Result()).v;
}

// 22: Item::getRootContainer(), 001C:0C0B; 4 bytes
static uint32 i22(const char *a)
{
	return ((((Item *)farArg(a))->Item::getRootContainer()), Result()).v;
}

// 23: Item::getGlobNum(), 001C:0C81; 4 bytes
static uint32 i23(const char *a)
{
	return ((((Item *)farArg(a))->Item::getGlobNum()), Result()).v;
}

// 24: Item::setGlobNum(unsigned int), 001C:0CC3; 6 bytes
static uint32 i24(const char *a)
{
	return ((((Item *)farArg(a))->Item::setGlobNum((unsigned)u16(a + 4))), Result()).v;
}

// 25: Item::getQ(), 001C:09DB; 4 bytes
static uint32 i25(const char *a)
{
	return ((((Item *)farArg(a))->Item::getQ()), Result()).v;
}

// 26: Item::setQ(unsigned int), 001C:0D04; 6 bytes
static uint32 i26(const char *a)
{
	return ((((Item *)farArg(a))->Item::setQ((unsigned)u16(a + 4))), Result()).v;
}

// 27: Item::setQuality(short), 001C:0A33; 6 bytes
static uint32 i27(const char *a)
{
	return ((((Item *)farArg(a))->Item::setQuality(s16(a + 4))), Result()).v;
}

// 28: Item::setUnkEggType(short), 001C:0AB6; 6 bytes
static uint32 i28(const char *a)
{
	return ((((Item *)farArg(a))->Item::setUnkEggType(s16(a + 4))), Result()).v;
}

// 29: Item::setQuantity(short), 001C:0B44; 6 bytes
static uint32 i29(const char *a)
{
	return ((((Item *)farArg(a))->Item::setQuantity(s16(a + 4))), Result()).v;
}

// 30: Item::getFamily(), 001C:0D5E; 4 bytes
static uint32 i30(const char *a)
{
	return ((((Item *)farArg(a))->Item::getFamily()), Result()).v;
}

// 31: Item::getTypeFlag(short), 001C:0D87; 6 bytes
static uint32 i31(const char *a)
{
	return ((((Item *)farArg(a))->Item::getTypeFlag(s16(a + 4))), Result()).v;
}

// 32: Item::getStatus(), 001C:0DCE; 4 bytes
static uint32 i32(const char *a)
{
	return ((((Item *)farArg(a))->Item::getStatus()), Result()).v;
}

// 33: Item::orStatus(short), 001C:1F9D; 6 bytes
static uint32 i33(const char *a)
{
	return ((((Item *)farArg(a))->Item::orStatus(s16(a + 4))), Result()).v;
}

// 34: Item::andStatus(short), 001C:1FB6; 6 bytes
static uint32 i34(const char *a)
{
	return ((((Item *)farArg(a))->Item::andStatus(s16(a + 4))), Result()).v;
}

// 35: Item::getFootpad(short far&,short far&,short far&), 001C:14BF; 16 bytes
static uint32 i35(const char *a)
{
	return ((((Item *)farArg(a))->Item::getFootpad(*(int16 *)farArg(a + 4), *(int16 *)farArg(a + 8), *(int16 *)farArg(a + 12))), Result()).v;
}

// 36: Item::touches(unsigned short), 001C:155A; 6 bytes
static uint32 i36(const char *a)
{
	return ((((Item *)farArg(a))->Item::touches(u16(a + 4))), Result()).v;
}

// 37: Item::overlaps(unsigned short), 001C:16FA; 6 bytes
static uint32 i37(const char *a)
{
	return ((((Item *)farArg(a))->Item::overlaps(u16(a + 4))), Result()).v;
}

// 38: Item::overlapsXY(unsigned short), 001C:1841; 6 bytes
static uint32 i38(const char *a)
{
	return ((((Item *)farArg(a))->Item::overlapsXY(u16(a + 4))), Result()).v;
}

// 39: Item::isOn(unsigned short), 001C:1936; 6 bytes
static uint32 i39(const char *a)
{
	return ((((Item *)farArg(a))->Item::isOn(u16(a + 4))), Result()).v;
}

// 40: Item::isCompletelyOn(unsigned short), 001C:19A8; 6 bytes
static uint32 i40(const char *a)
{
	return ((((Item *)farArg(a))->Item::isCompletelyOn(u16(a + 4))), Result()).v;
}

// 41: Item::isAbove(unsigned short), 001C:1ACF; 6 bytes
static uint32 i41(const char *a)
{
	return ((((Item *)farArg(a))->Item::isAbove(u16(a + 4))), Result()).v;
}

// 42: Item::isUnder(unsigned short), 001C:1B41; 6 bytes
static uint32 i42(const char *a)
{
	return ((((Item *)farArg(a))->Item::isUnder(u16(a + 4))), Result()).v;
}

// 43: Item::ascend(short), 001C:1BA9; 6 bytes
static uint32 i43(const char *a)
{
	return ((((Item *)farArg(a))->Item::ascend(s16(a + 4))), Result()).v;
}

// 44: Item::getWeight(), 001C:0519; 4 bytes
static uint32 i44(const char *a)
{
	return ((((Item *)farArg(a))->Item::getWeight()), Result()).v;
}

// 45: Item::getWeightIncludingContents(), 001C:0603; 4 bytes
static uint32 i45(const char *a)
{
	return ((((Item *)farArg(a))->Item::getWeightIncludingContents()), Result()).v;
}

// 46: Item::getSurfaceWeight(), 001C:0768; 4 bytes
static uint32 i46(const char *a)
{
	return ((((Item *)farArg(a))->Item::getSurfaceWeight()), Result()).v;
}

// 47: Item::getVolume(), 001C:0658; 4 bytes
static uint32 i47(const char *a)
{
	return ((((Item *)farArg(a))->Item::getVolume()), Result()).v;
}

// 48: Item::getCapacity(), 001C:0712; 4 bytes
static uint32 i48(const char *a)
{
	return ((((Item *)farArg(a))->Item::getCapacity()), Result()).v;
}

// 49: Item::legal_create(unsigned short,unsigned short,unsigned short,unsigned short,unsigned short), 001C:0E6F; 14 bytes
static uint32 i49(const char *a)
{
	return ((((Item *)farArg(a))->Item::legal_create(u16(a + 4), u16(a + 6), u16(a + 8), u16(a + 10), u16(a + 12))), Result()).v;
}

// 50: Item::create(unsigned short,unsigned short), 001C:0F72; 8 bytes
static uint32 i50(const char *a)
{
	return ((((Item *)farArg(a))->Item::create(u16(a + 4), u16(a + 6))), Result()).v;
}

// 51: Item::legal_create(unsigned short,unsigned short,WorldPoint far&), 001C:0DE4; 12 bytes
static uint32 i51(const char *a)
{
	return ((((Item *)farArg(a))->Item::legal_create(u16(a + 4), u16(a + 6), *(WorldPoint *)farArg(a + 8))), Result()).v;
}

// 52: Item::legal_create(unsigned short,unsigned short,unsigned short,short), 001C:0F18; 12 bytes
static uint32 i52(const char *a)
{
	return ((((Item *)farArg(a))->Item::legal_create(u16(a + 4), u16(a + 6), u16(a + 8), s16(a + 10))), Result()).v;
}

// 53: Item::push(), 001C:104A; 4 bytes
static uint32 i53(const char *a)
{
	return ((((Item *)farArg(a))->Item::push()), Result()).v;
}

// 54: Item::pop(unsigned short,unsigned short,unsigned char), 001C:1009; 10 bytes
static uint32 i54(const char *a)
{
	return ((((Item *)farArg(a))->Item::pop(u16(a + 4), u16(a + 6), (unsigned char)a[8])), Result()).v;
}

// 55: Item::pop(unsigned short), 001C:1020; 6 bytes
static uint32 i55(const char *a)
{
	return ((((Item *)farArg(a))->Item::pop(u16(a + 4))), Result()).v;
}

// 56: Item::pop(), 001C:1030; 4 bytes
static uint32 i56(const char *a)
{
	return ((((Item *)farArg(a))->Item::pop()), Result()).v;
}

// 57: Item::popToEnd(unsigned short), 001C:103A; 6 bytes
static uint32 i57(const char *a)
{
	return ((((Item *)farArg(a))->Item::popToEnd(u16(a + 4))), Result()).v;
}

// 58: Item::destroy(), 001C:105D; 4 bytes
static uint32 i58(const char *a)
{
	return ((((Item *)farArg(a))->Item::destroy()), Result()).v;
}

// 59: Item::removeContents(), 001C:10C6; 4 bytes
static uint32 i59(const char *a)
{
	return ((((Item *)farArg(a))->Item::removeContents()), Result()).v;
}

// 60: Item::destroyContents(), 001C:1095; 4 bytes
static uint32 i60(const char *a)
{
	return ((((Item *)farArg(a))->Item::destroyContents()), Result()).v;
}

// 61: Item::isExplosive(), 001C:4380; 4 bytes
static uint32 i61(const char *a)
{
	return ((((Item *)farArg(a))->Item::isExplosive()), Result()).v;
}

// 62: Item::move(unsigned short,unsigned short,unsigned char), 001C:10F7; 10 bytes
static uint32 i62(const char *a)
{
	return ((((Item *)farArg(a))->Item::move(u16(a + 4), u16(a + 6), (unsigned char)a[8])), Result()).v;
}

// 63: Item::move(WorldPoint far&), 001C:1372; 8 bytes
static uint32 i63(const char *a)
{
	return ((((Item *)farArg(a))->Item::move(*(WorldPoint *)farArg(a + 4))), Result()).v;
}

// 64: Item::legal_move(WorldPoint far&,unsigned short,unsigned short), 001C:1167; 12 bytes
static uint32 i64(const char *a)
{
	return ((((Item *)farArg(a))->Item::legal_move(*(WorldPoint *)farArg(a + 4), u16(a + 8), u16(a + 10))), Result()).v;
}

// 65: Item::legal_move(unsigned short far&,unsigned short), 001C:120B; 10 bytes
static uint32 i65(const char *a)
{
	return ((((Item *)farArg(a))->Item::legal_move(*(uint16 *)farArg(a + 4), u16(a + 8))), Result()).v;
}

// 66: Item::isNpc(), 001C:1EBC; 4 bytes
static uint32 i66(const char *a)
{
	return ((((Item *)farArg(a))->Item::isNpc()), Result()).v;
}

// 67: Item::isInNpc(), 001C:1ED8; 4 bytes
static uint32 i67(const char *a)
{
	return ((((Item *)farArg(a))->Item::isInNpc()), Result()).v;
}

// 68: Item::hurl(short,short,short,short), 0009:16A8; 12 bytes
static uint32 i68(const char *a)
{
	return ((((Item *)farArg(a))->Item::hurl(s16(a + 4), s16(a + 6), s16(a + 8), s16(a + 10))), Result()).v;
}

// 69: Item::shoot(WorldPoint far&,short,short), 001C:4E53; 12 bytes
static uint32 i69(const char *a)
{
	return ((((Item *)farArg(a))->Item::shoot(*(WorldPoint *)farArg(a + 4), s16(a + 8), s16(a + 10))), Result()).v;
}

// 70: Item::fall(), 0009:179F; 4 bytes
static uint32 i70(const char *a)
{
	return ((((Item *)farArg(a))->Item::fall()), Result()).v;
}

// 71: Item::grab(), 001C:23BF; 4 bytes
static uint32 i71(const char *a)
{
	return ((((Item *)farArg(a))->Item::grab()), Result()).v;
}

// 72: Item::findTarget(int,int), 001C:2945; 8 bytes
static uint32 i72(const char *a)
{
	return ((((Item *)farArg(a))->Item::findTarget((int)s16(a + 4), (int)s16(a + 6))), Result()).v;
}

// 73: Item::bark(char far*), 001C:2291; 8 bytes
static uint32 i73(const char *a)
{
	return ((((Item *)farArg(a))->Item::bark((char *)farArg(a + 4))), Result()).v;
}

// 74: Item::ask(unsigned short), 001C:29E1; 6 bytes
static uint32 i74(const char *a)
{
	return ((((Item *)farArg(a))->Item::ask(u16(a + 4))), Result()).v;
}

// 75: Item::getSliderInput(int,int,int), 001C:29C5; 10 bytes
static uint32 i75(const char *a)
{
	return ((((Item *)farArg(a))->Item::getSliderInput((int)s16(a + 4), (int)s16(a + 6), (int)s16(a + 8))), Result()).v;
}

// 76: Item::openGump(short), 001C:29F7; 6 bytes
static uint32 i76(const char *a)
{
	return ((((Item *)farArg(a))->Item::openGump(s16(a + 4))), Result()).v;
}

// 77: Item::closeGump(), 001C:2A91; 4 bytes
static uint32 i77(const char *a)
{
	return ((((Item *)farArg(a))->Item::closeGump()), Result()).v;
}

// 78: Item::isGumpOpen(), 001C:2B9A; 4 bytes
static uint32 i78(const char *a)
{
	return ((((Item *)farArg(a))->Item::isGumpOpen()), Result()).v;
}

// 79: Item::getNpcArray(), 001C:0987; 4 bytes
static uint32 i79(const char *a)
{
	return ((((Item *)farArg(a))->Item::getNpcArray()), Result()).v;
}

// 80: Item::getMapArray(), 001C:09BF; 4 bytes
static uint32 i80(const char *a)
{
	return ((((Item *)farArg(a))->Item::getMapArray()), Result()).v;
}

// 81: Item::setNpcArray(short), 001C:096B; 6 bytes
static uint32 i81(const char *a)
{
	return ((((Item *)farArg(a))->Item::setNpcArray(s16(a + 4))), Result()).v;
}

// 82: Item::setMapArray(short), 001C:09A3; 6 bytes
static uint32 i82(const char *a)
{
	return ((((Item *)farArg(a))->Item::setMapArray(s16(a + 4))), Result()).v;
}

// 83: Item::receiveHit(unsigned short,char,short,unsigned short), 001C:329E; 12 bytes
static uint32 i83(const char *a)
{
	return ((((Item *)farArg(a))->Item::receiveHit(u16(a + 4), (char)a[6], s16(a + 8), u16(a + 10))), Result()).v;
}

// 84: Item::explode(), 001C:43D9; 4 bytes
static uint32 i84(const char *a)
{
	return ((((Item *)farArg(a))->Item::explode()), Result()).v;
}

// 85: Item::canReach(unsigned short,short), 001C:4994; 8 bytes
static uint32 i85(const char *a)
{
	return ((((Item *)farArg(a))->Item::canReach(u16(a + 4), s16(a + 6))), Result()).v;
}

// 86: Item::getRange(unsigned short), 001C:49D9; 6 bytes
static uint32 i86(const char *a)
{
	return ((((Item *)farArg(a))->Item::getRange(u16(a + 4))), Result()).v;
}

// 87: Item::getRange(unsigned short,unsigned short,unsigned short), 001C:4B65; 10 bytes
static uint32 i87(const char *a)
{
	return ((((Item *)farArg(a))->Item::getRange(u16(a + 4), u16(a + 6), u16(a + 8))), Result()).v;
}

// 88: Item::getDirToCoords(unsigned short,unsigned short), 001C:1406; 8 bytes
static uint32 i88(const char *a)
{
	return ((((Item *)farArg(a))->Item::getDirToCoords(u16(a + 4), u16(a + 6))), Result()).v;
}

// 89: Item::getDirFromCoords(unsigned short,unsigned short), 001C:1431; 8 bytes
static uint32 i89(const char *a)
{
	return ((((Item *)farArg(a))->Item::getDirFromCoords(u16(a + 4), u16(a + 6))), Result()).v;
}

// 90: Item::getDirToItem(unsigned short), 001C:1489; 6 bytes
static uint32 i90(const char *a)
{
	return ((((Item *)farArg(a))->Item::getDirToItem(u16(a + 4))), Result()).v;
}

// 91: Item::getDirFromItem(unsigned short), 001C:1453; 6 bytes
static uint32 i91(const char *a)
{
	return ((((Item *)farArg(a))->Item::getDirFromItem(u16(a + 4))), Result()).v;
}

// 92: Item::look(), 001C:1FCF; 4 bytes
static uint32 i92(const char *a)
{
	return ((((Item *)farArg(a))->Item::look()), Result()).v;
}

// 93: Item::use(), 001C:1FFB; 4 bytes
static uint32 i93(const char *a)
{
	return ((((Item *)farArg(a))->Item::use()), Result()).v;
}

// 94: Item::anim(), 001C:2161; 4 bytes
static uint32 i94(const char *a)
{
	return ((((Item *)farArg(a))->Item::anim()), Result()).v;
}

// 95: Item::cachein(), 001C:24E2; 4 bytes
static uint32 i95(const char *a)
{
	return ((((Item *)farArg(a))->Item::cachein()), Result()).v;
}

// 96: Item::hit(unsigned short,short), 001C:20D3; 8 bytes
static uint32 i96(const char *a)
{
	return ((((Item *)farArg(a))->Item::hit(u16(a + 4), s16(a + 6))), Result()).v;
}

// 97: Item::gotHit(unsigned short,short), 001C:211A; 8 bytes
static uint32 i97(const char *a)
{
	return ((((Item *)farArg(a))->Item::gotHit(u16(a + 4), s16(a + 6))), Result()).v;
}

// 98: Item::release(), 001C:2455; 4 bytes
static uint32 i98(const char *a)
{
	return ((((Item *)farArg(a))->Item::release()), Result()).v;
}

// 99: Item::equip(), 001C:2484; 4 bytes
static uint32 i99(const char *a)
{
	return ((((Item *)farArg(a))->Item::equip()), Result()).v;
}

// 100: Item::unequip(), 001C:24B3; 4 bytes
static uint32 i100(const char *a)
{
	return ((((Item *)farArg(a))->Item::unequip()), Result()).v;
}

// 101: Item::combine(), 001C:2519; 4 bytes
static uint32 i101(const char *a)
{
	return ((((Item *)farArg(a))->Item::combine()), Result()).v;
}

// 102: Item::calledFromAnim(), 001C:2548; 4 bytes
static uint32 i102(const char *a)
{
	return ((((Item *)farArg(a))->Item::calledFromAnim()), Result()).v;
}

// 103: Item::enterFastArea(), 001C:2577; 4 bytes
static uint32 i103(const char *a)
{
	return ((((Item *)farArg(a))->Item::enterFastArea()), Result()).v;
}

// 104: Item::leaveFastArea(), 001C:26B3; 4 bytes
static uint32 i104(const char *a)
{
	return ((((Item *)farArg(a))->Item::leaveFastArea()), Result()).v;
}

// 105: Item::cast(unsigned short), 001C:280B; 6 bytes
static uint32 i105(const char *a)
{
	return ((((Item *)farArg(a))->Item::cast(u16(a + 4))), Result()).v;
}

// 106: Item::justMoved(), 001C:283E; 4 bytes
static uint32 i106(const char *a)
{
	return ((((Item *)farArg(a))->Item::justMoved()), Result()).v;
}

// 107: Item::AvatarStoleSomething(unsigned short), 001C:28DD; 6 bytes
static uint32 i107(const char *a)
{
	return ((((Item *)farArg(a))->Item::AvatarStoleSomething(u16(a + 4))), Result()).v;
}

// 108: Item::animGetHit(unsigned short), 001C:286D; 6 bytes
static uint32 i108(const char *a)
{
	return ((((Item *)farArg(a))->Item::animGetHit(u16(a + 4))), Result()).v;
}

// 109: Item::guardianBark(int), 001C:28A0; 6 bytes
static uint32 i109(const char *a)
{
	return ((((Item *)farArg(a))->Item::guardianBark((int)s16(a + 4))), Result()).v;
}

// 110: Book::read(char far*), 0015:077A; 8 bytes
static uint32 i110(const char *a)
{
	return ((((Book *)farArg(a))->Book::read((char *)farArg(a + 4))), Result()).v;
}

// 111: Scroll::read(char far*), 0015:07BE; 8 bytes
static uint32 i111(const char *a)
{
	return ((((Scroll *)farArg(a))->Scroll::read((char *)farArg(a + 4))), Result()).v;
}

// 112: Grave::read(short,char far*), 0014:06F5; 10 bytes
static uint32 i112(const char *a)
{
	return ((((Grave *)farArg(a))->Grave::read(s16(a + 4), (char *)farArg(a + 6))), Result()).v;
}

// 113: Plaque::read(short,char far*), 0014:073A; 10 bytes
static uint32 i113(const char *a)
{
	return ((((Plaque *)farArg(a))->Plaque::read(s16(a + 4), (char *)farArg(a + 6))), Result()).v;
}

// 114: Egg::getEggXRange(), 0016:0514; 4 bytes
static uint32 i114(const char *a)
{
	return ((((Egg *)farArg(a))->Egg::getEggXRange()), Result()).v;
}

// 115: Egg::getEggYRange(), 0016:0533; 4 bytes
static uint32 i115(const char *a)
{
	return ((((Egg *)farArg(a))->Egg::getEggYRange()), Result()).v;
}

// 116: Egg::setEggXRange(unsigned short), 0016:0552; 6 bytes
static uint32 i116(const char *a)
{
	return ((((Egg *)farArg(a))->Egg::setEggXRange(u16(a + 4))), Result()).v;
}

// 117: Egg::setEggYRange(unsigned short), 0016:0587; 6 bytes
static uint32 i117(const char *a)
{
	return ((((Egg *)farArg(a))->Egg::setEggYRange(u16(a + 4))), Result()).v;
}

// 118: Egg::getEggId(), 0016:05BC; 4 bytes
static uint32 i118(const char *a)
{
	return ((((Egg *)farArg(a))->Egg::getEggId()), Result()).v;
}

// 119: Egg::setEggId(unsigned short), 0016:05D8; 6 bytes
static uint32 i119(const char *a)
{
	return ((((Egg *)farArg(a))->Egg::setEggId(u16(a + 4))), Result()).v;
}

// 120: Egg::hatch(), 0016:05F4; 4 bytes
static uint32 i120(const char *a)
{
	return ((((Egg *)farArg(a))->Egg::hatch()), Result()).v;
}

// 121: MonsterEgg::hatch(), 001F:0000; 4 bytes
static uint32 i121(const char *a)
{
	return ((((MonsterEgg *)farArg(a))->MonsterEgg::hatch()), Result()).v;
}

// 122: MonsterEgg::getMonId(), 001F:01E9; 4 bytes
static uint32 i122(const char *a)
{
	return ((((MonsterEgg *)farArg(a))->MonsterEgg::getMonId()), Result()).v;
}

// 123: MonsterEgg::getActivity(), 001F:022F; 4 bytes
static uint32 i123(const char *a)
{
	return ((((MonsterEgg *)farArg(a))->MonsterEgg::getActivity()), Result()).v;
}

// 124: MonsterEgg::getShapeType(), 001F:0272; 4 bytes
static uint32 i124(const char *a)
{
	return ((((MonsterEgg *)farArg(a))->MonsterEgg::getShapeType()), Result()).v;
}

// 125: MonsterEgg::setMonId(short), 001F:01FD; 6 bytes
static uint32 i125(const char *a)
{
	return ((((MonsterEgg *)farArg(a))->MonsterEgg::setMonId(s16(a + 4))), Result()).v;
}

// 126: MonsterEgg::setActivity(short), 001F:0243; 6 bytes
static uint32 i126(const char *a)
{
	return ((((MonsterEgg *)farArg(a))->MonsterEgg::setActivity(s16(a + 4))), Result()).v;
}

// 127: MonsterEgg::setShapeType(short), 001F:0286; 6 bytes
static uint32 i127(const char *a)
{
	return ((((MonsterEgg *)farArg(a))->MonsterEgg::setShapeType(s16(a + 4))), Result()).v;
}

// 128: Npc::isBusy(), 0020:0260; 4 bytes
static uint32 i128(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::isBusy()), Result()).v;
}

// 129: Npc::areEnemiesNear(), 0020:19CF; 4 bytes
static uint32 i129(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::areEnemiesNear()), Result()).v;
}

// 130: Npc::isInCombat(), 0020:1AC9; 4 bytes
static uint32 i130(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::isInCombat()), Result()).v;
}

// 131: Npc::setInCombat(), 0020:2F83; 4 bytes
static uint32 i131(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::setInCombat()), Result()).v;
}

// 132: Npc::clrInCombat(), 0020:303C; 4 bytes
static uint32 i132(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::clrInCombat()), Result()).v;
}

// 133: Npc::setTarget(unsigned short), 0020:1908; 6 bytes
static uint32 i133(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::setTarget(u16(a + 4))), Result()).v;
}

// 134: Npc::getTarget(), 0020:198D; 4 bytes
static uint32 i134(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::getTarget()), Result()).v;
}

// 135: Npc::setAlignment(unsigned char), 0020:1AE9; 6 bytes
static uint32 i135(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::setAlignment((unsigned char)a[4])), Result()).v;
}

// 136: Npc::getAlignment(), 0020:1B29; 4 bytes
static uint32 i136(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::getAlignment()), Result()).v;
}

// 137: Npc::setEnemyAlignment(unsigned char), 0020:1B45; 6 bytes
static uint32 i137(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::setEnemyAlignment((unsigned char)a[4])), Result()).v;
}

// 138: Npc::getEnemyAlignment(), 0020:1B85; 4 bytes
static uint32 i138(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::getEnemyAlignment()), Result()).v;
}

// 139: Npc::isEnemy(unsigned short), 0020:2228; 6 bytes
static uint32 i139(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::isEnemy(u16(a + 4))), Result()).v;
}

// 140: Npc::isDead(), 0020:1BA1; 4 bytes
static uint32 i140(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::isDead()), Result()).v;
}

// 141: Npc::setDead(), 0020:1BD2; 4 bytes
static uint32 i141(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::setDead()), Result()).v;
}

// 142: Npc::clrDead(), 0020:1BED; 4 bytes
static uint32 i142(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::clrDead()), Result()).v;
}

// 143: Npc::isImmortal(), 0020:1D3F; 4 bytes
static uint32 i143(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::isImmortal()), Result()).v;
}

// 144: Npc::setImmortal(), 0020:1D5F; 4 bytes
static uint32 i144(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::setImmortal()), Result()).v;
}

// 145: Npc::clrImmortal(), 0020:1D86; 4 bytes
static uint32 i145(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::clrImmortal()), Result()).v;
}

// 146: Npc::isWithstandDeath(), 0020:21D2; 4 bytes
static uint32 i146(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::isWithstandDeath()), Result()).v;
}

// 147: Npc::setWithstandDeath(), 0020:21F2; 4 bytes
static uint32 i147(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::setWithstandDeath()), Result()).v;
}

// 148: Npc::clrWithstandDeath(), 0020:220D; 4 bytes
static uint32 i148(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::clrWithstandDeath()), Result()).v;
}

// 149: Npc::isFeignDeath(), 0020:1E64; 4 bytes
static uint32 i149(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::isFeignDeath()), Result()).v;
}

// 150: Npc::setFeignDeath(), 0020:1E84; 4 bytes
static uint32 i150(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::setFeignDeath()), Result()).v;
}

// 151: Npc::clrFeignDeath(), 0020:1F2C; 4 bytes
static uint32 i151(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::clrFeignDeath()), Result()).v;
}

// 152: Npc::freeEquip(unsigned short), 0020:2696; 6 bytes
static uint32 i152(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::freeEquip(u16(a + 4))), Result()).v;
}

// 153: Npc::clearEquip(), 0020:2736; 4 bytes
static uint32 i153(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::clearEquip()), Result()).v;
}

// 154: Npc::getNpcSlot(), 0020:1C8A; 0 bytes
static uint32 i154(const char *a)
{
	(void)a;
	return ((Npc::getNpcSlot()), Result()).v;
}

// 155: Npc::freeNpcSlot(), 0020:1CDE; 4 bytes
static uint32 i155(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::freeNpcSlot()), Result()).v;
}

// 156: Npc::getDir(), 0020:349A; 4 bytes
static uint32 i156(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::getDir()), Result()).v;
}

// 157: Npc::getMap(), 0020:288C; 4 bytes
static uint32 i157(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::getMap()), Result()).v;
}

// 158: Npc::teleport(unsigned short,unsigned short,unsigned char,unsigned char), 0020:276B; 12 bytes
static uint32 i158(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::teleport(u16(a + 4), u16(a + 6), (unsigned char)a[8], (unsigned char)a[10])), Result()).v;
}

// 159: Npc::doAnim(AnimSet,short,short,unsigned char), 0020:0276; 12 bytes
static uint32 i159(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::doAnim((AnimSet)s16(a + 4), s16(a + 6), s16(a + 8), (unsigned char)a[10])), Result()).v;
}

// 160: Npc::getLastAnimSet(), 0020:34B4; 4 bytes
static uint32 i160(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::getLastAnimSet()), Result()).v;
}

// 161: Npc::pathfind(unsigned short,unsigned short,unsigned short,unsigned short), 0020:1C08; 12 bytes
static uint32 i161(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::pathfind(u16(a + 4), u16(a + 6), u16(a + 8), u16(a + 10))), Result()).v;
}

// 162: Npc::pathfind(unsigned short,unsigned short), 0020:1C5C; 8 bytes
static uint32 i162(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::pathfind(u16(a + 4), u16(a + 6))), Result()).v;
}

// 163: Npc::getStr(), 0020:332B; 4 bytes
static uint32 i163(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::getStr()), Result()).v;
}

// 164: Npc::getInt(), 0020:335E; 4 bytes
static uint32 i164(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::getInt()), Result()).v;
}

// 165: Npc::getDex(), 0020:3344; 4 bytes
static uint32 i165(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::getDex()), Result()).v;
}

// 166: Npc::getHp(), 0020:3378; 4 bytes
static uint32 i166(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::getHp()), Result()).v;
}

// 167: Npc::getMana(), 0020:3392; 4 bytes
static uint32 i167(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::getMana()), Result()).v;
}

// 168: Npc::setStr(char), 0020:33AC; 6 bytes
static uint32 i168(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::setStr((char)a[4])), Result()).v;
}

// 169: Npc::setInt(char), 0020:33E5; 6 bytes
static uint32 i169(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::setInt((char)a[4])), Result()).v;
}

// 170: Npc::setDex(char), 0020:33C8; 6 bytes
static uint32 i170(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::setDex((char)a[4])), Result()).v;
}

// 171: Npc::setHp(unsigned char), 0020:3402; 6 bytes
static uint32 i171(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::setHp((unsigned char)a[4])), Result()).v;
}

// 172: Npc::setMana(short), 0020:341F; 6 bytes
static uint32 i172(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::setMana(s16(a + 4))), Result()).v;
}

// 173: Npc::create(unsigned short,unsigned short), 0020:230F; 8 bytes
static uint32 i173(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::create(u16(a + 4), u16(a + 6))), Result()).v;
}

// 174: Npc::cSetActivity(Activity), 0020:28E4; 6 bytes
static uint32 i174(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::cSetActivity((Activity)s16(a + 4))), Result()).v;
}

// 175: Npc::setAirWalkEnabled(unsigned char), 0020:1CF9; 6 bytes
static uint32 i175(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::setAirWalkEnabled((unsigned char)a[4])), Result()).v;
}

// 176: Npc::getAirWalkEnabled(), 0020:1D22; 4 bytes
static uint32 i176(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::getAirWalkEnabled()), Result()).v;
}

// 177: Npc::schedule(unsigned long), 0020:296E; 8 bytes
static uint32 i177(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::schedule((uint32)s32(a + 4))), Result()).v;
}

// 178: Npc::getEquip(short), 0020:2591; 6 bytes
static uint32 i178(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::getEquip(s16(a + 4))), Result()).v;
}

// 179: Npc::setEquip(short,unsigned short), 0020:25C4; 8 bytes
static uint32 i179(const char *a)
{
	return ((((Npc *)farArg(a))->Npc::setEquip(s16(a + 4), u16(a + 6))), Result()).v;
}

// 180: closeAllGumps(), 0069:0000; 0 bytes
static uint32 i180(const char *a)
{
	(void)a;
	return ((::closeAllGumps()), Result()).v;
}

// 181: Camera::scrollTo(unsigned short,unsigned short,unsigned char,int), 0052:206C; 8 bytes
static uint32 i181(const char *a)
{
	return ((Camera::scrollTo(u16(a + 0), u16(a + 2), (unsigned char)a[4], (int)s16(a + 6))), Result()).v;
}

// 182: urandom(int), 0003:0393; 2 bytes
static uint32 i182(const char *a)
{
	return ((::urandom((int)s16(a + 0))), Result()).v;
}

// 183: rndRange(short,short), 0003:03B2; 4 bytes
static uint32 i183(const char *a)
{
	return ((::rndRange(s16(a + 0), s16(a + 2))), Result()).v;
}

// 184: castGrantPeaceSpell(), 008F:05D4; 0 bytes
static uint32 i184(const char *a)
{
	(void)a;
	return ((::castGrantPeaceSpell()), Result()).v;
}

// 185: numToStr(unsigned short), 007D:0000; 2 bytes
static uint32 i185(const char *a)
{
	return ((::numToStr(u16(a + 0))), Result()).v;
}

// 186: strToNum(char far*), 007D:0027; 4 bytes
static uint32 i186(const char *a)
{
	return ((::strToNum((char *)farArg(a + 0))), Result()).v;
}

// 187: playMusic(char), 0049:1A6D; 2 bytes
static uint32 i187(const char *a)
{
	return ((::playMusic((char)a[0])), Result()).v;
}

// 188: getName(), 0020:343C; 0 bytes
static uint32 i188(const char *a)
{
	(void)a;
	return ((::getName()), Result()).v;
}

// 189: igniteChaos(unsigned short,unsigned short,unsigned char), 0089:1552; 6 bytes
static uint32 i189(const char *a)
{
	return ((::igniteChaos(u16(a + 0), u16(a + 2), (unsigned char)a[4])), Result()).v;
}

// 190: Camera::setCenterOn(unsigned short), 0052:29C0; 2 bytes
static uint32 i190(const char *a)
{
	return ((Camera::setCenterOn(u16(a + 0))), Result()).v;
}

// 191: Camera::move_to(unsigned short,unsigned short,unsigned char,short), 0052:0E1A; 8 bytes
static uint32 i191(const char *a)
{
	return ((Camera::move_to(u16(a + 0), u16(a + 2), (unsigned char)a[4], s16(a + 6))), Result()).v;
}

// 192: Camera::move_rel(int,int,int), 0052:29CB; 6 bytes
static uint32 i192(const char *a)
{
	return ((Camera::move_rel((int)s16(a + 0), (int)s16(a + 2), (int)s16(a + 4))), Result()).v;
}

// 193: Camera::set_roof(short), 0052:29EE; 2 bytes
static uint32 i193(const char *a)
{
	return ((Camera::set_roof(s16(a + 0))), Result()).v;
}

// 194: Camera::roof(), 0052:2C09; 0 bytes
static uint32 i194(const char *a)
{
	(void)a;
	return ((Camera::roof()), Result()).v;
}

// 195: Camera::getX(), 0052:2BF1; 0 bytes
static uint32 i195(const char *a)
{
	(void)a;
	return ((Camera::getX()), Result()).v;
}

// 196: Camera::getY(), 0052:2BF9; 0 bytes
static uint32 i196(const char *a)
{
	(void)a;
	return ((Camera::getY()), Result()).v;
}

// 197: Camera::getZ(), 0052:2C01; 0 bytes
static uint32 i197(const char *a)
{
	(void)a;
	return ((Camera::getZ()), Result()).v;
}

// 198: Camera::startQuake(short), 0052:25B6; 2 bytes
static uint32 i198(const char *a)
{
	return ((Camera::startQuake(s16(a + 0))), Result()).v;
}

// 199: Camera::stopQuake(), 0052:25C1; 0 bytes
static uint32 i199(const char *a)
{
	(void)a;
	return ((Camera::stopQuake()), Result()).v;
}

// 200: Camera::invertScreen(unsigned char), 0052:28BE; 2 bytes
static uint32 i200(const char *a)
{
	return ((Camera::invertScreen((unsigned char)a[0])), Result()).v;
}

// 201: U8MousePointer::getDir(), 0075:062E; 0 bytes
static uint32 i201(const char *a)
{
	(void)a;
	return ((U8MousePointer::getDir()), Result()).v;
}

// 202: Kernel::getNumProcesses(unsigned short,ProcessType), 0082:08C3; 4 bytes
static uint32 i202(const char *a)
{
	return ((Kernel::getNumProcesses(u16(a + 0), (ProcessType)s16(a + 2))), Result()).v;
}

// 203: Kernel::resetRef(unsigned short,ProcessType), 0082:0B65; 4 bytes
static uint32 i203(const char *a)
{
	return ((Kernel::resetRef(u16(a + 0), (ProcessType)s16(a + 2))), Result()).v;
}

// 204: teleportToEgg(short,int,unsigned char), 0016:04EB; 6 bytes
static uint32 i204(const char *a)
{
	return ((::teleportToEgg(s16(a + 0), (int)s16(a + 2), (unsigned char)a[4])), Result()).v;
}

// 205: resetRef(unsigned short,unsigned short), 007E:151A; 4 bytes
static uint32 i205(const char *a)
{
	return ((::resetRef(u16(a + 0), u16(a + 2))), Result()).v;
}

// 206: setRef(unsigned short,unsigned short,unsigned short), 007E:152D; 6 bytes
static uint32 i206(const char *a)
{
	return ((::setRef(u16(a + 0), u16(a + 2), u16(a + 4))), Result()).v;
}

// 207: getAvatarInStasis(), 0020:3455; 0 bytes
static uint32 i207(const char *a)
{
	(void)a;
	return ((::getAvatarInStasis()), Result()).v;
}

// 208: setAvatarInStasis(short), 0020:345D; 2 bytes
static uint32 i208(const char *a)
{
	return ((::setAvatarInStasis(s16(a + 0))), Result()).v;
}

// 209: getEtherealTop(), 001D:2C23; 0 bytes
static uint32 i209(const char *a)
{
	(void)a;
	return ((::getEtherealTop()), Result()).v;
}

// 210: getCurrentTimerTick(), 000A:0000; 0 bytes
static uint32 i210(const char *a)
{
	(void)a;
	return ((::getCurrentTimerTick()), Result()).v;
}

// 211: canGetThere(unsigned short,unsigned short,unsigned short), 0090:0D78; 6 bytes
static uint32 i211(const char *a)
{
	return ((::canGetThere(u16(a + 0), u16(a + 2), u16(a + 4))), Result()).v;
}

// 212: canExistAt(unsigned short,unsigned short,unsigned short,unsigned short,unsigned char,unsigned short,short), 000D:10C9; 14 bytes
static uint32 i212(const char *a)
{
	return ((::canExistAt(u16(a + 0), u16(a + 2), u16(a + 4), u16(a + 6), (unsigned char)a[8], u16(a + 10), s16(a + 12))), Result()).v;
}

// 213: createSprite(short,short,short,short,short,short,unsigned short,unsigned short,unsigned char), 0087:0000; 18 bytes
static uint32 i213(const char *a)
{
	return ((::createSprite(s16(a + 0), s16(a + 2), s16(a + 4), s16(a + 6), s16(a + 8), s16(a + 10), u16(a + 12), u16(a + 14), (unsigned char)a[16])), Result()).v;
}

// 214: createSprite(short,short,short,short,unsigned short,unsigned short,unsigned char), 0087:005A; 14 bytes
static uint32 i214(const char *a)
{
	return ((::createSprite(s16(a + 0), s16(a + 2), s16(a + 4), s16(a + 6), u16(a + 8), u16(a + 10), (unsigned char)a[12])), Result()).v;
}

// 215: getFamilyOfType(unsigned short), 0021:05DF; 2 bytes
static uint32 i215(const char *a)
{
	return ((::getFamilyOfType(u16(a + 0))), Result()).v;
}

// 216: TimeInGameHours(), 0005:0363; 0 bytes
static uint32 i216(const char *a)
{
	(void)a;
	return ((::TimeInGameHours()), Result()).v;
}

// 217: TimeInMinutes(), 0005:0349; 0 bytes
static uint32 i217(const char *a)
{
	(void)a;
	return ((::TimeInMinutes()), Result()).v;
}

// 218: TimeInSeconds(), 0005:032F; 0 bytes
static uint32 i218(const char *a)
{
	(void)a;
	return ((::TimeInSeconds()), Result()).v;
}

// 219: SetTimeInGameHours(short), 0005:03AF; 2 bytes
static uint32 i219(const char *a)
{
	return ((::SetTimeInGameHours(s16(a + 0))), Result()).v;
}

// 220: SetTimeInMinutes(long), 0005:038F; 4 bytes
static uint32 i220(const char *a)
{
	return ((::SetTimeInMinutes(s32(a + 0))), Result()).v;
}

// 221: SetTimeInSeconds(long), 0005:0372; 4 bytes
static uint32 i221(const char *a)
{
	return ((::SetTimeInSeconds(s32(a + 0))), Result()).v;
}

// 222: FadeToBlack(), 0010:1047; 0 bytes
static uint32 i222(const char *a)
{
	(void)a;
	return ((::FadeToBlack()), Result()).v;
}

// 223: FadeFromBlack(), 0010:107B; 0 bytes
static uint32 i223(const char *a)
{
	(void)a;
	return ((::FadeFromBlack()), Result()).v;
}

// 224: FadeToPalette(short,short), 0010:10A5; 4 bytes
static uint32 i224(const char *a)
{
	return ((::FadeToPalette(s16(a + 0), s16(a + 2))), Result()).v;
}

// 225: LightningBolt(), 0010:10D0; 0 bytes
static uint32 i225(const char *a)
{
	(void)a;
	return ((::LightningBolt()), Result()).v;
}

// 226: FadeToWhite(), 0010:11C9; 0 bytes
static uint32 i226(const char *a)
{
	(void)a;
	return ((::FadeToWhite()), Result()).v;
}

// 227: FadeFromWhite(), 0010:11FD; 0 bytes
static uint32 i227(const char *a)
{
	(void)a;
	return ((::FadeFromWhite()), Result()).v;
}

// 228: playEndgame(), 006B:1101; 0 bytes
static uint32 i228(const char *a)
{
	(void)a;
	return ((::playEndgame()), Result()).v;
}

// 229: FeedAvatar(short), 0003:01D5; 2 bytes
static uint32 i229(const char *a)
{
	return ((::FeedAvatar(s16(a + 0))), Result()).v;
}

// 230: AccumulateStrength(short), 0020:36BA; 2 bytes
static uint32 i230(const char *a)
{
	return ((::AccumulateStrength(s16(a + 0))), Result()).v;
}

// 231: AccumulateIntelligence(short), 0020:36CD; 2 bytes
static uint32 i231(const char *a)
{
	return ((::AccumulateIntelligence(s16(a + 0))), Result()).v;
}

// 232: AccumulateDexterity(short), 0020:36E0; 2 bytes
static uint32 i232(const char *a)
{
	return ((::AccumulateDexterity(s16(a + 0))), Result()).v;
}

// 233: ClrAvatarInCombat(), 0020:3309; 0 bytes
static uint32 i233(const char *a)
{
	(void)a;
	return ((::ClrAvatarInCombat()), Result()).v;
}

// 234: SetAvatarInCombat(), 0020:32F9; 0 bytes
static uint32 i234(const char *a)
{
	(void)a;
	return ((::SetAvatarInCombat()), Result()).v;
}

// 235: IsAvatarInCombat(), 0020:3319; 0 bytes
static uint32 i235(const char *a)
{
	(void)a;
	return ((::IsAvatarInCombat()), Result()).v;
}

// 236: playSFX(int), 0049:16F4; 2 bytes
static uint32 i236(const char *a)
{
	return ((::playSFX((int)s16(a + 0))), Result()).v;
}

// 237: playSFX(int,unsigned char), 0049:170C; 4 bytes
static uint32 i237(const char *a)
{
	return ((::playSFX((int)s16(a + 0), (unsigned char)a[2])), Result()).v;
}

// 238: playSFX(int,int,unsigned short), 0049:176B; 6 bytes
static uint32 i238(const char *a)
{
	return ((::playSFX((int)s16(a + 0), (int)s16(a + 2), u16(a + 4))), Result()).v;
}

// 239: playAmbientSFX(int), 0049:1786; 2 bytes
static uint32 i239(const char *a)
{
	return ((::playAmbientSFX((int)s16(a + 0))), Result()).v;
}

// 240: playAmbientSFX(int,int), 0049:179E; 4 bytes
static uint32 i240(const char *a)
{
	return ((::playAmbientSFX((int)s16(a + 0), (int)s16(a + 2))), Result()).v;
}

// 241: playAmbientSFX(int,int,unsigned short), 0049:17B8; 6 bytes
static uint32 i241(const char *a)
{
	return ((::playAmbientSFX((int)s16(a + 0), (int)s16(a + 2), u16(a + 4))), Result()).v;
}

// 242: isSFXPlaying(int), 0049:18B7; 2 bytes
static uint32 i242(const char *a)
{
	return ((::isSFXPlaying((int)s16(a + 0))), Result()).v;
}

// 243: setVolumeSFX(int,int), 0049:1840; 4 bytes
static uint32 i243(const char *a)
{
	return ((::setVolumeSFX((int)s16(a + 0), (int)s16(a + 2))), Result()).v;
}

// 244: stopSFX(int), 0049:17F9; 2 bytes
static uint32 i244(const char *a)
{
	return ((::stopSFX((int)s16(a + 0))), Result()).v;
}

// 245: stopSFX(int,unsigned short), 0049:17D3; 4 bytes
static uint32 i245(const char *a)
{
	return ((::stopSFX((int)s16(a + 0), u16(a + 2))), Result()).v;
}

// 246: soundInit(int,int,int), 0049:0F6B; 6 bytes
static uint32 i246(const char *a)
{
	return ((::soundInit((int)s16(a + 0), (int)s16(a + 2), (int)s16(a + 4))), Result()).v;
}

// 247: soundDeInit(), 0049:1083; 0 bytes
static uint32 i247(const char *a)
{
	(void)a;
	return ((::soundDeInit()), Result()).v;
}

// 248: musicStop(), 0029:19FC; 0 bytes
static uint32 i248(const char *a)
{
	(void)a;
	return ((::musicStop()), Result()).v;
}

// 249: musicSlowStop(), 0029:1A01; 0 bytes
static uint32 i249(const char *a)
{
	(void)a;
	return ((::musicSlowStop()), Result()).v;
}

// 250: musicPlay(int), 0029:19D9; 2 bytes
static uint32 i250(const char *a)
{
	return ((::musicPlay((int)s16(a + 0))), Result()).v;
}

// 251: TonysBalls(short,short,unsigned short,unsigned short,unsigned short), 0026:0B61; 10 bytes
static uint32 i251(const char *a)
{
	return ((::TonysBalls(s16(a + 0), s16(a + 2), u16(a + 4), u16(a + 6), u16(a + 8))), Result()).v;
}

// 252: AvatarCanCheat(), 0020:36F3; 0 bytes
static uint32 i252(const char *a)
{
	(void)a;
	return ((::AvatarCanCheat()), Result()).v;
}

// 253: MakeAvatarACheater(), 0020:36FB; 0 bytes
static uint32 i253(const char *a)
{
	(void)a;
	return ((::MakeAvatarACheater()), Result()).v;
}

// 254: isGameRunning(), 0054:1873; 0 bytes
static uint32 i254(const char *a)
{
	(void)a;
	return ((::isGameRunning()), Result()).v;
}

static uint32 (*const intrinsics[])(const char *) =
{
	i0,	// target()
	i1,	// Item::getNext()
	i2,	// Item::touch()
	i3,	// Item::getX()
	i4,	// Item::getY()
	i5,	// Item::getZ()
	i6,	// Item::getCX()
	i7,	// Item::getCY()
	i8,	// Item::getCZ()
	i9,	// Item::getGumpX()
	i10,	// Item::getGumpY()
	i11,	// Item::setGumpXY(short,short)
	i12,	// Item::getPoint(WorldPoint far&)
	i13,	// Item::getType()
	i14,	// Item::setType(unsigned short)
	i15,	// Item::getFrame()
	i16,	// Item::setFrame(unsigned short)
	i17,	// Item::getQuality()
	i18,	// Item::getUnkEggType()
	i19,	// Item::getQuantity()
	i20,	// Item::getContents()
	i21,	// Item::getContainer()
	i22,	// Item::getRootContainer()
	i23,	// Item::getGlobNum()
	i24,	// Item::setGlobNum(unsigned int)
	i25,	// Item::getQ()
	i26,	// Item::setQ(unsigned int)
	i27,	// Item::setQuality(short)
	i28,	// Item::setUnkEggType(short)
	i29,	// Item::setQuantity(short)
	i30,	// Item::getFamily()
	i31,	// Item::getTypeFlag(short)
	i32,	// Item::getStatus()
	i33,	// Item::orStatus(short)
	i34,	// Item::andStatus(short)
	i35,	// Item::getFootpad(short far&,short far&,short far&)
	i36,	// Item::touches(unsigned short)
	i37,	// Item::overlaps(unsigned short)
	i38,	// Item::overlapsXY(unsigned short)
	i39,	// Item::isOn(unsigned short)
	i40,	// Item::isCompletelyOn(unsigned short)
	i41,	// Item::isAbove(unsigned short)
	i42,	// Item::isUnder(unsigned short)
	i43,	// Item::ascend(short)
	i44,	// Item::getWeight()
	i45,	// Item::getWeightIncludingContents()
	i46,	// Item::getSurfaceWeight()
	i47,	// Item::getVolume()
	i48,	// Item::getCapacity()
	i49,	// Item::legal_create(unsigned short,unsigned short,unsigned short,unsigned short,unsigned short)
	i50,	// Item::create(unsigned short,unsigned short)
	i51,	// Item::legal_create(unsigned short,unsigned short,WorldPoint far&)
	i52,	// Item::legal_create(unsigned short,unsigned short,unsigned short,short)
	i53,	// Item::push()
	i54,	// Item::pop(unsigned short,unsigned short,unsigned char)
	i55,	// Item::pop(unsigned short)
	i56,	// Item::pop()
	i57,	// Item::popToEnd(unsigned short)
	i58,	// Item::destroy()
	i59,	// Item::removeContents()
	i60,	// Item::destroyContents()
	i61,	// Item::isExplosive()
	i62,	// Item::move(unsigned short,unsigned short,unsigned char)
	i63,	// Item::move(WorldPoint far&)
	i64,	// Item::legal_move(WorldPoint far&,unsigned short,unsigned short)
	i65,	// Item::legal_move(unsigned short far&,unsigned short)
	i66,	// Item::isNpc()
	i67,	// Item::isInNpc()
	i68,	// Item::hurl(short,short,short,short)
	i69,	// Item::shoot(WorldPoint far&,short,short)
	i70,	// Item::fall()
	i71,	// Item::grab()
	i72,	// Item::findTarget(int,int)
	i73,	// Item::bark(char far*)
	i74,	// Item::ask(unsigned short)
	i75,	// Item::getSliderInput(int,int,int)
	i76,	// Item::openGump(short)
	i77,	// Item::closeGump()
	i78,	// Item::isGumpOpen()
	i79,	// Item::getNpcArray()
	i80,	// Item::getMapArray()
	i81,	// Item::setNpcArray(short)
	i82,	// Item::setMapArray(short)
	i83,	// Item::receiveHit(unsigned short,char,short,unsigned short)
	i84,	// Item::explode()
	i85,	// Item::canReach(unsigned short,short)
	i86,	// Item::getRange(unsigned short)
	i87,	// Item::getRange(unsigned short,unsigned short,unsigned short)
	i88,	// Item::getDirToCoords(unsigned short,unsigned short)
	i89,	// Item::getDirFromCoords(unsigned short,unsigned short)
	i90,	// Item::getDirToItem(unsigned short)
	i91,	// Item::getDirFromItem(unsigned short)
	i92,	// Item::look()
	i93,	// Item::use()
	i94,	// Item::anim()
	i95,	// Item::cachein()
	i96,	// Item::hit(unsigned short,short)
	i97,	// Item::gotHit(unsigned short,short)
	i98,	// Item::release()
	i99,	// Item::equip()
	i100,	// Item::unequip()
	i101,	// Item::combine()
	i102,	// Item::calledFromAnim()
	i103,	// Item::enterFastArea()
	i104,	// Item::leaveFastArea()
	i105,	// Item::cast(unsigned short)
	i106,	// Item::justMoved()
	i107,	// Item::AvatarStoleSomething(unsigned short)
	i108,	// Item::animGetHit(unsigned short)
	i109,	// Item::guardianBark(int)
	i110,	// Book::read(char far*)
	i111,	// Scroll::read(char far*)
	i112,	// Grave::read(short,char far*)
	i113,	// Plaque::read(short,char far*)
	i114,	// Egg::getEggXRange()
	i115,	// Egg::getEggYRange()
	i116,	// Egg::setEggXRange(unsigned short)
	i117,	// Egg::setEggYRange(unsigned short)
	i118,	// Egg::getEggId()
	i119,	// Egg::setEggId(unsigned short)
	i120,	// Egg::hatch()
	i121,	// MonsterEgg::hatch()
	i122,	// MonsterEgg::getMonId()
	i123,	// MonsterEgg::getActivity()
	i124,	// MonsterEgg::getShapeType()
	i125,	// MonsterEgg::setMonId(short)
	i126,	// MonsterEgg::setActivity(short)
	i127,	// MonsterEgg::setShapeType(short)
	i128,	// Npc::isBusy()
	i129,	// Npc::areEnemiesNear()
	i130,	// Npc::isInCombat()
	i131,	// Npc::setInCombat()
	i132,	// Npc::clrInCombat()
	i133,	// Npc::setTarget(unsigned short)
	i134,	// Npc::getTarget()
	i135,	// Npc::setAlignment(unsigned char)
	i136,	// Npc::getAlignment()
	i137,	// Npc::setEnemyAlignment(unsigned char)
	i138,	// Npc::getEnemyAlignment()
	i139,	// Npc::isEnemy(unsigned short)
	i140,	// Npc::isDead()
	i141,	// Npc::setDead()
	i142,	// Npc::clrDead()
	i143,	// Npc::isImmortal()
	i144,	// Npc::setImmortal()
	i145,	// Npc::clrImmortal()
	i146,	// Npc::isWithstandDeath()
	i147,	// Npc::setWithstandDeath()
	i148,	// Npc::clrWithstandDeath()
	i149,	// Npc::isFeignDeath()
	i150,	// Npc::setFeignDeath()
	i151,	// Npc::clrFeignDeath()
	i152,	// Npc::freeEquip(unsigned short)
	i153,	// Npc::clearEquip()
	i154,	// Npc::getNpcSlot()
	i155,	// Npc::freeNpcSlot()
	i156,	// Npc::getDir()
	i157,	// Npc::getMap()
	i158,	// Npc::teleport(unsigned short,unsigned short,unsigned char,unsigned char)
	i159,	// Npc::doAnim(AnimSet,short,short,unsigned char)
	i160,	// Npc::getLastAnimSet()
	i161,	// Npc::pathfind(unsigned short,unsigned short,unsigned short,unsigned short)
	i162,	// Npc::pathfind(unsigned short,unsigned short)
	i163,	// Npc::getStr()
	i164,	// Npc::getInt()
	i165,	// Npc::getDex()
	i166,	// Npc::getHp()
	i167,	// Npc::getMana()
	i168,	// Npc::setStr(char)
	i169,	// Npc::setInt(char)
	i170,	// Npc::setDex(char)
	i171,	// Npc::setHp(unsigned char)
	i172,	// Npc::setMana(short)
	i173,	// Npc::create(unsigned short,unsigned short)
	i174,	// Npc::cSetActivity(Activity)
	i175,	// Npc::setAirWalkEnabled(unsigned char)
	i176,	// Npc::getAirWalkEnabled()
	i177,	// Npc::schedule(unsigned long)
	i178,	// Npc::getEquip(short)
	i179,	// Npc::setEquip(short,unsigned short)
	i180,	// closeAllGumps()
	i181,	// Camera::scrollTo(unsigned short,unsigned short,unsigned char,int)
	i182,	// urandom(int)
	i183,	// rndRange(short,short)
	i184,	// castGrantPeaceSpell()
	i185,	// numToStr(unsigned short)
	i186,	// strToNum(char far*)
	i187,	// playMusic(char)
	i188,	// getName()
	i189,	// igniteChaos(unsigned short,unsigned short,unsigned char)
	i190,	// Camera::setCenterOn(unsigned short)
	i191,	// Camera::move_to(unsigned short,unsigned short,unsigned char,short)
	i192,	// Camera::move_rel(int,int,int)
	i193,	// Camera::set_roof(short)
	i194,	// Camera::roof()
	i195,	// Camera::getX()
	i196,	// Camera::getY()
	i197,	// Camera::getZ()
	i198,	// Camera::startQuake(short)
	i199,	// Camera::stopQuake()
	i200,	// Camera::invertScreen(unsigned char)
	i201,	// U8MousePointer::getDir()
	i202,	// Kernel::getNumProcesses(unsigned short,ProcessType)
	i203,	// Kernel::resetRef(unsigned short,ProcessType)
	i204,	// teleportToEgg(short,int,unsigned char)
	i205,	// resetRef(unsigned short,unsigned short)
	i206,	// setRef(unsigned short,unsigned short,unsigned short)
	i207,	// getAvatarInStasis()
	i208,	// setAvatarInStasis(short)
	i209,	// getEtherealTop()
	i210,	// getCurrentTimerTick()
	i211,	// canGetThere(unsigned short,unsigned short,unsigned short)
	i212,	// canExistAt(unsigned short,unsigned short,unsigned short,unsigned short,unsigned char,unsigned short,short)
	i213,	// createSprite(short,short,short,short,short,short,unsigned short,unsigned short,unsigned char)
	i214,	// createSprite(short,short,short,short,unsigned short,unsigned short,unsigned char)
	i215,	// getFamilyOfType(unsigned short)
	i216,	// TimeInGameHours()
	i217,	// TimeInMinutes()
	i218,	// TimeInSeconds()
	i219,	// SetTimeInGameHours(short)
	i220,	// SetTimeInMinutes(long)
	i221,	// SetTimeInSeconds(long)
	i222,	// FadeToBlack()
	i223,	// FadeFromBlack()
	i224,	// FadeToPalette(short,short)
	i225,	// LightningBolt()
	i226,	// FadeToWhite()
	i227,	// FadeFromWhite()
	i228,	// playEndgame()
	i229,	// FeedAvatar(short)
	i230,	// AccumulateStrength(short)
	i231,	// AccumulateIntelligence(short)
	i232,	// AccumulateDexterity(short)
	i233,	// ClrAvatarInCombat()
	i234,	// SetAvatarInCombat()
	i235,	// IsAvatarInCombat()
	i236,	// playSFX(int)
	i237,	// playSFX(int,unsigned char)
	i238,	// playSFX(int,int,unsigned short)
	i239,	// playAmbientSFX(int)
	i240,	// playAmbientSFX(int,int)
	i241,	// playAmbientSFX(int,int,unsigned short)
	i242,	// isSFXPlaying(int)
	i243,	// setVolumeSFX(int,int)
	i244,	// stopSFX(int)
	i245,	// stopSFX(int,unsigned short)
	i246,	// soundInit(int,int,int)
	i247,	// soundDeInit()
	i248,	// musicStop()
	i249,	// musicSlowStop()
	i250,	// musicPlay(int)
	i251,	// TonysBalls(short,short,unsigned short,unsigned short,unsigned short)
	i252,	// AvatarCanCheat()
	i253,	// MakeAvatarACheater()
	i254,	// isGameRunning()
	noIntrinsic,	// _main
};

int32 port_intrinsic(uint16 number, char *args, int16 argBytes)
{
	(void)argBytes;
	if (number >= sizeof intrinsics / sizeof intrinsics[0])
		port_fatal("usecode called intrinsic %u, which U8.EXE does not have", number);
	return (int32)intrinsics[number](args);
}
