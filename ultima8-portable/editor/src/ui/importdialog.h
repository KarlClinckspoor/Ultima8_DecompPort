// Edit > Import a Map: which map of another copy of the game, the number it gets here, and what comes along.
#pragma once

#include <QDialog>

#include <memory>

#include "data/importmap.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QTextBrowser;

class ImportDialog : public QDialog
{
	Q_OBJECT

public:
	ImportDialog(const World &here, std::unique_ptr<World> there, QWidget *parent = nullptr);
	const MapImport &plan() const { return plan_; }
	QComboBox *from() const { return from_; }
	QComboBox *to() const { return to_; }

private:
	void choose();
	void work();

	const World &here_;
	std::unique_ptr<World> there_;
	MapImport plan_;
	QComboBox *from_, *to_;
	QCheckBox *changed_;
	QTextBrowser *text_;
	QPushButton *ok_;
};
