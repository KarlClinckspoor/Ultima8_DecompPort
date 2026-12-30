// A text of code with a margin: the lines' numbers, and marks for what the running game does there.
#pragma once

#include <QHash>
#include <QPlainTextEdit>

class CodeText : public QPlainTextEdit
{
	Q_OBJECT

public:
	enum Mark { Waits = 1 };	// a script that runs has stopped here until something happens

	explicit CodeText(QWidget *parent = nullptr);
	// By line, from 1: the marks, or-ed.
	void setMarks(const QHash<int, int> &marks);
	const QHash<int, int> &marks() const { return marks_; }
	int marginWidth() const;
	// The line at a height of the margin, or 0.
	int lineAt(int y) const;

protected:
	void resizeEvent(QResizeEvent *e) override;
	void changeEvent(QEvent *e) override;

private:
	friend class CodeMargin;
	void paintMargin(QPaintEvent *e);
	void place();

	QWidget *margin_;
	QHash<int, int> marks_;
};
