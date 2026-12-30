// A script the running game has stopped in, as it tells it (docs/LIVE-VIEW.md, "Stopping scripts"): its calls, and
// what its variables hold, read from its stack and the game's heap of strings and lists.
#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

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
	};

	QString why;		// "break", "step", "pause"
	int pid = 0, item = 0;
	QVector<Frame> frames;	// the innermost first

	bool read(const QByteArray &data);
	// What the variables of a call hold.
	QVector<Value> values(int frame, const QVector<UcPlaces::Variable> &variables) const;

private:
	int word(int at) const;
	QString string(int handle) const;

	quint32 base_ = 0;	// the stack's place, as the game's pointers have it
	int sp_ = 0;
	QByteArray stack_, heap_;
};
