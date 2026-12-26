#include "ui/textsview.h"

#include <QComboBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "data/rolls.h"
#include "data/scene.h"
#include "data/usecode.h"
#include "data/world.h"
#include "ui/edits.h"
#include "ui/flowlayout.h"

TextsView::TextsView(Editor *editor, QWidget *parent) : FileView(parent), editor_(editor)
{
	find_ = new QLineEdit;
	find_->setPlaceholderText(tr("Find in the texts, or a class's number or name"));
	find_->setClearButtonEnabled(true);
	list_ = new QTreeWidget;
	list_->setHeaderLabels({tr("Class"), tr("Times"), tr("Text")});
	list_->setRootIsDecorated(false);
	list_->setAlternatingRowColors(true);
	list_->setUniformRowHeights(true);
	edit_ = new QPlainTextEdit;
	edit_->setMaximumHeight(120);
	change_ = new QPushButton(tr("&Change"));
	change_->setToolTip(tr("Everywhere its class has this text: scripts tell questions apart by their text"));
	show_ = new QPushButton(tr("Show in &Usecode"));
	replace_ = new QLineEdit;
	replace_->setPlaceholderText(tr("Replace"));
	with_ = new QLineEdit;
	with_->setPlaceholderText(tr("with"));
	all_ = new QPushButton(tr("Replace in &All Shown"));
	count_ = new QLabel;
	count_->setWordWrap(true);
	auto *bar = new QHBoxLayout;
	bar->addWidget(change_);
	bar->addWidget(show_);
	bar->addStretch();
	auto *swap = new QHBoxLayout;
	swap->addWidget(replace_);
	swap->addWidget(with_);
	swap->addWidget(all_);
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(4, 4, 4, 4);
	v->addWidget(find_);
	v->addWidget(list_, 1);
	v->addWidget(edit_);
	v->addLayout(bar);
	v->addLayout(swap);
	v->addWidget(count_);
	connect(find_, &QLineEdit::textChanged, this, &TextsView::filter);
	connect(list_, &QTreeWidget::currentItemChanged, this, &TextsView::choose);
	connect(edit_, &QPlainTextEdit::textChanged, this, [this] {
		const int row = list_->currentIndex().row();
		change_->setEnabled(row >= 0 && edit_->toPlainText() != text(row));
	});
	connect(change_, &QPushButton::clicked, this, [this] { change(list_->currentIndex().row(), edit_->toPlainText()); });
	connect(show_, &QPushButton::clicked, this, [this] {
		if (const int row = list_->currentIndex().row(); row >= 0 && row < shown_.size())
			emit showClass(texts_[shown_[row]].classId);
	});
	connect(all_, &QPushButton::clicked, this, [this] {
		if (const int n = replaceAll(replace_->text(), with_->text()); n >= 0)
			emit told(tr("%n text(s) changed.", nullptr, n));
	});
	fill();
}

void TextsView::fill()
{
	texts_ = world_ ? Texts::all(world_->usecode()) : QVector<Texts::Text>();
	filter();
}

void TextsView::setFilter(const QString &text) { find_->setText(text); }
int TextsView::count() const { return int(shown_.size()); }
QString TextsView::text(int row) const { return row >= 0 && row < shown_.size() ? texts_[shown_[row]].shown() : QString(); }

void TextsView::filter()
{
	// The one that was chosen stays so.
	const int row = list_->currentIndex().row();
	const Texts::Text was = row >= 0 && row < shown_.size() && shown_[row] < texts_.size() ? texts_[shown_[row]] : Texts::Text();
	const QString want = find_->text();
	bool number = false;
	const int id = want.toInt(&number);
	shown_.clear();
	list_->clear();
	QList<QTreeWidgetItem *> rows;
	int current = -1;
	for (int i = 0; i < texts_.size(); i++)
	{
		const Texts::Text &t = texts_[i];
		const QString name = world_->usecode().className(t.classId), said = t.shown();
		if (!want.isEmpty() && !(number && t.classId == id) && !said.contains(want, Qt::CaseInsensitive) && name.compare(want, Qt::CaseInsensitive))
			continue;
		if (t.classId == was.classId && t.bytes == was.bytes)
			current = int(rows.size());
		shown_ << i;
		auto *r = new QTreeWidgetItem({tr("%1 (%2)").arg(name).arg(t.classId), QString::number(t.times), QString(said).replace('\n', ' ')});
		r->setTextAlignment(1, Qt::AlignRight | Qt::AlignVCenter);
		r->setToolTip(2, said);
		rows << r;
	}
	list_->addTopLevelItems(rows);
	if (current >= 0)
		list_->setCurrentItem(list_->topLevelItem(current));
	count_->setText(tr("%1 of %2 texts. A recording is found by its text: change a line that has one, and it is shown and not heard.")
		.arg(shown_.size()).arg(texts_.size()));
	all_->setEnabled(!shown_.isEmpty());
	choose();
}

void TextsView::choose()
{
	const int row = list_->currentIndex().row();
	edit_->setPlainText(text(row));
	edit_->setEnabled(row >= 0);
	show_->setEnabled(row >= 0);
	change_->setEnabled(false);
}

bool TextsView::put(const QHash<int, QHash<QByteArray, QString>> &to, int classId, const QString &what)
{
	QByteArray file;
	UcNotes notes;
	QString error;
	if (!world_ || !Texts::change(*world_, to, &file, &notes, &error))
	{
		emit refused(error);
		return false;
	}
	return editor_->editUsecode(classId, file, notes, what);
}

bool TextsView::change(int row, const QString &to)
{
	if (row < 0 || row >= shown_.size())
		return false;
	const Texts::Text t = texts_[shown_[row]];
	if (!put({{t.classId, {{t.bytes, to}}}}, t.classId, tr("Change a text of %1").arg(world_->usecode().className(t.classId))))
		return false;
	// The same row, by its new text.
	for (int i = 0; i < shown_.size(); i++)
		if (texts_[shown_[i]].classId == t.classId && text(i) == to)
			list_->setCurrentItem(list_->topLevelItem(i));
	return true;
}

int TextsView::replaceAll(const QString &what, const QString &with)
{
	if (what.isEmpty())
	{
		emit refused(tr("Write what to replace."));
		return -1;
	}
	QHash<int, QHash<QByteArray, QString>> to;
	int n = 0, scenes = 0;
	for (int i : shown_)
	{
		const Texts::Text &t = texts_[i];
		if (!t.shown().contains(what))
			continue;
		if (world_->ucNotes().scenes().contains(t.classId))
		{
			scenes++;
			continue;
		}
		to[t.classId].insert(t.bytes, t.shown().replace(what, with));
		n++;
	}
	if (n && !put(to, to.cbegin().key(), tr("Replace \"%1\" with \"%2\"").arg(what, with)))
		return -1;
	if (scenes)
		emit refused(tr("%n text(s) of scenes were left: change them in Scenes.", nullptr, scenes));
	return n;
}

// ---- What rolls up the screen ----

RollsView::RollsView(QWidget *parent) : FileView(parent)
{
	which_ = new QComboBox;
	which_->addItem(tr("Credits"), QStringLiteral("STATIC/ECREDITS.DAT"));
	which_->addItem(tr("Quotes"), QStringLiteral("STATIC/QUOTES.DAT"));
	edit_ = new QPlainTextEdit;
	edit_->setLineWrapMode(QPlainTextEdit::NoWrap);
	apply_ = new QPushButton(tr("&Change"));
	auto *note = new QLabel(tr("Each line here rolls up on its own; * in it begins the next line on the screen. A sign at the front of a line on the screen: "
		"+ a title that stays on top, & a name in the large letters, } what they did, ~ who said it, further in."));
	note->setWordWrap(true);
	auto *bar = new QHBoxLayout;
	bar->addWidget(which_);
	bar->addStretch();
	bar->addWidget(apply_);
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(4, 4, 4, 4);
	v->addLayout(bar);
	v->addWidget(edit_, 1);
	v->addWidget(note);
	connect(which_, &QComboBox::currentIndexChanged, this, [this] { fill(); });
	connect(edit_, &QPlainTextEdit::textChanged, this, [this] { apply_->setEnabled(edit_->document()->isModified()); });
	connect(apply_, &QPushButton::clicked, this, &RollsView::apply);
	fill();
}

QStringList RollsView::paths() const { return {QStringLiteral("STATIC/ECREDITS.DAT"), QStringLiteral("STATIC/QUOTES.DAT")}; }

void RollsView::fill()
{
	const QByteArray file = world_ ? world_->media(which_->currentData().toString()) : QByteArray();
	edit_->setPlainText(Rolls::text(file));
	edit_->setEnabled(!file.isEmpty());
	edit_->document()->setModified(false);
	apply_->setEnabled(false);
}

void RollsView::setText(const QString &text)
{
	edit_->setPlainText(text);
	edit_->document()->setModified(true);
}

void RollsView::apply()
{
	QString error;
	const QByteArray file = Rolls::file(edit_->toPlainText(), Scenes::knownLetters(), &error);
	if (file.isEmpty())
		return emit refused(error);
	emit changeAsked(which_->currentData().toString(), file, which_->currentIndex() ? tr("Change the quotes") : tr("Change the credits"));
}
