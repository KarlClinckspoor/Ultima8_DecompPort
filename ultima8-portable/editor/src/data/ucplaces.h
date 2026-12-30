// Where a class's code is in the text the editor shows of it, and back: for following a script that
// runs in the game, and for stopping it at a line.
#pragma once

#include <QMap>
#include <QStringList>
#include <QVector>

#include "data/ucnotes.h"

class Usecode;

class UcPlaces
{
public:
	struct Variable
	{
		QString place;		// "local_4"
		QString name;		// as the text has it
		QString type;		// "int", "list<2>", "own string"
		int offset = 0;		// from the call's frame
	};
	struct Routine
	{
		int start = 0, end = 0;		// in the class's code
		int first = 0, last = 0;	// its heading and its }, lines from 1
		QString name;				// as the text has it
		bool exact = true;			// its lines are known, not only where it is
		QVector<Variable> variables;	// arguments first
	};

	UcPlaces() = default;
	// For the text UcNotes::show makes of the class.
	UcPlaces(const Usecode &u, int classId, const UcNotes &notes, const UcNotes::FlagName &flagName);

	bool valid() const { return !text_.isEmpty(); }
	const QVector<Routine> &routines() const { return routines_; }
	const Routine *routineAt(int offset) const;
	// The line the instruction at an offset belongs to, from 1; 0 if none.
	int lineOf(int offset) const;
	// Where the code of a line begins; of one with none (a comment, a brace), the next that has some in its routine. Or -1.
	int offsetOf(int line) const;
	// The code of the line the instruction is in: from its first byte to one past its last. As it is laid out, so a loop's
	// jump back is its last statement's.
	QPair<int, int> range(int offset) const;
	QString text(int line) const { return text_.value(line - 1); }

private:
	QVector<Routine> routines_;
	QMap<int, int> at_;		// offset: line
	QStringList text_;
};
