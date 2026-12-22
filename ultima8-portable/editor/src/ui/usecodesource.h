// A class's usecode as C-like text to edit: checked, compiled and put in the file (Uclink), with
// what is wrong listed by line.
#pragma once

#include <QByteArray>
#include <QWidget>

#include "data/ucnotes.h"

class Editor;
class QLabel;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

class UsecodeSource : public QWidget
{
	Q_OBJECT

public:
	explicit UsecodeSource(QWidget *parent = nullptr);
	void setEditor(Editor *editor) { editor_ = editor; }
	// Shows a class's text, dropping what was typed; -1 for none.
	void showClass(int classId);
	int currentClass() const { return class_; }
	// The text was changed and not applied.
	bool changed() const;
	// Puts back text that was typed for the class shown and not applied.
	void setTyped(const QString &text);
	// Compiles the text and lists what is wrong. True when nothing is.
	bool check();
	// The same, and puts it in the usecode as one step to undo. Nothing changed is fine too.
	bool apply();
	void revert() { showClass(class_); }
	// The usecode changed (applied, undone): shows the class again, unless there is typing to lose.
	void usecodeChanged();
	// Puts the cursor at the routine that starts at an offset of the class's code.
	void goToRoutine(int start);
	// What the cursor is on, to be named.
	struct Named
	{
		enum Kind { None, Routine, Variable, Flag };
		Kind kind = None;
		int classId = -1;
		int start = -1;		// the routine, or the one the variable is in
		QString variable;	// local_4
		int bit = 0, width = 1;
		QString shown;		// as the text has it
		QString name;		// the name given, if any
	};
	Named atCursor() const;
	// Names it, everywhere, as one step to undo; an empty name takes the name away. Text not applied
	// is applied first. False with why when it cannot.
	bool rename(const QString &name, QString *error);
	// The same, asking for the name (F2).
	void askName();
	QPlainTextEdit *text() const { return text_; }
	QListWidget *problems() const { return problems_; }

signals:
	// The text was typed in.
	void typed();

private:
	bool compile(bool apply);
	void goToLine(int line);
	void update();
	// The cursor on the word nearest a line that reads like this.
	void goToWord(int line, const QString &word);

	Editor *editor_ = nullptr;
	int class_ = -1;
	QByteArray base_;	// the file the text was made from: its offsets are that file's
	UcNotes baseNotes_;	// and its names
	QPlainTextEdit *text_;
	QListWidget *problems_;
	QLabel *state_;
	QPushButton *check_, *apply_, *revert_, *name_;
};
