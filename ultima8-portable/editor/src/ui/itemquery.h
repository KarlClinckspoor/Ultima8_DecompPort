// What a search asks for: words match what items go by (their names, classes, families and the
// names given to shapes), and terms like shape:82, q:9, key:9 or is:door narrow it down. Every
// term must match. The level's item list and the search of the whole game both use it.
#pragma once

#include <QString>
#include <QVector>

class World;
struct MapItem;

struct ItemQueryTerm
{
	enum Kind { Text, Shape, Frame, Quality, Npc, MapNum, Id, Key, Family, Class, Is };
	Kind kind = Text;
	QString text;
	int value = 0;
};

class ItemQuery
{
public:
	// The kinds of item, by where they come from; lists have a button for each.
	enum Kind { Fixed = 1, Globs = 2, Movable = 4, Npcs = 8, AllKinds = 15 };

	// Reads text; error says what is wrong with it (and the query is then not valid). An empty
	// text gives an empty query, which matches every item.
	static ItemQuery parse(const QString &text, QString *error = nullptr);
	bool valid() const { return valid_; }
	bool empty() const { return terms_.isEmpty(); }
	bool matches(const World &world, int map, const MapItem &item) const;

	static int kindOf(const MapItem &item);

private:
	QVector<ItemQueryTerm> terms_;
	bool valid_ = true;
};
