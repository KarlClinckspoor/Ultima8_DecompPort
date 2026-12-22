// Items copied from a map, with all they hold: what Copy puts on the clipboard and Paste puts down, on
// another map or in another editor with another copy of the game.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QVector>

#include "data/world.h"

struct Clip
{
	// As they are on their map. parent is an index here, before the item's own; -1 for one on the map.
	QVector<MapItem> items;
	QString game;				// the folder they come from
	QHash<int, QByteArray> globs;		// the records of the glob eggs' globs, should the other game not have them

	bool empty() const { return items.isEmpty(); }
	QVector<int> roots() const;
	bool hasGlobEgg(const Shapes &shapes) const;

	// The items of a map, but not those that are part of a glob and characters: left says why, when some
	// are not in it. What is in a container that is copied too goes with it; what is taken out of one
	// that is not is on the map, at 0, 0, 0.
	static Clip of(const World &w, int map, const QVector<int> &items, QString *left);
	QByteArray toJson() const;
	// False when the bytes are not such items, or are none the game could have.
	bool fromJson(const QByteArray &bytes);
};
