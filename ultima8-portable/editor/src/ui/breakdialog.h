// What a breakpoint waits for, when it counts, and what it does: asked in a window. A line's breakpoint has no first part.
#pragma once

#include <QDialog>

#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;

class BreakDialog : public QDialog
{
	Q_OBJECT

public:
	enum Kind { Line, Item, Event, Function, Watch };
	struct Answer
	{
		int number = 0;		// the item's, the event's or the function's
		QString watch;		// "flag[12:3]", "item[300].quality"
		QString when;		// the condition; empty: always
		int count = 0;		// only the hit of this number; 0: each
		bool quiet = false;	// writes down and goes on
		QString log;		// what it writes down
	};
	// check says what is wrong with an answer, or nothing. canWatch: what is watched can be chosen here.
	BreakDialog(Kind kind, const QString &title, const Answer &now, const std::function<QString(const Answer &)> &check, QWidget *parent = nullptr);
	Answer answer() const;
	void accept() override;
	QString wrong() const;

private:
	std::function<QString(const Answer &)> check_;
	QSpinBox *item_ = nullptr;
	QComboBox *choice_ = nullptr;
	QLineEdit *watch_ = nullptr, *when_, *log_;
	QSpinBox *count_;
	QCheckBox *quiet_;
	QLabel *wrong_;
};
