#include "data/globfit.h"

#include <QRandomGenerator>

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

#include "data/world.h"

QHash<int, GlobFit::Placed> GlobFit::placed(const World &world, int map)
{
	QHash<int, Placed> out;
	const auto &items = world.map(map).items;
	const auto eggs = world.globEggsBySquare(map);
	for (auto i = eggs.cbegin(); i != eggs.cend(); ++i)
		out[i.key()] = {items[i.value().first()].quality, items[i.value().first()].z};
	return out;
}

std::array<int, 4> GlobFit::beside(int square)
{
	const int x = square & 63, y = square >> 6;
	return {x < 63 ? square + 1 : -1, y < 63 ? square + 64 : -1, x > 0 ? square - 1 : -1, y > 0 ? square - 64 : -1};
}

GlobFit::Sides GlobFit::around(const QHash<int, Placed> &there, int square)
{
	Sides out;
	const auto next = beside(square);
	for (int s = 0; s < 4; s++)
		out[s] = there.value(next[s]);
	return out;
}

int GlobFit::count(const Sides &sides)
{
	return int(std::count_if(sides.begin(), sides.end(), [](const Placed &p) { return p.glob > 0; }));
}

void GlobFit::learn(const World &world)
{
	known_.clear();
	std::map<std::tuple<int, int, int>, int> times;	// glob and side, the one there, its rise
	for (int map : world.mapNumbers())
	{
		const auto there = placed(world, map);
		for (auto i = there.cbegin(); i != there.cend(); ++i)
		{
			const Sides sides = around(there, i.key());
			for (int s = 0; s < 4; s++)
				if (i->glob > 0 && sides[s].glob > 0)
					times[{i->glob * 4 + s, sides[s].glob, sides[s].height - i->height}]++;
		}
	}
	for (const auto &[key, n] : times)
		if (world.globRecord(std::get<1>(key)).size() > 2)
			known_[std::get<0>(key)].append({std::get<1>(key), std::get<2>(key), n});
}

QVector<GlobFit::Choice> GlobFit::fits(const Sides &sides, const QSet<int> &among) const
{
	QHash<int, Choice> found;	// by glob and height
	for (int s = 0; s < 4; s++)
	{
		if (sides[s].glob <= 0)
			continue;
		// Seen from the neighbour, the square is on its other side.
		const auto k = known_.constFind(sides[s].glob * 4 + (s ^ 2));
		if (k == known_.cend())
			continue;
		for (const Beside &b : *k)
		{
			const int height = sides[s].height + b.rise;
			if (height < 0 || height > 250 || (!among.isEmpty() && !among.contains(b.glob)))
				continue;
			Choice &c = found[b.glob * 256 + height];
			c.glob = b.glob;
			c.height = height;
			c.sides++;
			c.often += std::log(double(b.times));
		}
	}
	QVector<Choice> out;
	for (Choice c : found)
	{
		c.often = std::exp(c.often / c.sides);
		out << c;
	}
	std::sort(out.begin(), out.end(), [](const Choice &a, const Choice &b) {
		return std::make_tuple(-a.sides, -a.often, a.glob, a.height) < std::make_tuple(-b.sides, -b.often, b.glob, b.height);
	});
	return out;
}

int GlobFit::met(const Sides &sides, const Placed &what) const
{
	int out = 0;
	for (int s = 0; s < 4; s++)
	{
		const auto k = sides[s].glob > 0 ? known_.constFind(sides[s].glob * 4 + (s ^ 2)) : known_.cend();
		if (k != known_.cend())
			out += std::any_of(k->begin(), k->end(), [&](const Beside &b) {
				return b.glob == what.glob && sides[s].height + b.rise == what.height;
			});
	}
	return out;
}

GlobFit::Choice GlobFit::pick(const Sides &sides, const QSet<int> &among) const
{
	const QVector<Choice> all = fits(sides, among);
	if (all.isEmpty())
		return Choice();
	double sum = 0;
	for (const Choice &c : all)
		if (c.sides == all.first().sides)
			sum += c.often;
	double at = QRandomGenerator::global()->generateDouble() * sum;
	for (const Choice &c : all)
		if (c.sides == all.first().sides && (at -= c.often) < 0)
			return c;
	return all.first();
}
