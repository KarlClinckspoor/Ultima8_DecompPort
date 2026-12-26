// The Texts tab: every text of the scripts in one list, to find, change and replace; and the Credits tab, the texts
// that roll up the screen.
#pragma once

#include <QVector>

#include "data/texts.h"
#include "ui/fileview.h"

class Editor;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTreeWidget;

class TextsView : public FileView
{
	Q_OBJECT

public:
	explicit TextsView(Editor *editor, QWidget *parent = nullptr);
	QStringList paths() const override { return {}; }
	void usecodeChanged() { again(); }
	void setFilter(const QString &text);
	int count() const;
	// The text of the nth row, and another for it; false after saying why.
	QString text(int row) const;
	bool change(int row, const QString &to);
	// In every row shown; how many texts changed, or -1.
	int replaceAll(const QString &what, const QString &with);

signals:
	void showClass(int classId);

protected:
	void fill() override;

private:
	void filter();
	void choose();
	bool put(const QHash<int, QHash<QByteArray, QString>> &to, int classId, const QString &what);

	Editor *editor_;
	QVector<Texts::Text> texts_;
	QVector<int> shown_;	// by row
	QLineEdit *find_, *replace_, *with_;
	QTreeWidget *list_;
	QPlainTextEdit *edit_;
	QPushButton *change_, *all_, *show_;
	QLabel *count_;
};

class RollsView : public FileView
{
	Q_OBJECT

public:
	explicit RollsView(QWidget *parent = nullptr);
	QStringList paths() const override;
	void setText(const QString &text);
	void apply();

protected:
	void fill() override;

private:
	QComboBox *which_;
	QPlainTextEdit *edit_;
	QPushButton *apply_;
};
