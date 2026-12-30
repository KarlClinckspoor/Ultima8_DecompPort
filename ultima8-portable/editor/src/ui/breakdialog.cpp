#include "ui/breakdialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>

#include "data/ucode.h"

BreakDialog::BreakDialog(Kind kind, const QString &title, const Answer &now, const std::function<QString(const Answer &)> &check, QWidget *parent)
	: QDialog(parent), check_(check)
{
	setWindowTitle(tr("Breakpoint"));
	auto *form = new QFormLayout(this);
	auto *head = new QLabel(title);
	head->setWordWrap(true);
	form->addRow(head);
	if (kind == Item)
	{
		item_ = new QSpinBox;
		item_->setRange(1, 9215);
		item_->setValue(now.number);
		item_->setToolTip(tr("The number in brackets after an item's name in the list Running. 1 is the Avatar"));
		form->addRow(tr("&Item's number:"), item_);
	}
	else if (kind == Event || kind == Function)
	{
		choice_ = new QComboBox;
		if (kind == Event)
		{
			for (int e = 0; e < Ucode::EventCount; e++)
				if (!Ucode::eventName(e).isEmpty())
					choice_->addItem(Ucode::eventName(e), e);
		}
		else
		{
			for (int k = 0; k < Ucode::intrinsicCount(); k++)
				choice_->addItem(QString::fromLatin1(Ucode::intrinsic(k)->name), k);
			choice_->setEditable(true);
			choice_->setInsertPolicy(QComboBox::NoInsert);
			choice_->completer()->setFilterMode(Qt::MatchContains);
			choice_->completer()->setCompletionMode(QCompleter::PopupCompletion);
		}
		choice_->setCurrentIndex(qMax(0, choice_->findData(now.number)));
		form->addRow(kind == Event ? tr("&Event:") : tr("&Function:"), choice_);
	}
	else if (kind == Watch)
	{
		watch_ = new QLineEdit(now.watch);
		watch_->setPlaceholderText(tr("flag[12:3] or item[300].quality"));
		form->addRow(tr("&Watched:"), watch_);
	}
	when_ = new QLineEdit(now.when);
	when_->setPlaceholderText(kind == Line || kind == Watch ? tr("always; or local_4 == 3") : tr("always; or item.quality == 3"));
	when_->setToolTip(tr("A variable, flag[12:3], item.quality (of the item the script is for) or item[300].frame, then ==, !=, <, <=, > or >=, "
		"and a number or a \"text\""));
	form->addRow(tr("&Only if:"), when_);
	count_ = new QSpinBox;
	count_->setRange(0, 1000000);
	count_->setSpecialValueText(tr("each time"));
	count_->setValue(now.count);
	count_->setToolTip(tr("Stops once, the time of this number that it comes true. It counts again when the breakpoint is changed or a game is started"));
	form->addRow(tr("Only &time number:"), count_);
	quiet_ = new QCheckBox(tr("&Do not stop: write a line in the list Log"));
	quiet_->setChecked(now.quiet);
	form->addRow(quiet_);
	log_ = new QLineEdit(now.log);
	log_->setPlaceholderText(tr("local_2, flag[12:3], item.frame"));
	log_->setEnabled(now.quiet);
	connect(quiet_, &QCheckBox::toggled, log_, &QWidget::setEnabled);
	form->addRow(tr("With the &values of:"), log_);
	wrong_ = new QLabel;
	wrong_->setWordWrap(true);
	wrong_->setMinimumWidth(420);
	form->addRow(wrong_);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	connect(buttons, &QDialogButtonBox::accepted, this, &BreakDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	form->addRow(buttons);
}

BreakDialog::Answer BreakDialog::answer() const
{
	Answer a;
	if (item_)
		a.number = item_->value();
	if (choice_)
	{
		// What was typed counts, also when it was not chosen from the list.
		const int at = choice_->findText(choice_->currentText());
		a.number = at < 0 ? -1 : choice_->itemData(at).toInt();
	}
	if (watch_)
		a.watch = watch_->text().trimmed();
	a.when = when_->text().trimmed();
	a.count = count_->value();
	a.quiet = quiet_->isChecked();
	a.log = log_->text().trimmed();
	return a;
}

QString BreakDialog::wrong() const
{
	return wrong_->text();
}

void BreakDialog::accept()
{
	const Answer a = answer();
	const QString why = a.number < 0 ? tr("The game has no function of that name.") : check_(a);
	wrong_->setText(why);
	if (why.isEmpty())
		QDialog::accept();
}
