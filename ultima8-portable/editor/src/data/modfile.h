// A mod as one file (.u8mod): what the open game has that the game as it was sold has not. Of each game
// file only the records that changed, and of those only the bytes that differ; the editor's own files,
// which the game came without, are in it whole. So a mod can be passed on without the game's files, and
// put on a copy that has another mod already, as long as the two did not change the same things.
//
// It is JSON:
//   {"u8mod": 2, "name": .., "author": .., "about": .., "files": [FILE..]}
//   FILE    {"path": "STATIC/FIXED.DAT", "records": [CHANGE with "n"..], "count": how many the file has}
//           {"path": "U8.EXE", "change": CHANGE}
//           {"path": "SAVEGAME/U8SAVE.000", "files": [FILE..]}		what new games start from
//           {"path": "u8edit-names.json", "whole": {..}}			the editor's own
//   CHANGE  {"was": SHA-1, "is": SHA-1, "edits": [[at, bytes taken out, "put in, base64"]..]}
//           and, of a usecode class, "calls": {class: {offset: which of its routines that is}}
//           An edit has a fourth part, "what was there": each item's first 8 bytes of SHA-1, or the bytes.
//           With it the change can be made where the original is not known.
// A usecode file has "classes": {class: PATCH} (ucpatch.h) for the classes the game had, which follow the
// code into a translation or another mod's class; only new classes are records. What EUSECODE.FLX has goes
// in the French and German usecode beside it too; those have an entry of their own only for what is not in
// the English one. Version 1 had every class as a record.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QStringList>

class World;

namespace Mod
{

struct Info
{
	QString name, author, about;
};

// The mod: the world as it is being edited, saved or not, against the .orig files. A saved game other
// than the one new games start from is not in it. Null with error when there is nothing, or it cannot
// be made.
QByteArray make(const World &w, const Info &info, QString *error);
// The files that are not as the game is sold and have no .orig to compare with: their changes are not in the
// mod. Empty for another edition of the game.
QStringList withoutOriginal(const World &w);
// What a mod says of itself; false with error when the bytes are no mod this editor knows.
bool read(const QByteArray &mod, Info *info, QString *error);

struct Applied
{
	QHash<QString, QByteArray> files;	// by path, the game's files as they are with it
	QStringList done;			// what it changed
	QStringList there;			// what was so already
	QStringList left;			// what it does not change here, and why: texts of another language
	QStringList clashes;			// why it cannot be put on this copy; empty when it can
};
// Works out the open game with the mod put on it, changing nothing (World::load takes the files). False
// with error when the bytes are no mod; what is in its way is in clashes.
bool apply(const World &w, const QByteArray &mod, Applied *out, QString *error);

// For tests.
struct Edit
{
	int at, take;
	QByteArray put;
};
QVector<Edit> difference(const QByteArray &from, const QByteArray &to);
QByteArray edited(const QByteArray &from, const QVector<Edit> &edits, bool *ok);
// Two changes of the same 16-byte item records in one; null when they are of the same items.
QByteArray mergeItems(const QByteArray &base, const QByteArray &one, const QByteArray &other);

}
