// What the usecode file has no place for: the names given to routines and variables, and the
// comments. Kept in EUSECODE.notes.json beside EUSECODE.FLX, and laid over the text Ucdecomp
// makes: show() puts them in, read() takes them out again, settle() moves them to where the code
// is after it was compiled.
#pragma once

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

#include "data/uclink.h"

class Usecode;

class UcNotes
{
public:
	struct Routine
	{
		QString name;			// of one the game has no name for; empty: none
		QMap<QString, QString> vars;	// "local_4": its name
		// Comments, by the line of the body they are at. A blank line is an empty string.
		QStringList before;		// the lines over its heading
		QString heading;		// after the heading's offset
		QMap<int, QStringList> above;	// whole lines over a body line; the body's size: over the }
		QMap<int, QString> beside;	// after a body line's code
		QString closing;		// after the }

		bool empty() const;
		bool operator==(const Routine &o) const;
	};
	struct Class
	{
		QStringList top;		// over the class line
		QString title;			// after it
		QStringList bottom;		// under the last routine
		QMap<int, Routine> routines;	// by where they start

		bool empty() const;
		bool operator==(const Class &o) const;
	};
	// A global flag's name, or empty.
	using FlagName = std::function<QString(int bit, int width)>;

	bool operator==(const UcNotes &o) const { return classes_ == o.classes_ && lost_ == o.lost_ && scenes_ == o.scenes_; }
	bool operator!=(const UcNotes &o) const { return !(*this == o); }
	bool empty() const { return classes_.isEmpty() && lost_.isEmpty() && scenes_.isEmpty(); }
	// Notes on routines the usecode does not have (another EUSECODE.FLX was put in its place). They
	// are kept in the file, for when it does.
	int lost() const { return int(lost_.size()); }

	// The scenes, by class (Scene::toJson); an empty one takes it away.
	const QMap<int, QJsonObject> &scenes() const { return scenes_; }
	void setScene(int classId, const QJsonObject &scene);
	// Drops the names and comments of a class.
	void forget(int classId) { classes_.remove(classId); }

	QString routineName(int classId, int start) const;
	QString varName(int classId, int start, const QString &var) const;
	// The variable with this name, or empty.
	QString variableNamed(int classId, int start, const QString &name) const;
	// Names a routine or a variable (local_4, arg_a); an empty name takes it away.
	void setRoutineName(int classId, int start, const QString &name);
	void setVarName(int classId, int start, const QString &var, const QString &name);
	// Why name cannot be given to a routine, or to a variable of the routine at start; or empty.
	QString whyNotRoutine(const Usecode &u, int classId, int start, const QString &name) const;
	QString whyNotVar(const Usecode &u, int classId, int start, const QString &var, const QString &name) const;

	// The class's text (Ucdecomp::classText) with the names and comments in it.
	// lines: of each routine, by where it starts, the line (from 1) of its heading, of each line of its body, and of its }.
	QString show(const Usecode &u, int classId, const FlagName &flagName, QString *error, QMap<int, QVector<int>> *lines = nullptr) const;

	// A text taken apart.
	struct Reading
	{
		QString plain;		// for Uclink::apply: line for line the same, with neither names nor comments
		struct Section
		{
			QString name;
			int line = 0;	// of its heading, from 1
			int start = -1;	// -1: a new routine
			QStringList code;
			Routine notes;	// by the lines of code
		};
		QVector<Section> sections;
		Class around;		// its top, title and bottom
	};
	// False with the problems when names are used wrongly. A text that has no shape (a missing })
	// is given as it is, for Uclink::apply to say so.
	bool read(const Usecode &u, int classId, const QString &text, Reading *out, QVector<Uclink::Problem> *problems) const;
	// The notes after the text was compiled: before is the usecode it was made from, after the new.
	UcNotes settle(const Usecode &before, const Usecode &after, int classId, const Reading &reading) const;
	// The notes after a class's code moved but is otherwise the same (Texts::change): its routines are in the same order.
	UcNotes moved(const Usecode &before, const Usecode &after, int classId) const;
	// A text made anew (reading, against after) with the names and comments its class had in before: those of
	// the routines of the same name, or with the same code.
	Reading carried(const Usecode &before, const Usecode &after, int classId, Reading reading) const;
	// A message about the text at a line with the names the text has.
	QString named(const QString &message, int classId, int line, const Reading &reading) const;

	// The notes as a file, with what tells each routine again when the usecode is another.
	QByteArray toJson(const Usecode &u) const;
	bool fromJson(const QByteArray &bytes, const Usecode &u, QString *error);

private:
	void tidy(int classId);

	QMap<int, Class> classes_;
	QJsonArray lost_;
	QMap<int, QJsonObject> scenes_;
};
