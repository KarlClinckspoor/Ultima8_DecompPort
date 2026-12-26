// A conversation as a form: a greeting, questions the Avatar can ask, the answers, and the flags they follow and
// set. It is written as a character's `use` routine, and read back from one written so.
#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

class UcNotes;
class Usecode;

struct Talk
{
	struct Topic
	{
		QString question, answer;
		int after = -1;		// the question it comes up with, once that is asked; -1: from the start
		int ifFlag = -1;	// only when this flag is set; -1: always
		int setFlag = -1;	// asking it sets this one; -1: none
		bool operator==(const Topic &o) const
		{
			return question == o.question && answer == o.answer && after == o.after && ifFlag == o.ifFlag && setFlag == o.setFlag;
		}
	};
	QString first;			// said the first time
	QString again;			// and every time after; empty: the same
	int metFlag = -1;		// remembers that they have met; needed when again is not empty
	QVector<Topic> topics;
	QString leave = QStringLiteral("Goodbye.");	// what the Avatar says to end it
	QString farewell;		// the answer to that; may be empty

	bool operator==(const Talk &o) const
	{
		return first == o.first && again == o.again && metFlag == o.metFlag && topics == o.topics && leave == o.leave && farewell == o.farewell;
	}

	// What is wrong with it; empty when nothing. topic gets the one it is about, or -1.
	QString problem(int *topic) const;
	// The body of the routine. helpers: the game's own routines that turn the two to each other and give the
	// player control again afterwards are there (1404::0bcf and 1404::1090).
	QString source(bool helpers) const;
	// Reads the class's `use` routine; false when it is not one of these.
	static bool read(const Usecode &u, int classId, Talk *out);
	// EUSECODE.FLX with it as the class's `use` routine, the others as they were. False with why.
	bool write(const Usecode &u, const UcNotes &notes, int classId, QByteArray *file, UcNotes *after, QString *error) const;
	// The class has a `use` routine, of any kind.
	static bool there(const Usecode &u, int classId);
};
