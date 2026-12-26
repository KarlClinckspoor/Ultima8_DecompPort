// Check the Mod: what would go wrong in the game, found by reading the world as it is being edited.
#pragma once

#include <QSet>
#include <QString>
#include <QVector>

class World;

struct Problem
{
	enum Severity
	{
		Error,		// the game stops, or cannot load it
		Warning,	// something does nothing, or not what it was put there for
		Note		// worth a look
	};
	Severity severity = Warning;
	int map = -1;
	int item = -1;		// on map
	int classId = -1;	// of the usecode
	int glob = -1;
	bool scene = false;	// classId is a scene's
	QString voice;		// a voice file's name (E80), and what is said, as the file or the usecode has it
	QByteArray said;
	QString text;
	// The same problem in another copy of the game (the items' places in their lists may differ).
	QString key;
};

namespace Check
{

QVector<Problem> find(const World &w);
QString severityName(Problem::Severity s);
// The keys of the problems the game has without the changes made to it: from the .orig files where there
// are some, else the files as they are on the disk. False when the game cannot be read.
bool original(const QString &dataDir, const QString &save, QSet<QString> *keys, QString *error);

}
