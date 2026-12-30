// Where the running game's scripts are to stop, or to write values down, and what in the game has a value to look at,
// compare, watch and change (docs/LIVE-VIEW.md, "Stopping scripts"). The words a person writes for it, and the port's.
#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

#include "data/ucplaces.h"

struct DebugPlace
{
	enum Kind { None, Local, String, Flag, Item };
	Kind kind = None;
	int a = 0, b = 0;	// Local: from the call's frame, bytes; String: from the frame; Flag: bit, width; Item: slot (0: the script's), field

	bool operator==(const DebugPlace &o) const { return kind == o.kind && a == o.a && b == o.b; }
	bool local() const { return kind == Local || kind == String; }
	// As the port reads it: "local -2 2".
	QByteArray line() const;

	// A variable of a routine; None for a list or bytes.
	static DebugPlace of(const UcPlaces::Variable &v);
	// "local_4" or its name, "flag[12:3]", "item.quality" (the script's item), "item[300].frame". routine may be null: then there are
	// no variables. None, with *why, when it is nothing of the kind.
	static DebugPlace parse(const QString &text, const UcPlaces::Routine *routine, QString *why);
	// The fields of an item, in the port's order.
	static const QStringList &fields();
};

namespace DebugPoint
{
// A number (0x too) or a "text", for the port: its bytes. False, with *why.
bool value(const QString &text, const DebugPlace &of, QByteArray *out, QString *why);
// "local_4 == 3", "flag[12]" (not 0), "local_6 != \"no\"": PLACE OP VALUE. Empty for no condition.
bool condition(const QString &text, const UcPlaces::Routine *routine, QByteArray *out, QString *why);
// "local_2, item.frame", each a place; 8 at most.
bool list(const QString &text, const UcPlaces::Routine *routine, QList<QByteArray> *out, QStringList *names, QString *why);
// The game's own letters.
QByteArray toGame(const QString &text, bool *ok);
}
