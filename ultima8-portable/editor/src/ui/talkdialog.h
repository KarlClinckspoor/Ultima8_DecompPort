// A character's conversation as a form (data/talk).
#pragma once

#include <QDialog>

#include "data/talk.h"

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;
class World;

class TalkDialog : public QDialog
{
	Q_OBJECT

public:
	TalkDialog(const World &world, const QString &who, const Talk &talk, QWidget *parent = nullptr);
	Talk talk() const;
	QTableWidget *questions() const { return questions_; }

private:
	void addRow(const Talk::Topic &t);
	void move(int by);
	void check();

	QPlainTextEdit *first_, *again_, *farewell_;
	QLineEdit *leave_;
	QSpinBox *met_;
	QTableWidget *questions_;
	QLabel *problem_;
	QPushButton *ok_;
	bool filling_ = false;
};
