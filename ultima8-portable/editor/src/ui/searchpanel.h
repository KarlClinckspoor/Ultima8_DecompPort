// Finding items anywhere in the game (Edit > Search the Game, a window of its own): the terms of
// ItemQuery, in every map. Double-click a result to show it. The items of the open map have
// their own list (ItemList).
#pragma once

#include <QWidget>

#include "ui/itemquery.h"

class KindButtons;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;
class World;
struct MapItem;

class SearchPanel : public QWidget
{
	Q_OBJECT

public:
	explicit SearchPanel(QWidget *parent = nullptr);
	~SearchPanel() override;
	void setWorld(const World *world);
	// Searches every map for query. A search runs a slice at a time, so the window keeps
	// answering; searching() is true until it ends and finished() is emitted.
	void run(const QString &query);
	bool searching() const { return job_ != nullptr; }
	// What the last search found (all of it, not only the rows listed).
	int found() const { return found_; }
	int kinds() const { return kinds_; }
	void setKinds(int kinds);
	// Stops a search, keeping what it found so far.
	void stop();
	void focusQuery();

	// Whether item (on map) matches query; error says what is wrong with the query.
	static bool matches(const World &world, int map, int item, const QString &query, QString *error = nullptr);

signals:
	void goToItem(int map, int item);
	void finished();

private:
	struct Job;
	void search();
	void step();
	void end(bool stopped);

	const World *world_ = nullptr;
	int found_ = 0;
	int kinds_ = ItemQuery::AllKinds;
	Job *job_ = nullptr;
	QLineEdit *query_;
	QCheckBox *contents_;
	KindButtons *kindButtons_;
	QPushButton *go_;
	QLabel *count_;
	QTreeWidget *results_;
};

// The Look in buttons both lists have: one checkable button a kind of item, with the tooltip
// saying what each holds. toggled(kind, on) follows a click.
class KindButtons : public QWidget
{
	Q_OBJECT

public:
	explicit KindButtons(int kinds, QWidget *parent = nullptr);
	void setKinds(int kinds);
	int kinds() const { return kinds_; }

signals:
	void kindsChanged(int kinds);

private:
	int kinds_;
	QToolButton *buttons_[4];
};
