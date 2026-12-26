// What a mod changes in a usecode class, told so that it can follow the code: not the bytes at an offset
// but the instructions taken out of a routine and put in, with the routine's other instructions (a hash
// each) as the context. It is found again in a class whose text was translated, or that another mod
// changed elsewhere, even in the same routine.
//
// Strings are not part of the context, nor are places: a branch is known by the instruction it goes to, a
// call or spawn by which of the class's routines it starts.
//
//   PATCH    {"routines": how many the class had, "patches": [ROUTINE..], "added": [NEW..]}
//   ROUTINE  {"r": which one, "code": 4 bytes an instruction, "texts": 4 bytes a string,
//             "edits": [{"at": instruction, "take": how many, "put": [INSN..], "had": [text's hash..]}..]}
//   NEW      {"put": [INSN..], "event": the event it is for, if any}
//   INSN     {"op": number, "args": hex, "text": a string's bytes,
//             "to": the instruction of the old routine it branches to, or "in": of what is put in,
//             "class": .., "r": the routine it calls, or "new": which of the NEW ones}
#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QStringList>
#include <QVector>

#include <functional>

class Usecode;

namespace Ucpatch
{

// A class's record in the changed file against the first one. Empty when it cannot be told so (the
// class is new, or its table was changed by hand); then the record goes in as bytes. records: of a file.
QJsonObject make(int classId, const QVector<QByteArray> &was, const QVector<QByteArray> &is);

// The class's row of the table of classes (events, name) once the patch is on.
QByteArray row(const QJsonObject &patch, QByteArray row);

enum class Result
{
	Done, There,	// changed; was so already
	Left,		// only texts, which are other ones here (another language): they were left
	Clash,		// what it changes was changed here too
	Damaged
};

struct Outcome
{
	Result result = Result::Damaged;
	int left = 0;		// texts left as they are
	QString why;		// a clash: what and where
	QVector<int> added;	// which of the class's routines each NEW one is now
	int fresh = 0;		// of those, how many were put in
};

// Puts patches ({class: PATCH}) on a file. original: its records as the game was sold, to tell another
// mod's text from a translation. Null when nothing changed, or with *error when it cannot be done.
QByteArray apply(const QByteArray &file, const QHash<int, QJsonObject> &patches, const QVector<QByteArray> &original,
	QHash<int, Outcome> *outcomes, QString *error);

}
