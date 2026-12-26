// Which globs go side by side: learnt from the maps, where each 512-unit square has one glob egg. Of a square
// of the game's own hidden and asked for, the first answer is right two times in three, one of the first five
// six in seven.
#pragma once

#include <QHash>
#include <QSet>
#include <QVector>

#include <array>

class World;

class GlobFit
{
public:
	struct Placed
	{
		int glob = -1;		// none
		int height = 0;
	};
	struct Choice
	{
		int glob = -1;
		int height = 0;		// the egg's, for the heights to meet
		int sides = 0;		// how many of the globs around it is beside in the maps
		double often = 0;	// how often, over those sides
	};
	using Sides = std::array<Placed, 4>;	// at x + 1, y + 1, x - 1, y - 1

	void learn(const World &world);
	// What a map has now, by World::squareOf; and what is around a square of it.
	static QHash<int, Placed> placed(const World &world, int map);
	static std::array<int, 4> beside(int square);	// -1 off the map
	static Sides around(const QHash<int, Placed> &there, int square);
	static int count(const Sides &sides);
	// What goes in the middle of these, the best first; only of among, unless that is empty.
	QVector<Choice> fits(const Sides &sides, const QSet<int> &among = {}) const;
	// How many of these the maps have it beside, at these heights.
	int met(const Sides &sides, const Placed &what) const;
	// One of the best by chance, as often as the maps have them; glob -1 when nothing is known.
	Choice pick(const Sides &sides, const QSet<int> &among = {}) const;

private:
	struct Beside
	{
		int glob, rise, times;	// rise: its height over the other's
	};
	QHash<int, QVector<Beside>> known_;	// by glob * 4 + the side
};
