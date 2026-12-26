// Edited usecode put back in the file: a class's text (Ucdecomp::classText, changed) compiled,
// and the whole of EUSECODE.FLX made again around it.
//
// A routine whose text is unchanged keeps its bytes. One that changed is compiled, and every
// call and spawn into its class, from any class, is pointed at where its routines are now.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

class Usecode;

namespace Uclink
{

// What is wrong with the text, and on which line of it (from 1; 0: the whole of it).
struct Problem
{
	int line = 0;
	QString text;
};

struct Result
{
	QByteArray file;		// EUSECODE.FLX, as it was when nothing changed
	QStringList changed;		// the routines compiled again, by name
	QStringList added;		// new ones
	int sizeBefore = 0;		// of the class's record, in bytes
	int sizeAfter = 0;
	int references = 0;		// calls and spawns pointed at a new place
};

// A routine in the text.
struct Section
{
	QString name;
	int line = 0;		// of its heading
	int start = -1;		// the offset its comment gives; -1: a new routine
	bool assembly = false;
	QStringList body;	// its lines, as written; the } is on the line after them
};
// The text cut into routines.
bool cut(const QString &text, int classId, QVector<Section> *out, QVector<Problem> *problems);

// Compiles the class's text against the file loaded in u. The text is a class's as classText
// prints it, with:
//  - routines changed. The `// 01a2` after `routine name {` says which routine it is; keep it.
//  - new routines, with no `// offset`: `routine use {` gives the class that event, and
//    `routine greet {` is called as <class>::greet. Routines the class had can be called by name too.
//  - `frame N;` (the bytes of locals) left out: it is worked out from the declarations.
// Offsets in the text (1404::15e7) are those of u. False with the problems when it cannot.
bool apply(const Usecode &u, int classId, const QString &text, Result *out, QVector<Problem> *problems);

// Where a class's routines start in its code, in the order they are in.
QVector<int> routines(const QByteArray &record);
// The routines a class calls or starts, its own too.
struct Reference
{
	int at;			// in the record: a word of the class, then one of the routine's start
	int classId, offset;
};
QVector<Reference> references(const QByteArray &record);

// One routine's place in a class: new code for the one at start, or a new routine (start is then
// a number no routine of the class has, which calls to it use).
struct Piece
{
	int start = 0;
	QByteArray code;
	bool added = false;
	int event = -1;		// of a new routine
	// Of a changed one: where its instructions, by their places in the old code, are in the new. Without
	// it nothing may refer to its inside.
	QHash<int, int> moved;
};
// The file with the class emptied of routines and named so, to be filled by apply; with no name, with
// no class there at all. Empty with *error when it cannot.
QByteArray blankClass(const Usecode &u, int classId, const QString &name, QString *error);
// Why a class cannot have a name, or nothing.
QString whyNotName(const Usecode &u, int classId, const QString &name);
// The usecode with a class where there is none, answering one event by doing nothing yet.
QByteArray newClass(const Usecode &u, int classId, const QString &name, int event, QString *error);
// The file with these routines replaced and added, by class. Empty with *error when a class grows
// past 64K or something refers to the inside of a changed routine.
QByteArray relink(const Usecode &u, const QHash<int, QVector<Piece>> &pieces, int *references, QString *error);

}
