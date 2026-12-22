// Game > What Changed: the list of what the mod changes in the original game (data/changes), and the way
// to make it a file. Double-click a line to go there.
#pragma once

#include <QVector>
#include <QWidget>

#include "data/changes.h"

class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class World;

class ChangesView : public QWidget
{
	Q_OBJECT

public:
	explicit ChangesView(QWidget *parent = nullptr);
	// Another game: nothing is shown until it is compared.
	void setWorld(const World *world);
	// Compares the world as it is now with the original, which is read each time.
	void run();
	const QVector<Change> &changes() const { return found_; }
	QTreeWidget *list() const { return list_; }

signals:
	void chosen(const Change &change);
	void exportWanted();

private:
	void fill();
	void filter();

	const World *world_ = nullptr;
	QVector<Change> found_;
	QLabel *count_;
	QLineEdit *search_;
	QPushButton *again_, *export_;
	QTreeWidget *list_;
};
