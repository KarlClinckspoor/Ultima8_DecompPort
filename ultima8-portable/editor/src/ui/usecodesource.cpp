#include "ui/usecodesource.h"

#include <QApplication>
#include <QFontDatabase>
#include <QHBoxLayout>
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
#include "data/world.h"
#include "ui/edits.h"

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
	auto *bar = new QHBoxLayout;
	bar->addWidget(state_, 1);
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
	connect(text_->document(), &QTextDocument::modificationChanged, this, &UsecodeSource::update);
	connect(problems_, &QListWidget::itemClicked, this, [this](QListWidgetItem *it) { goToLine(it->data(Qt::UserRole).toInt()); });
	update();
}

bool UsecodeSource::changed() const
{
	return class_ >= 0 && text_->document()->isModified();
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
		text = Ucdecomp::classText(u.record(class_), class_, &u, &error);
	}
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
	if (u.file() != base_)
		problems.append({0, tr("The usecode was changed (or an edit undone) after this text was made, so its offsets are "
			"no longer right. Undo or redo that change, or copy your text, Revert, and put it back.")});
	else
	{
		QApplication::setOverrideCursor(Qt::WaitCursor);
		Uclink::apply(u, class_, text_->toPlainText(), &r, &problems);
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
	const QStringList names = r.changed + r.added;
	const QString what = names.isEmpty() ? tr("No code changed.")
		: tr("%1 compiled: %2 bytes, %3 before.").arg(names.join(QStringLiteral(", "))).arg(r.sizeAfter).arg(r.sizeBefore);
	state_->setText(apply ? what : tr("Nothing wrong. ") + what);
	if (!apply)
		return true;
	text_->document()->setModified(false);	// so the text is made again when the change is told
	const QString name = u.className(class_);
	if (names.isEmpty())
		usecodeChanged();	// only comments or spacing, which the usecode does not keep
	else
		editor_->editUsecode(class_, r.file, tr("Edit the usecode of %1").arg(name.isEmpty() ? tr("class %1").arg(class_) : name));
	state_->setText(what);
	return true;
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
