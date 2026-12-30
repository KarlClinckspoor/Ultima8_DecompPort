#include "data/livematch.h"

#include <QMultiHash>
#include <QSet>

#include <algorithm>
#include <utility>

void LiveMatch::clear()
{
	map_ = -1;
	slots_.clear();
	had_.clear();
	states_.clear();
	changed_.clear();
	missing_.clear();
}

static quint64 placeOf(const MapItem &i)
{
	return quint64(i.shape) << 40 | quint64(i.z) << 32 | quint64(i.x) << 16 | i.y;
}

static bool samePlace(const MapItem &a, const MapItem &b)
{
	return a.x == b.x && a.y == b.y && a.z == b.z;
}

// What a container linked to a slot holds: each thing is the first in the slot of its shape, one with its
// frame and quality before others.
void LiveMatch::inside(const MapData &m, const ItemCacheFile &game, const Shapes &shapes, int item)
{
	std::vector<int> held = game.contents(slots_[item], shapes);
	for (int pass = 0; pass < 2; pass++)
		for (int c : m.items[item].contents)
		{
			if (slots_[c] || had_[c] || m.items[c].deleted)
				continue;
			const MapItem &want = m.items[c];
			const bool holder = shapes.type(want.shape).family == FamilyContainer;
			for (int &h : held)
				if (const MapItem it = h ? game.slot(h) : MapItem(); h && it.shape == want.shape
					&& (pass || (it.frame == want.frame && (holder || it.quality == want.quality))))
				{
					slots_[c] = h;
					had_[c] = 1;
					h = 0;
					inside(m, game, shapes, c);
					break;
				}
		}
}

void LiveMatch::find(const World &world, const ItemCacheFile &game)
{
	const MapData &m = world.map(map_);
	QSet<int> taken;
	for (int s : slots_)
		if (s)
			taken << s;
	QMultiHash<quint64, int> there;
	for (int rx = 0; rx < ItemCacheFile::Regions; rx++)
		for (int ry = 0; ry < ItemCacheFile::Regions; ry++)
			for (int r : game.chain(rx, ry))
				if (r >= ItemCacheFile::Npcs && !taken.contains(r))
					there.insert(placeOf(game.slot(r)), r);
	for (size_t i = 0; i < m.items.size(); i++)
	{
		const MapItem &it = m.items[i];
		if (slots_[i] || !it.onMap())
			continue;
		if (it.source == MapItem::Npc)
		{
			if (it.record > 0 && it.record < ItemCacheFile::Npcs && !game.slotFree(it.record))
				slots_[i] = it.record;
		}
		else if (auto r = there.find(placeOf(it)); r != there.end())
		{
			slots_[i] = *r;
			there.erase(r);
		}
		if (slots_[i])
		{
			had_[i] = 1;
			inside(m, game, world.shapes(), int(i));
		}
	}
}

void LiveMatch::update(const World &world, int map, const ItemCacheFile &game)
{
	const MapData &m = world.map(map);
	const size_t n = m.items.size();
	if (map != map_)
	{
		clear();
		map_ = map;
	}
	slots_.resize(n);
	had_.resize(n);

	// Those followed are still themselves while their slot has their shape, or something at their place (a
	// door that opened may be of another shape). Land does not go: when much of it has, the game loaded
	// the map anew, and gave every slot out again.
	int land = 0, lost = 0;
	auto still = [&](int i) {
		const MapItem now = game.slot(slots_[i]);
		if (slots_[i] < ItemCacheFile::Npcs)
			return !game.slotFree(slots_[i]);
		// Ground does not move: elsewhere it is another piece, which has the slot now.
		if (world.shapes().type(m.items[i].shape).fixed && !samePlace(now, m.items[i]))
			return false;
		return !game.slotFree(slots_[i]) && (now.shape == m.items[i].shape || (!now.contained() && samePlace(now, m.items[i])));
	};
	std::vector<int> broken;
	for (size_t i = 0; i < n; i++)
		if (slots_[i])
		{
			const bool fixed = m.items[i].source == MapItem::Fixed;
			land += fixed;
			if (!still(int(i)))
			{
				lost += fixed;
				broken.push_back(int(i));
			}
		}
	if (lost > 20 && lost > land / 10)
	{
		std::fill(slots_.begin(), slots_.end(), 0);
		std::fill(had_.begin(), had_.end(), 0);
	}
	else
		for (int i : broken)
			slots_[i] = 0;
	// A glob is put down again, in other slots, each time the Avatar comes back to it. What seems to have moved
	// may be another of its kind, and itself at home.
	QHash<int, int> away;
	for (size_t i = 0; i < n; i++)
		if (slots_[i] && m.items[i].source == MapItem::Glob && m.items[i].onMap() && !samePlace(game.slot(slots_[i]), m.items[i]))
			away.insert(int(i), std::exchange(slots_[i], 0));
	find(world, game);
	QSet<int> taken;
	for (int s : slots_)
		if (s)
			taken << s;
	for (auto a = away.cbegin(); a != away.cend(); ++a)
		if (!slots_[a.key()] && !taken.contains(a.value()))
			slots_[a.key()] = a.value();

	states_.assign(n, Unknown);
	missing_.clear();
	QSet<int> inPlace;
	for (size_t i = 0; i < n; i++)
	{
		const MapItem &it = m.items[i];
		if (it.deleted)
			continue;
		if (slots_[i])
		{
			const MapItem now = game.slot(slots_[i]);
			if (it.contained())
				states_[i] = !now.contained() ? Moved : it.parent >= 0 && slots_[it.parent] == now.x ? InPlace : Held;
			else
				states_[i] = now.contained() ? Held : samePlace(now, it) ? InPlace : Moved;
			if (states_[i] == InPlace)
				inPlace << slots_[i];
		}
		else if (had_[i])
			states_[i] = Gone;
		// What a glob egg puts down is there only while its region runs; the rest of a map is there from the
		// time it is loaded.
		if (it.onMap() && it.source != MapItem::Npc && states_[i] != InPlace)
		{
			const MapItem &from = it.source == MapItem::Glob && it.parent >= 0 ? m.items[it.parent] : it;
			if (it.source == MapItem::Glob && !game.regionLoaded(from.x >> 9, from.y >> 9))
				states_[i] = Unknown;
			else
				missing_ << int(i);
		}
	}

	changed_.clear();
	for (int rx = 0; rx < ItemCacheFile::Regions; rx++)
		for (int ry = 0; ry < ItemCacheFile::Regions; ry++)
			for (int r : game.chain(rx, ry))
			{
				if (r >= ItemCacheFile::Npcs && inPlace.contains(r))
					continue;
				MapItem it = game.slot(r);
				if (r < ItemCacheFile::Npcs)
					it.source = MapItem::Npc;
				it.record = r;
				if (it.onMap())
					changed_ << it;
			}
}
