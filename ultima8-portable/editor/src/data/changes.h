// What Changed: the differences between the open game, as it is being edited, and the game as it was sold,
// told in the editor's words (data/modfile makes them a file).
#pragma once

#include <QString>
#include <QVector>

class World;

struct Change
{
	enum Kind { Added, Changed, Removed };
	Kind kind = Changed;
	QString group;		// what it is listed under: "Map 5", "Shapes"
	QString what;		// the thing
	QString text;		// how it changed
	// Where it leads: the item (of a removed one only its place), or what is not -1.
	int map = -1, item = -1;
	bool placed = false;
	int x = 0, y = 0, z = 0;
	int glob = -1, shape = -1, classId = -1, flag = -1;
	QString voice;		// a voice file's name (E80), and what is said, as the file has it
	QByteArray said;
	bool table = false;	// weapons, armour, monsters and characters' numbers
};

namespace Changes
{

QVector<Change> between(const World &before, const World &now);
// Against the .orig files, with the movable items of the same saved game. False when the original cannot be read.
bool find(const World &now, QVector<Change> *out, QString *error);
QString kindName(Change::Kind kind);

}
