// A script the running game has stopped in, as it tells it (docs/LIVE-VIEW.md, "Stopping scripts"): its calls, and
// what its variables hold, read from its stack and the game's heap of strings and lists.
#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

#include "data/debugpoint.h"
#include "data/ucplaces.h"

struct StoppedScript
{
	struct Frame
	{
		int classId = 0, offset = 0;	// where it is; in one that called another, just after the call
		int bp = 0;						// its frame, in the stack
	};
	struct Value
	{
		QString name, type, text;
		int pointsAt = -1;		// a pointer to a number in the stack, as the item a script is for: the number
		DebugPlace place;		// None when it cannot be compared or changed
	};

	QString why;		// "break", "watch", "step", "pause"
	int pid = 0, item = 0;
	int point = 0;			// of a break or a watch: which
	QString old, now;		// of a watch: the values before and after
	bool byEngine = false;	// changed while no script ran; else by the instruction at by
	Frame by;
	QVector<Frame> frames;	// the innermost first

	bool read(const QByteArray &data);
	// What the variables of a call hold.
	QVector<Value> values(int frame, const QVector<UcPlaces::Variable> &variables) const;
	// The fields of the item the script is for, "item.quality"; none when it is for nothing.
	QVector<Value> itemFields() const;
	// A global flag, "flag[12:3]".
	Value flag(int bit, int width) const;

private:
	int word(int at) const;
	QString string(int handle) const;

	quint32 base_ = 0;	// the stack's place, as the game's pointers have it
	int sp_ = 0;
	QByteArray stack_, heap_, flags_;
	QVector<int> fields_;
};
