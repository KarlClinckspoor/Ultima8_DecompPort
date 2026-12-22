// Game > Check the Mod: the list of what would go wrong in the game (data/check), without what the
// game had before it was changed. Double-click a line to go there.
#pragma once

#include <QSet>
#include <QString>
#include <QVector>
#include <QWidget>

#include "data/check.h"

class QCheckBox;
class QLabel;
class QPushButton;
class QTreeWidget;
class World;

class CheckView : public QWidget
{
	Q_OBJECT

public:
	explicit CheckView(QWidget *parent = nullptr);
	// Another game: nothing is shown until it is checked.
	void setWorld(const World *world);
	// Checks the world as it is now. The first time the original is read too, which takes a while.
	void run();
	// What is listed.
	QVector<Problem> listed() const;
	QCheckBox *all() const { return all_; }
	QTreeWidget *list() const { return list_; }

signals:
	void chosen(const Problem &problem);

private:
	void fill();

	const World *world_ = nullptr;
	bool known_ = false;		// original_ is this game's
	QSet<QString> original_;
	QString trouble_;
	QVector<Problem> found_;
	QLabel *count_;
	QCheckBox *all_;
	QPushButton *again_;
	QTreeWidget *list_;
};
