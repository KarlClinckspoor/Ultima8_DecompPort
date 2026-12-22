#include "ui/usecodesource.h"

#include <QApplication>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QShortcut>
#include <QSyntaxHighlighter>
#include <QTextBlock>
#include <QVBoxLayout>

#include "data/ucdecomp.h"
#include "data/uclink.h"
#include "data/ucparse.h"
#include "data/world.h"
#include "ui/edits.h"
#include "ui/flagsview.h"
#include "ui/names.h"

namespace
{

class Highlighter : public QSyntaxHighlighter
{
public:
	explicit Highlighter(QTextDocument *d) : QSyntaxHighlighter(d)
	{
		auto rule = [&](const char *pattern, const char *colour) {
			QTextCharFormat f;
			f.setForeground(QColor(QLatin1String(colour)));
			rules_.append({QRegularExpression(QString::fromLatin1(pattern)), f});
		};
		rule("\\b(asm|routine|class|if|else|while|foreach|in|break|continue|return|await|spawn|implies|exclusive|suspend|set_process_info|push)\\b", "#e8c860");
		rule("\\b(frame|own|byte|int|long|string|strings|list|bytes|ptr|word)\\b", "#c792ea");
		rule("\\b(\\w+::\\w+|search_\\w+)(?=\\()", "#8fb8ff");
		rule("\\bflag\\[[^\\]]*\\]", "#ff9d6c");
	}

protected:
	void highlightBlock(const QString &line) override
	{
		for (const auto &r : rules_)
		{
			auto it = r.first.globalMatch(line);
			while (it.hasNext())
			{
				const QRegularExpressionMatch m = it.next();
				setFormat(int(m.capturedStart()), int(m.capturedLength()), r.second);
			}
		}
		// Strings and comments last: nothing in them is code.
		int from = -1;
		for (int i = 0; i < line.size(); i++)
		{
			if (from >= 0 && line[i] == '\\')
				i++;
			else if (line[i] == '"')
			{
				if (from >= 0)
					setFormat(from, i + 1 - from, QColor(0x8f, 0xd1, 0x8f));
				from = from >= 0 ? -1 : i;
			}
			else if (from < 0 && line[i] == '/' && i + 1 < line.size() && line[i + 1] == '/')
			{
				setFormat(i, int(line.size()) - i, QColor(0x7a, 0x84, 0x92));
				break;
			}
		}
	}

private:
	QVector<QPair<QRegularExpression, QTextCharFormat>> rules_;
};

}

UsecodeSource::UsecodeSource(QWidget *parent) : QWidget(parent)
{
	text_ = new QPlainTextEdit;
	text_->setLineWrapMode(QPlainTextEdit::NoWrap);
	QFont mono(QStringLiteral("monospace"));
	mono.setStyleHint(QFont::TypeWriter);
	text_->setFont(mono);
	text_->setTabStopDistance(4 * text_->fontMetrics().horizontalAdvance(QChar(' ')));
	new Highlighter(text_->document());
	problems_ = new QListWidget;
	problems_->setMaximumHeight(110);
	problems_->hide();
	state_ = new QLabel;
	state_->setWordWrap(true);
	check_ = new QPushButton(tr("Check"));
	check_->setToolTip(tr("Compile the text and list what is wrong, changing nothing"));
	apply_ = new QPushButton(tr("Apply"));
	apply_->setToolTip(tr("Compile the text and put it in the game's usecode, as one step to undo (Ctrl+Return).\n"
		"File > Save writes it to USECODE/EUSECODE.FLX"));
	revert_ = new QPushButton(tr("Revert"));
	revert_->setToolTip(tr("Drop what was typed since the last Apply"));
	name_ = new QPushButton(tr("Name..."));
	name_->setToolTip(tr("Name the variable, routine or flag the cursor is on, everywhere it is used (F2)"));
	auto *bar = new QHBoxLayout;
	bar->addWidget(state_, 1);
	bar->addWidget(name_);
	bar->addWidget(check_);
	bar->addWidget(apply_);
	bar->addWidget(revert_);
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(0, 0, 0, 0);
	v->addWidget(text_, 1);
	v->addWidget(problems_);
	v->addLayout(bar);
	connect(check_, &QPushButton::clicked, this, &UsecodeSource::check);
	connect(apply_, &QPushButton::clicked, this, &UsecodeSource::apply);
	connect(revert_, &QPushButton::clicked, this, &UsecodeSource::revert);
	auto *key = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return), this);
	key->setContext(Qt::WidgetWithChildrenShortcut);
	connect(key, &QShortcut::activated, this, &UsecodeSource::apply);
	connect(name_, &QPushButton::clicked, this, &UsecodeSource::askName);
	auto *f2 = new QShortcut(QKeySequence(Qt::Key_F2), this);
	f2->setContext(Qt::WidgetWithChildrenShortcut);
	connect(f2, &QShortcut::activated, this, &UsecodeSource::askName);
	connect(text_->document(), &QTextDocument::modificationChanged, this, &UsecodeSource::update);
	connect(text_, &QPlainTextEdit::textChanged, this, [this] {
		if (changed())
			emit typed();
	});
	connect(problems_, &QListWidget::itemClicked, this, [this](QListWidgetItem *it) { goToLine(it->data(Qt::UserRole).toInt()); });
	update();
}

bool UsecodeSource::changed() const
{
	return class_ >= 0 && text_->document()->isModified();
}

void UsecodeSource::setTyped(const QString &text)
{
	text_->setPlainText(text);
	text_->document()->setModified(true);
	update();
}

void UsecodeSource::showClass(int classId)
{
	class_ = classId;
	problems_->clear();
	problems_->hide();
	QString text, error;
	base_.clear();
	if (class_ >= 0 && editor_ && editor_->world())
	{
		const Usecode &u = editor_->world()->usecode();
		base_ = u.file();
		baseNotes_ = editor_->world()->ucNotes();
		text = baseNotes_.show(u, class_, &FlagsView::flagName, &error);
	}
	name_->setEnabled(!text.isEmpty());
	text_->setPlainText(text.isEmpty() ? error : text);
	text_->setReadOnly(text.isEmpty());
	text_->document()->setModified(false);
	state_->clear();
	update();
}

void UsecodeSource::usecodeChanged()
{
	if (!changed())
	{
		const int at = text_->textCursor().blockNumber();
		const QString said = state_->text();
		showClass(class_);
		state_->setText(said);
		goToLine(at + 1);
	}
}

void UsecodeSource::update()
{
	const bool on = changed();
	check_->setEnabled(on);
	apply_->setEnabled(on);
	revert_->setEnabled(on);
	if (on && problems_->isHidden())
		state_->setText(tr("Changed, not applied."));
}

bool UsecodeSource::check()
{
	return compile(false);
}

bool UsecodeSource::apply()
{
	return compile(true);
}

bool UsecodeSource::compile(bool apply)
{
	if (!changed() || !editor_ || !editor_->world())
		return true;
	const Usecode &u = editor_->world()->usecode();
	problems_->clear();
	QVector<Uclink::Problem> problems;
	Uclink::Result r;
	UcNotes::Reading reading;
	const UcNotes &notes = editor_->world()->ucNotes();
	if (u.file() != base_ || notes != baseNotes_)
		problems.append({0, tr("The usecode or its names were changed (or an edit undone) after this text was made, so its "
			"offsets and names are no longer right. Undo or redo that change, or copy your text, Revert, and put it back.")});
	else
	{
		QApplication::setOverrideCursor(Qt::WaitCursor);
		if (notes.read(u, class_, text_->toPlainText(), &reading, &problems))
			Uclink::apply(u, class_, reading.plain, &r, &problems);
		for (Uclink::Problem &p : problems)
			p.text = notes.named(p.text, class_, p.line, reading);
		QApplication::restoreOverrideCursor();
	}
	for (const Uclink::Problem &p : problems)
	{
		auto *row = new QListWidgetItem(p.line > 0 ? tr("Line %1: %2").arg(p.line).arg(p.text) : p.text, problems_);
		row->setData(Qt::UserRole, p.line);
	}
	problems_->setVisible(!problems.isEmpty());
	if (!problems.isEmpty())
	{
		state_->setText(tr("%n thing(s) to put right. Nothing was changed.", nullptr, int(problems.size())));
		goToLine(problems[0].line);
		return false;
	}
	QStringList names;
	for (const QString &n : r.changed + r.added)
		names << notes.named(n, class_, 0, reading);
	const QString what = names.isEmpty() ? tr("No code changed.")
		: tr("%1 compiled: %2 bytes, %3 before.").arg(names.join(QStringLiteral(", "))).arg(r.sizeAfter).arg(r.sizeBefore);
	state_->setText(apply ? what : tr("Nothing wrong. ") + what);
	if (!apply)
		return true;
	text_->document()->setModified(false);	// so the text is made again when the change is told
	const QString name = u.className(class_);
	Usecode after;
	after.setData(r.file, nullptr);
	const UcNotes settled = notes.settle(u, after, class_, reading);
	if (!editor_->editUsecode(class_, r.file, settled, (names.isEmpty() ? tr("Comment the usecode of %1") : tr("Edit the usecode of %1"))
		.arg(name.isEmpty() ? tr("class %1").arg(class_) : name)))
		usecodeChanged();	// only spacing, which is not kept
	state_->setText(what);
	return true;
}

UsecodeSource::Named UsecodeSource::atCursor() const
{
	Named out;
	if (class_ < 0 || !editor_ || !editor_->world())
		return out;
	const UcNotes &notes = editor_->world()->ucNotes();
	const QTextCursor cursor = text_->textCursor();
	const QTextBlock block = cursor.block();
	const QString line = block.text();
	const int at = cursor.positionInBlock();
	static const QRegularExpression heading(QStringLiteral("^(?:asm\\s+)?routine\\s+(\\w+)\\s*\\{\\s*//\\s*([0-9a-f]{4})\\b"));
	QRegularExpressionMatch head;
	for (QTextBlock b = block; b.isValid() && !head.hasMatch(); b = b.previous())
		head = heading.match(b.text());
	auto routine = [&](int cls, int start, const QString &shown) {
		out.kind = Named::Routine;
		out.classId = cls;
		out.start = start;
		out.shown = shown;
		out.name = notes.routineName(cls, start);
	};
	if (heading.match(line).hasMatch())
	{
		routine(class_, head.captured(2).toInt(nullptr, 16), head.captured(1));
		return out;
	}
	// Strings are told from code by the quotes before the cursor; a flag's name is quoted too.
	static const QRegularExpression flag(QStringLiteral("\\bflag\\[(\\d+)(?::(\\d+))?(?: \"([^\"]*)\")?\\]"));
	for (auto it = flag.globalMatch(line); it.hasNext();)
	{
		const QRegularExpressionMatch m = it.next();
		if (at < m.capturedStart() || at > m.capturedEnd())
			continue;
		out.kind = Named::Flag;
		out.classId = class_;
		out.bit = m.captured(1).toInt();
		out.width = m.captured(2).isEmpty() ? 1 : m.captured(2).toInt();
		out.shown = m.captured(0);
		out.name = FlagsView::flagName(out.bit, out.width);
		return out;
	}
	if (at > Ucparse::withoutComment(line).size())
		return out;
	bool inString = false;
	for (int i = 0; i < at && i < line.size(); i++)
	{
		if (inString && line[i] == '\\')
			i++;
		else if (line[i] == '"')
			inString = !inString;
	}
	if (inString)
		return out;
	static const QRegularExpression word(QStringLiteral("(?:(\\d+)::)?\\b([A-Za-z_]\\w*|[0-9a-f]{4})\\b"));
	for (auto it = word.globalMatch(line); it.hasNext();)
	{
		const QRegularExpressionMatch m = it.next();
		if (at < m.capturedStart() || at > m.capturedEnd())
			continue;
		if (!m.captured(1).isEmpty())
		{
			const int cls = m.captured(1).toInt();
			QVector<Ucdecomp::Routine> routines;
			Ucdecomp::decompile(editor_->world()->usecode().record(cls), cls, &routines, nullptr);
			for (const Ucdecomp::Routine &r : routines)
				if (QStringLiteral("%1").arg(r.start, 4, 16, QLatin1Char('0')) == m.captured(2) || notes.routineName(cls, r.start) == m.captured(2))
					routine(cls, r.start, m.captured(2));
			return out;
		}
		if (!head.hasMatch())
			return out;
		const int start = head.captured(2).toInt(nullptr, 16);
		const QString w = m.captured(2);
		static const QRegularExpression placed(QStringLiteral("^(local|arg)_[0-9a-f]+$"));
		QString var = placed.match(w).hasMatch() ? w : notes.variableNamed(class_, start, w);
		if (var.isEmpty())
			return out;
		out.kind = Named::Variable;
		out.classId = class_;
		out.start = start;
		out.variable = var;
		out.shown = w;
		out.name = notes.varName(class_, start, var);
		return out;
	}
	return out;
}

bool UsecodeSource::rename(const QString &name, QString *error)
{
	auto no = [&](const QString &why) {
		if (error)
			*error = why;
		return false;
	};
	const int line = text_->textCursor().blockNumber();
	if (changed())
	{
		// The names are of what the usecode has, so what was typed goes in first.
		const QTextCursor c = text_->textCursor();
		QTextCursor w = c;
		w.select(QTextCursor::WordUnderCursor);
		const QString on = w.selectedText();
		if (!apply())
			return no(tr("What was typed has to be applied first, and it has something to put right."));
		goToWord(line, on);
	}
	const Named n = atCursor();
	if (n.kind == Named::None)
		return no(tr("Put the cursor on a variable (local_4, arg_6), a routine or a flag to name it."));
	const Usecode &u = editor_->world()->usecode();
	UcNotes notes = editor_->world()->ucNotes();
	const int at = text_->textCursor().blockNumber();
	QString shown = name;
	if (n.kind == Named::Flag)
	{
		GameNames::Flag flag = Names::flag(n.bit, n.width);
		flag.name = name.simplified() == FlagsView::defaultName(n.bit, n.width) ? QString() : name.simplified();
		editor_->nameFlag(n.bit, n.width, flag);
		goToWord(at, QStringLiteral("flag"));
		return true;
	}
	if (n.kind == Named::Routine)
	{
		// Asked with no name too: an event has none to take away.
		const QString why = name.isEmpty() ? QString() : notes.whyNotRoutine(u, n.classId, n.start, name);
		if (!why.isEmpty())
			return no(why);
		notes.setRoutineName(n.classId, n.start, name);
	}
	else
	{
		const QString why = name.isEmpty() ? QString() : notes.whyNotVar(u, n.classId, n.start, n.variable, name);
		if (!why.isEmpty())
			return no(why);
		notes.setVarName(n.classId, n.start, n.variable, name);
		if (name.isEmpty())
			shown = n.variable;
	}
	const QString what = n.kind == Named::Routine ? tr("the routine %1").arg(n.shown) : n.shown;
	editor_->editUsecode(class_, u.file(), notes, name.isEmpty() ? tr("Take away the name of %1").arg(what) : tr("Name %1 %2").arg(what, name));
	goToWord(at, shown);
	return true;
}

void UsecodeSource::askName()
{
	const Named n = atCursor();
	if (n.kind == Named::None && !changed())
	{
		state_->setText(tr("Put the cursor on a variable (local_4, arg_6), a routine or a flag to name it."));
		return;
	}
	const QString what = n.kind == Named::Flag ? tr("Name of flag %1 (kept with the Flags tab's names):").arg(n.bit)
		: n.kind == Named::Routine ? tr("Name of the routine %1:").arg(n.shown)
		: n.kind == Named::Variable ? tr("Name of %1:").arg(n.variable)
		: tr("Name:");
	QString name = n.name, why;
	for (;;)
	{
		bool ok = false;
		name = QInputDialog::getText(this, tr("Name"), why.isEmpty() ? what : what + QStringLiteral("\n") + why, QLineEdit::Normal, name, &ok);
		if (!ok)
			return;
		name = name.trimmed();
		if (rename(name, &why))
			return;
		if (!problems_->isHidden())
			return;	// the text has something to put right: it is listed
		why += QLatin1Char('.');
	}
}

void UsecodeSource::goToWord(int line, const QString &word)
{
	const QTextDocument *d = text_->document();
	const QRegularExpression whole(QStringLiteral("\\b%1\\b").arg(QRegularExpression::escape(word)));
	for (int away = 0; !word.isEmpty() && away < d->blockCount(); away++)
		for (const int n : {line - away, line + away})
		{
			const QTextBlock b = d->findBlockByNumber(n);
			if (n < 0 || !b.isValid())
				continue;
			const QRegularExpressionMatch m = whole.match(b.text());
			if (!m.hasMatch())
				continue;
			QTextCursor c(b);
			c.setPosition(b.position() + int(m.capturedStart()));
			text_->setTextCursor(c);
			return;
		}
	goToLine(line + 1);
}

void UsecodeSource::goToLine(int line)
{
	if (line <= 0)
		return;
	const QTextBlock b = text_->document()->findBlockByNumber(line - 1);
	if (!b.isValid())
		return;
	text_->setTextCursor(QTextCursor(b));
	text_->centerCursor();
	if (isVisible())
		text_->setFocus();
}

void UsecodeSource::goToRoutine(int start)
{
	static const QString head = QStringLiteral("routine ");
	const QString place = QStringLiteral("// %1").arg(start, 4, 16, QLatin1Char('0'));
	for (QTextBlock b = text_->document()->begin(); b.isValid(); b = b.next())
		if ((b.text().startsWith(head) || b.text().startsWith(QStringLiteral("asm ") + head)) && b.text().contains(place))
		{
			goToLine(b.blockNumber() + 1);
			return;
		}
}
