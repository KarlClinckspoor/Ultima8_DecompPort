// The scripts of the running game, as it tells them (docs/LIVE-VIEW.md): each one's class, the line it is at,
// and whose it is. In the Usecode tab.
#pragma once

#include <QVector>
#include <QWidget>

#include <functional>

#include "data/stoppedscript.h"

class QAction;
class QLabel;
class QTreeWidget;
class QTreeWidgetItem;

class ScriptsView : public QWidget
{
	Q_OBJECT

public:
	struct Script
	{
		int classId = 0, offset = 0, item = 0;
		int pid = 0;		// the game's number for it

		bool operator==(const Script &o) const { return classId == o.classId && offset == o.offset && item == o.item && pid == o.pid; }
	};
	// Words for the list: the class's name, the line at an offset, whose an item's script is.
	struct Words
	{
		std::function<QString(int classId)> name;
		std::function<QString(int classId, int offset)> line;
		std::function<QString(int item)> whose;
		std::function<QVector<StoppedScript::Value>(const StoppedScript &, int frame)> values;
		std::function<QString(int point)> point;	// what a watch watches
	};

	explicit ScriptsView(QWidget *parent = nullptr);
	void setWords(const Words &words) { words_ = words; }
	void setScripts(const QVector<Script> &scripts, bool connected);
	const QVector<Script> &scripts() const { return scripts_; }
	QTreeWidget *list() const { return list_; }
	// The script the game is stopped in; null while it plays.
	void setStopped(const StoppedScript *stopped);
	// Which of its calls is looked at, 0 the innermost.
	int frame() const;
	QTreeWidget *calls() const { return calls_; }
	QTreeWidget *variables() const { return variables_; }
	// Told in the line over the lists.
	void say(const QString &text);
	QString said() const;
	// The variables again as they are: a change was refused.
	void showVariables();
	// Pause, which is Continue while stopped.
	QAction *pauseAction() const { return pause_; }
	enum Step { Into, Over, Out };
	QAction *stepAction(Step s) const { return steps_[s]; }
	// The script goes on for a step: what it was stopped at stays in sight a moment, so that the lists do not blink.
	void setStepping(bool on) { stepping_ = on; }
	bool stepping() const { return stepping_; }

signals:
	void showPlace(int classId, int offset);
	void pauseAsked();
	void continueAsked();
	void stepAsked(int step);
	// A variable, a flag or an item's field is to have another value, as typed; or the game is to stop when it changes.
	void changeAsked(const StoppedScript::Value &v, const QString &text);
	void watchAsked(const StoppedScript::Value &v);
	// Stop in every script for this item.
	void itemAsked(int item);
	// Another of the calls is looked at.
	void frameChosen();

private:
	Words words_;
	QVector<Script> scripts_;
	QTreeWidget *list_;
	QLabel *state_;
	QAction *pause_, *steps_[3];
	bool stepping_ = false;
	QTreeWidget *calls_, *variables_;
	StoppedScript stopped_;
	bool connected_ = false, filling_ = false;
	QVector<StoppedScript::Value> values_;
	void showState();
	QString title(int classId) const;
};
