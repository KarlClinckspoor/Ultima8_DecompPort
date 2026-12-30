// The usecode, class by class: the list of classes with code (filtered by number or name), a
// class's routines disassembled, with its events, calls, branches and flags to follow, and what
// refers to it: the items on the maps that run it, and the classes that call it.
#pragma once

#include <QHash>
#include <QWidget>

#include "data/disasm.h"
#include "data/ucplaces.h"
#include "ui/breakdialog.h"
#include "ui/livelink.h"
#include "ui/scriptsview.h"

class QAction;
class QComboBox;
class QStackedWidget;
class QToolButton;
class UsecodeGraph;
class UsecodeSource;
class Editor;
class QLabel;
class QLineEdit;
class QTabWidget;
class QTextBrowser;
class QTreeWidget;
class World;

class UsecodeView : public QWidget
{
	Q_OBJECT

public:
	explicit UsecodeView(QWidget *parent = nullptr);
	void setWorld(const World *world);
	// Who makes the changes to the code (the Source page).
	void setEditor(Editor *editor);
	// The usecode was changed: the class shown, the list and the callers are made again.
	void usecodeChanged();
	// Text typed in the Source page is not applied yet.
	bool sourceChanged() const;
	UsecodeSource *source() const { return source_; }
	// Items were changed: the lists of who runs a class are made again when next shown.
	void itemsChanged() { usersStale_ = true; }
	// Shows a class, at an event's routine (or at an offset in its code); -1 for the top.
	void showClass(int classId, int event = -1, int offset = -1);
	// Makes a class where there is none and shows its source; false, and why, when it cannot be.
	bool addClass(int classId, const QString &name, int event, QString *error);
	// Asks which class, its name and its first event (classId: the one to begin with).
	void askNewClass(int classId);
	int currentClass() const { return class_; }
	QTextBrowser *listing() const { return listing_; }
	UsecodeGraph *graph() const { return graph_; }
	// Shows the code as a graph of the current routine (true) or as a listing.
	void setGraphMode(bool graph);
	// Shows the class as text to edit.
	void setSourceMode(bool source);

	// ---- The running game (docs/LIVE-VIEW.md) ----
	// The scripts it runs, and the usecode it was started with; null when there is none.
	void setRunning(const QVector<ScriptsView::Script> &scripts, const Usecode *played);
	// Another game was started, or it ended: what was worked out of its usecode is dropped.
	void forgetPlayed();
	ScriptsView *scripts() const { return scripts_; }
	// Says whose an item's script is.
	void setWhose(const std::function<QString(int item)> &whose) { whose_ = whose; }
	// The link the scripts are stopped through.
	void setLive(LiveLink *live);
	// Where the game stops: a line's code, in the usecode as it is here now.
	struct Break
	{
		int id = 0;					// the port's number for it
		BreakDialog::Kind kind = BreakDialog::Line;
		BreakDialog::Answer set;	// which item, event, function or flag, and when it counts
		bool on = true;
		DebugPlace variable;		// of a Watch on a stopped script's variable: it ends with its call
		int bp = 0, pid = 0;
		QString where;				// what the list says of that variable
		// A line's:
		int classId = 0, offset = 0;
		int routine = 0, line = 0;	// which of the class's, and how far into it: to find the line again when the class is changed
		QString text;
		QByteArray record;			// the class it was found in
	};
	const QVector<Break> &breaks() const { return breaks_; }
	// Sets one at a line of the source shown (from 1), or takes it away. False, saying why, when there can be none.
	bool toggleBreak(int line);
	void clearBreaks();
	// One that is not a line's; what is wrong with it, or nothing.
	QString addBreak(BreakDialog::Kind kind, const BreakDialog::Answer &set);
	// Another condition, count or list of values; what is wrong with it, or nothing.
	QString changeBreak(int index, const BreakDialog::Answer &set);
	// Stops when a variable of the call looked at, a flag or an item's field changes.
	void watch(const StoppedScript::Value &v);
	QTreeWidget *logList() const { return log_; }
	QTreeWidget *historyList() const { return history_; }
	QAction *breakAction() const { return breakAction_; }
	QTreeWidget *breakList() const { return breakList_; }
	// Shows the line of the source that a script is at.
	void showPlace(int classId, int offset);

	// What a class is for: "the class of shape 82 (KEY)", "NPC 2's class", "usecode egg type 4".
	static QString classRole(const World &world, int classId);

signals:
	void goToItem(int map, int item);
	void showFlag(int bit);
	// The game stopped in a script, shown here.
	void stopped();

private:
	void fillClasses();
	void filter(const QString &text);
	void openLink(const QUrl &url);
	void findUsers();
	// Goes to an event's routine or an offset in the class shown, in the listing and the graph.
	void goTo(int event, int offset);
	// Asks what to do with typing not applied, before another class is shown; false to stay.
	bool leaveSource();
	void selectRow(int classId);
	// "routine 01e7", with its name when it has one.
	QString routineTitle(int classId, int start) const;
	// Where the running game's code of a class is in its text.
	const UcPlaces &placesOf(int classId);
	// The class shown is the one the running game has.
	bool asPlayed(int classId) const;
	void showMarks();
	// Of a class as it is here now.
	const UcPlaces &placesHere(int classId);
	void breaksChanged();
	// After the usecode was changed: each is put at the same line of the new code, or taken away.
	void moveBreaks();
	void showStopped();
	void step(int how);
	void askBreak(BreakDialog::Kind kind);
	void editBreak();
	// The routine a breakpoint's variables are of; null when it has none.
	const UcPlaces::Routine *routineOf(const Break &b);
	// The port's lines for it; empty, with *why, when it is not well formed.
	QList<QByteArray> linesOf(const Break &b, QString *why);
	QString titleOf(const Break &b);
	QString placeText(int classId, int offset);
	void setValue(const StoppedScript::Value &v, const QString &text);
	void logged(int point, const LiveLink::Script &where, const QStringList &values);
	void showHistory();
	// Goes to a place without asking about typing not applied: false when that is in the way.
	bool lookAt(int classId, int offset);

	const World *world_ = nullptr;
	Editor *editor_ = nullptr;
	int class_ = -1;
	QHash<int, QVector<QPair<int, int>>> users_;	// class: the (map, item) pairs that run it
	bool usersStale_ = true;
	QLineEdit *find_;
	QTreeWidget *classes_;
	QLabel *title_;
	QTextBrowser *listing_;
	UsecodeGraph *graph_;
	UsecodeSource *source_;
	QStackedWidget *stack_;
	QComboBox *routines_;
	QToolButton *graphButton_;
	QToolButton *sourceButton_;
	QVector<Ucode::Line> lines_;	// the class shown
	QTabWidget *refs_;
	QTreeWidget *items_;
	QTreeWidget *callers_;
	ScriptsView *scripts_;
	const Usecode *played_ = nullptr;
	QHash<int, UcPlaces> places_;		// of played_
	std::function<QString(int item)> whose_;
	QHash<int, UcPlaces> placesHere_;
	LiveLink *live_ = nullptr;
	QVector<Break> breaks_;
	QTreeWidget *breakList_, *log_, *history_;
	QWidget *breakTab_;
	int lastBreak_ = 0;
	bool listingBreaks_ = false, historyStale_ = true;
	QAction *breakAction_;
};
