// Which of the running game's item slots each item of an edited map is. The game gives slots out as it
// loads a map, so they are found by shape and place when the map is first seen, and followed from then on:
// an item that is moved, or put in a bag, is still the same one.
#pragma once

#include <QHash>
#include <QVector>

#include <vector>

#include "data/world.h"

class LiveMatch
{
public:
	void clear();
	// The game's memory as it is now. The map must be the one it has loaded.
	void update(const World &world, int map, const ItemCacheFile &game);
	int map() const { return map_; }

	enum State
	{
		Unknown,	// the game has not loaded what puts it there, or it was not in the game when it started
		InPlace,
		Moved,		// elsewhere on the map
		Held,		// in something it was not in, or on somebody
		Gone
	};
	State state(int item) const { return item >= 0 && item < int(states_.size()) ? State(states_[item]) : Unknown; }
	// Its slot, or 0 when the game has it no longer or never had it.
	int slot(int item) const { return item >= 0 && item < int(slots_.size()) ? slots_[item] : 0; }

	// What lies on the game's map that the edited one does not have there, characters always (their source is
	// Npc); record is the slot.
	const QVector<MapItem> &changed() const { return changed_; }
	// The edited map's items that are not where it has them.
	const QVector<int> &missing() const { return missing_; }

private:
	void find(const World &world, const ItemCacheFile &game);
	void inside(const MapData &m, const ItemCacheFile &game, const Shapes &shapes, int item);

	int map_ = -1;
	std::vector<int> slots_;		// by the map's item
	std::vector<uint8_t> had_;		// it had a slot at some time: without one now it is gone
	std::vector<uint8_t> states_;
	QVector<MapItem> changed_;
	QVector<int> missing_;
};
