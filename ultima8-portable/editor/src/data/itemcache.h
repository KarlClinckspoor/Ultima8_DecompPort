// ITEMCACH.DAT, the game's item slots as a saved game keeps them (ItemCache::save, load and
// dumpMapLevel in item/itemcach.cpp): record 0 holds the slot arrays, record 1 the map that was
// loaded, its region lists and the free lists.
#pragma once

#include <QByteArray>

#include <cstdint>
#include <vector>

#include "data/flex.h"

class Shapes;
struct MapItem;

class ItemCacheFile
{
public:
	enum { Slots = 9216, Npcs = 256, Regions = 64, ZGone = 0xfb, ZFree = 0xfe };

	bool parse(const QByteArray &file);
	// The same as the running game has it in memory: record 0 and then record 1 (port/livestate.cpp).
	bool setMemory(const QByteArray &memory);
	// The whole frames of the running game's characters, 16 bits for each slot below Npcs (0xffff: as in the
	// memory, which has the low byte).
	void setNpcFrames(const QByteArray &frames) { npcFrames_ = frames; }
	const QByteArray &npcFrames() const { return npcFrames_; }
	static int memorySize();
	bool valid() const { return valid_; }
	QByteArray bytes() const { return file_; }

	// The map that was loaded when the game was saved; -1 or 0 for none.
	int mapIn() const;
	bool slotFree(int r) const { return z(r) == ZFree; }
	MapItem slot(int r) const;
	// Writes the item's fields into slot r, but not its links: next, x of a contained item, and
	// what holder says is a container's quality (its first item).
	// The status bits the running game keeps for itself (which list the item is in, its open window)
	// stay as the slot has them: the item in the editor may hold them from before the last save.
	void setSlot(int r, const MapItem &item, bool holder);
	// A free slot for a new item (ItemCache::create), or 0 when there is none; and a slot freed
	// (what it held is not).
	int takeSlot();
	void releaseSlot(int r);
	// A character's slot (2 to 255; 1 is the Avatar), taken off the free ones as ItemCache::push does; false
	// when it is not free. releaseNpc frees it with all they carry, wherever they stood.
	bool takeNpc(int n);
	void releaseNpc(int n, const Shapes &shapes);
	// Makes these taken, in this order, all that holder has in it.
	void setContents(int holder, const std::vector<int> &taken);

	// One item changed in place, its slot kept, for a saved game whose running scripts and open bags
	// (KERNEL.DAT, GUMPS.DAT) name items by slot. detach takes it out of its region's list or its
	// container, attach puts it in the region where its x and y are, attachTo last into a container.
	void detach(int r);
	void attach(int r);
	void attachTo(int r, int holder);
	// Characters who are not on the loaded map are in a list of their own.
	void toNpcList(int r);
	// The region whose list has it (x * Regions + y), or -1.
	int regionOf(int r) const;
	// The game had the region's globs put down when it was saved (RegionRectangle::isNeeded).
	bool regionLoaded(int rx, int ry) const;

	// A region's items in list order, and a container's contents in list order.
	std::vector<int> chain(int rx, int ry) const;
	std::vector<int> contents(int r, const Shapes &shapes) const;

	// Loads the map again from its records (16 bytes each, as FIXED.DAT and NONFIXED.DAT have
	// them), as the game does when it goes to a map: the loaded map leaves the slots as
	// dumpMapLevel takes it out, then loadMapLevel puts the records in. No region is marked as
	// loaded, so the game brings in the ones around the camera itself, expanding their globs.
	// The game keeps whatever map the cache says is loaded, so a change to that map has to be
	// made here as well as in the files.
	void reloadMap(int map, const QByteArray &fixedRecords, const QByteArray &nonFixedRecords,
		const Shapes &shapes);

private:
	uint16_t w16(int array, int r) const;
	void s16(int array, int r, uint16_t v);
	uint8_t b8(int array, int r) const;
	void s8(int array, int r, uint8_t v);
	uint16_t z(int r) const { return b8(4, r); }
	uint16_t head(int at) const;
	void setHead(int at, uint16_t v);
	void linkToFree(int r);
	void freeTree(int r, const Shapes &shapes);
	void unloadMap(const Shapes &shapes);
	void loadRecords(int map, const QByteArray &records, const Shapes &shapes);
	void putRecord(int r, const char *p);
	void pushEthereal(int r);
	int popEthereal();

	QByteArray npcFrames_;
	QByteArray file_;
	int slots_ = 0;		// record 0's offset in the file
	int lists_ = 0;		// record 1's
	bool valid_ = false;
};
