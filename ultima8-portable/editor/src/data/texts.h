// Every text of the usecode: what is said and asked, books, signs and names. One that a class has several times
// is one here: a script tells the questions of a conversation apart by their text, so they change together.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QMap>
#include <QString>
#include <QVector>

class UcNotes;
class Usecode;
class World;

namespace Texts
{

struct Text
{
	int classId = -1;
	QByteArray bytes;
	int times = 0;		// how often the class has it
	QString shown() const;
};

QVector<Text> all(const Usecode &u);
// EUSECODE.FLX with other texts (of the letters the fonts have, Scenes::knownLetters), by class and what they were; the names and comments stay where they were. False with why.
bool change(const World &w, const QHash<int, QHash<QByteArray, QString>> &to, QByteArray *file, UcNotes *after, QString *error);

}
