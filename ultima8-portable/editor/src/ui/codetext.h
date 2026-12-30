// A text of code with a margin: the lines' numbers, and marks for what the running game does there.
#pragma once

#include <QHash>
#include <QPlainTextEdit>

class CodeText : public QPlainTextEdit
{
	Q_OBJECT

public:
	enum Mark
	{
		Waits = 1,		// a script that runs waits here until something happens
		Break = 2,		// the game stops here
		BreakIdle = 4,	// it would, but the running game has another usecode for this class
		Stopped = 8,	// the script that is stopped is here
		Called = 16		// it is in something called from here
	};

	explicit CodeText(QWidget *parent = nullptr);
	// By line, from 1: the marks, or-ed.
	void setMarks(const QHash<int, int> &marks);
	const QHash<int, int> &marks() const { return marks_; }
	int marginWidth() const;
	// The line at a height of the margin, or 0.
	int lineAt(int y) const;

signals:
	void marginClicked(int line);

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
