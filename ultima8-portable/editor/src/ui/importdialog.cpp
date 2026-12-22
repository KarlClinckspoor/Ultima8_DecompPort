#include "ui/importdialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

ImportDialog::ImportDialog(const World &here, std::unique_ptr<World> there, QWidget *parent)
	: QDialog(parent), here_(here), there_(std::move(there))
{
	setWindowTitle(tr("Import a Map"));
	from_ = new QComboBox;
	for (int m : there_->mapNumbers())
	{
		if (there_->savedItemCount(m) == 0)
			continue;
		const QString name = there_->gameNames()->maps.value(m);
		from_->addItem((name.isEmpty() ? tr("Map %1").arg(m) : QStringLiteral("%1 · %2").arg(m).arg(name))
			+ tr(" (%n items)", nullptr, there_->savedItemCount(m)), m);
	}
	to_ = new QComboBox;
	for (int m : MapImport::freeNumbers(here_))
		to_->addItem(QString::number(m), m);
	changed_ = new QCheckBox(tr("Bring shapes that were changed there, or here, under new numbers"));
	changed_->setToolTip(tr("Then the map looks as it does there. What the game does with a shape by its number (doors, keys, water) does "
		"not go with it"));
	text_ = new QTextBrowser;
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel);
	ok_ = buttons->addButton(tr("&Import"), QDialogButtonBox::AcceptRole);
	auto *form = new QFormLayout;
	form->addRow(tr("From:"), new QLabel(QDir::toNativeSeparators(there_->dataDir())));
	form->addRow(tr("&Map:"), from_);
	form->addRow(tr("&Number here:"), to_);
	form->addRow(changed_);
	auto *v = new QVBoxLayout(this);
	v->addLayout(form);
	v->addWidget(text_, 1);
	v->addWidget(buttons);
	resize(620, 480);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(from_, &QComboBox::currentIndexChanged, this, &ImportDialog::choose);
	connect(to_, &QComboBox::currentIndexChanged, this, &ImportDialog::work);
	connect(changed_, &QCheckBox::toggled, this, &ImportDialog::work);
	choose();
}

// Its own number, when that is free.
void ImportDialog::choose()
{
	const int same = to_->findData(from_->currentData());
	const QSignalBlocker quiet(to_);
	if (same >= 0)
		to_->setCurrentIndex(same);
	work();
}

void ImportDialog::work()
{
	plan_ = MapImport();
	if (from_->currentIndex() < 0 || to_->currentIndex() < 0)
		plan_.error = from_->currentIndex() < 0 ? tr("That game has no maps with items.") : tr("No map number is free here.");
	else
	{
		QApplication::setOverrideCursor(Qt::WaitCursor);
		plan_ = MapImport::plan(here_, *there_, from_->currentData().toInt(), to_->currentData().toInt(), changed_->isChecked());
		QApplication::restoreOverrideCursor();
	}
	QString html;
	if (!plan_.error.isEmpty())
		html = QStringLiteral("<p><b>%1</b></p>").arg(plan_.error.toHtmlEscaped());
	else
	{
		auto list = [&](const QString &title, const QStringList &lines) {
			if (lines.isEmpty())
				return;
			html += QStringLiteral("<p><b>%1</b></p><ul>").arg(title.toHtmlEscaped());
			for (const QString &l : lines)
				html += QStringLiteral("<li>%1</li>").arg(l.toHtmlEscaped());
			html += QStringLiteral("</ul>");
		};
		list(tr("What comes"), plan_.brings);
		list(tr("Not as it was there"), plan_.notes);
	}
	text_->setHtml(html);
	ok_->setEnabled(plan_.error.isEmpty());
}
