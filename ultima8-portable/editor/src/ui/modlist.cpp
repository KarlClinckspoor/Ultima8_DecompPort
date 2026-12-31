#include "ui/modlist.h"

#include "data/modfile.h"
#include "data/world.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

ModList::ModList(const World &world, const QString &folder, QWidget *parent)
	: QDialog(parent)
{
	setWindowTitle(tr("Mods That Come with It"));
	auto *all = new QVBoxLayout(this);
	auto *top = new QLabel(tr("They change the game's files in %1.").arg(QDir::toNativeSeparators(world.dataDir())));
	top->setTextFormat(Qt::PlainText);
	top->setWordWrap(true);
	all->addWidget(top);
	auto *area = new QScrollArea;
	auto *inside = new QWidget;
	auto *list = new QVBoxLayout(inside);
	area->setWidgetResizable(true);
	all->addWidget(area, 1);

	const QDir dir(folder);
	for (const QString &file : dir.entryList({"*.u8mod"}, QDir::Files, QDir::Name))
	{
		QFile f(dir.filePath(file));
		Mod::Info info;
		Mod::Applied made;
		QString error, state;
		const QByteArray mod = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
		auto *box = new QCheckBox;
		if (!Mod::read(mod, &info, &error) || !Mod::apply(world, mod, &made, &error))
			state = error.isEmpty() ? f.errorString() : error;
		else if (!made.clashes.isEmpty())
			state = tr("Cannot be put on this copy: %1").arg(made.clashes.first());
		else if (made.files.isEmpty())
		{
			state = tr("On already.");
			box->setChecked(true);
		}
		box->setText(QString(info.name.isEmpty() ? file : info.name).replace('&', QLatin1String("&&")));
		box->setObjectName(file);
		box->setEnabled(state.isEmpty());
		QFont bold = box->font();
		bold.setBold(true);
		box->setFont(bold);
		list->addWidget(box);
		auto *about = new QLabel(info.about + (state.isEmpty() || info.about.isEmpty() ? QString() : QStringLiteral("\n")) + state);
		about->setTextFormat(Qt::PlainText);
		about->setWordWrap(true);
		about->setIndent(24);
		list->addWidget(about);
		list->addSpacing(8);
		rows_ << Row{dir.filePath(file), box};
		connect(box, &QCheckBox::toggled, this, [this] { put_->setEnabled(!chosen().isEmpty()); });
	}
	list->addStretch();
	area->setWidget(inside);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
	put_ = buttons->addButton(tr("&Put On"), QDialogButtonBox::AcceptRole);
	put_->setEnabled(false);
	put_->setDefault(true);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	all->addWidget(buttons);
	resize(620, 560);
}

QStringList ModList::chosen() const
{
	QStringList paths;
	for (const Row &r : rows_)
		if (r.box->isEnabled() && r.box->isChecked())
			paths << r.path;
	return paths;
}
