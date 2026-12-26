#include "ui/talkdialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

#include "data/scene.h"
#include "data/world.h"

enum { Question, Answer, After, IfFlag, SetFlag, Columns };

// A text on lines of its own in the form is one line in the game, which breaks it itself.
static QString line(const QPlainTextEdit *e)
{
	return e->toPlainText().simplified();
}

TalkDialog::TalkDialog(const World &world, const QString &who, const Talk &talk, QWidget *parent) : QDialog(parent)
{
	setWindowTitle(tr("Conversation: %1").arg(who));
	auto text = [this](const QString &is, const QString &hint) {
		auto *e = new QPlainTextEdit(is);
		e->setPlaceholderText(hint);
		e->setTabChangesFocus(true);
		e->setMaximumHeight(56);
		connect(e, &QPlainTextEdit::textChanged, this, &TalkDialog::check);
		return e;
	};
	first_ = text(talk.first, tr("What they say when the Avatar first speaks to them"));
	again_ = text(talk.again, tr("The next times; empty: the same"));
	farewell_ = text(talk.farewell, tr("Their last words; may be empty"));
	leave_ = new QLineEdit(talk.leave);
	leave_->setToolTip(tr("Always among the questions: it ends the conversation"));
	connect(leave_, &QLineEdit::textChanged, this, &TalkDialog::check);
	met_ = new QSpinBox;
	met_->setRange(-1, World::FlagFileSize * 8 - 1);
	met_->setSpecialValueText(tr("none"));
	met_->setToolTip(tr("The global flag that remembers they have met"));
	met_->setValue(talk.metFlag >= 0 ? talk.metFlag : Scenes::freeFlag(world.usecode(), world.ucNotes(), world.flagBytes()));
	connect(met_, &QSpinBox::valueChanged, this, &TalkDialog::check);

	questions_ = new QTableWidget(0, Columns);
	questions_->setHorizontalHeaderLabels({tr("The Avatar asks"), tr("They answer"), tr("After question"), tr("Only when flag"), tr("Sets flag")});
	questions_->horizontalHeaderItem(After)->setToolTip(tr("The number of the question that brings this one up; empty: it is there from the start"));
	questions_->horizontalHeaderItem(IfFlag)->setToolTip(tr("The question comes up only when this global flag is set; empty: always"));
	questions_->horizontalHeaderItem(SetFlag)->setToolTip(tr("Asking it sets this global flag, for scripts and other conversations; empty: none"));
	questions_->horizontalHeader()->setSectionResizeMode(Question, QHeaderView::Interactive);
	questions_->horizontalHeader()->setSectionResizeMode(Answer, QHeaderView::Stretch);
	questions_->setColumnWidth(Question, 220);
	questions_->setSelectionBehavior(QAbstractItemView::SelectRows);
	questions_->setWordWrap(true);
	connect(questions_, &QTableWidget::cellChanged, this, [this](int row, int) {
		if (!filling_)
		{
			questions_->resizeRowToContents(row);
			check();
		}
	});
	auto *bar = new QHBoxLayout;
	auto button = [&](const QString &name, auto fn) {
		auto *b = new QPushButton(name);
		b->setAutoDefault(false);
		connect(b, &QPushButton::clicked, this, fn);
		bar->addWidget(b);
	};
	button(tr("Add a Question"), [this] {
		addRow(Talk::Topic());
		questions_->setCurrentCell(questions_->rowCount() - 1, Question);
		questions_->editItem(questions_->item(questions_->rowCount() - 1, Question));
		check();
	});
	button(tr("Remove"), [this] {
		const int gone = questions_->currentRow();
		if (gone < 0)
			return;
		Talk t = this->talk();
		t.topics.removeAt(gone);
		for (Talk::Topic &o : t.topics)
			o.after = o.after == gone ? -1 : o.after > gone ? o.after - 1 : o.after;
		filling_ = true;
		questions_->setRowCount(0);
		for (const Talk::Topic &o : t.topics)
			addRow(o);
		filling_ = false;
		check();
	});
	button(tr("Up"), [this] { move(-1); });
	button(tr("Down"), [this] { move(1); });
	bar->addStretch(1);

	problem_ = new QLabel;
	problem_->setWordWrap(true);
	problem_->setStyleSheet("color: #e0b050;");
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	ok_ = buttons->button(QDialogButtonBox::Ok);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

	auto *form = new QFormLayout;
	form->addRow(tr("Greeting"), first_);
	form->addRow(tr("Later greeting"), again_);
	form->addRow(tr("Have met: flag"), met_);
	auto *end = new QFormLayout;
	end->addRow(tr("To leave, say"), leave_);
	end->addRow(tr("Farewell"), farewell_);
	auto *v = new QVBoxLayout(this);
	v->addLayout(form);
	v->addWidget(questions_, 1);
	v->addLayout(bar);
	v->addLayout(end);
	v->addWidget(problem_);
	v->addWidget(buttons);
	filling_ = true;
	for (const Talk::Topic &t : talk.topics)
		addRow(t);
	filling_ = false;
	questions_->resizeRowsToContents();
	resize(900, 680);
	check();
}

void TalkDialog::addRow(const Talk::Topic &t)
{
	const bool was = filling_;
	filling_ = true;
	const int row = questions_->rowCount();
	questions_->insertRow(row);
	auto number = [](int n) { return n < 0 ? QString() : QString::number(n); };
	const QString cells[Columns] = {t.question, t.answer, number(t.after < 0 ? -1 : t.after + 1), number(t.ifFlag), number(t.setFlag)};
	for (int c = 0; c < Columns; c++)
		questions_->setItem(row, c, new QTableWidgetItem(cells[c]));
	filling_ = was;
}

void TalkDialog::move(int by)
{
	const int row = questions_->currentRow(), to = row + by;
	if (row < 0 || to < 0 || to >= questions_->rowCount())
		return;
	Talk t = talk();
	t.topics.swapItemsAt(row, to);
	for (Talk::Topic &o : t.topics)
		o.after = o.after == row ? to : o.after == to ? row : o.after;
	filling_ = true;
	questions_->setRowCount(0);
	for (const Talk::Topic &o : t.topics)
		addRow(o);
	filling_ = false;
	questions_->setCurrentCell(to, Question);
	check();
}

Talk TalkDialog::talk() const
{
	Talk t;
	t.first = line(first_);
	t.again = line(again_);
	t.farewell = line(farewell_);
	t.leave = leave_->text().simplified();
	t.metFlag = t.again.isEmpty() ? -1 : met_->value();
	for (int r = 0; r < questions_->rowCount(); r++)
	{
		auto cell = [&](int c) { return questions_->item(r, c) ? questions_->item(r, c)->text().simplified() : QString(); };
		// What is no number is no flag of the game's: problem says so.
		auto number = [&](int c) {
			bool ok = false;
			const int n = cell(c).toInt(&ok, 0);
			return cell(c).isEmpty() ? -1 : ok && n >= 0 ? n : int(World::FlagFileSize * 8);
		};
		Talk::Topic o;
		o.question = cell(Question);
		o.answer = cell(Answer);
		o.after = cell(After).isEmpty() ? -1 : number(After) - 1;
		if (!cell(After).isEmpty() && o.after < 0)
			o.after = questions_->rowCount();
		o.ifFlag = number(IfFlag);
		o.setFlag = number(SetFlag);
		t.topics << o;
	}
	return t;
}

void TalkDialog::check()
{
	if (filling_)
		return;
	int topic = -1;
	const QString why = talk().problem(&topic);
	problem_->setText(why.isEmpty() || topic < 0 ? why : tr("Question %1: %2").arg(topic + 1).arg(why));
	ok_->setEnabled(why.isEmpty());
	met_->setEnabled(!line(again_).isEmpty());
}
