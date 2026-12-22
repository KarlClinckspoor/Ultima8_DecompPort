// A map brought from another copy of the game (a mod's folder, say) under a number that is free here, with
// what it needs: globs, shapes and usecode classes this game does not have.
//
// What both games have, and is not the same, is one of two things. New in both (the original has none of that
// number): two mods took one number, and the other's gets a free one. Else one of them changed it, and this
// game's is used, which is told.
#pragma once

#include <QHash>
#include <QMap>
#include <QString>
#include <QStringList>

#include "data/clip.h"

struct MapImport
{
	int from = -1, to = -1;
	Clip clip;				// the items, their numbers those of this game
	QMap<int, QByteArray> globs;		// by their number here, the records to put in
	QMap<int, QByteArray> shapes;		// the same of U8SHAPES.FLX
	QMap<int, TypeInfo> types;
	QByteArray usecode;			// EUSECODE.FLX with the classes that come along; null: as it is
	QHash<int, int> shapeNumbers, classNumbers;	// of what comes along: its number there, and here
	GameNames names;			// this game's, with the map's and the shapes'
	QStringList brings;			// what comes along
	QStringList notes;			// what is not as it was there
	QString error;				// why it cannot be done

	// The numbers a map can have here: those with nothing on them.
	static QVector<int> freeNumbers(const World &here);
	// changed: shapes that one of the games changed come along under new numbers too.
	static MapImport plan(const World &here, const World &there, int from, int to, bool changed = false);
};
