#include "ui/soundsview.h"

#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSaveFile>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "data/effects.h"
#include "data/flex.h"
#include "data/tunes.h"
#include "data/voices.h"
#include "data/world.h"
#include "ui/flowlayout.h"
#include "ui/player.h"

SoundsView::SoundsView(Kind kind, QWidget *parent) : QWidget(parent), kind_(kind), player_(new Player(this))
{
	const bool tunes = kind_ == Tunes_;
	list_ = new QTreeWidget;
	list_->setHeaderLabels({tr("Number"), tr("Name"), tr("Seconds")});
	list_->setRootIsDecorated(false);
	list_->setAlternatingRowColors(true);
	list_->setUniformRowHeights(true);
	play_ = new QPushButton(tr("&Play"));
	stop_ = new QPushButton(tr("S&top"));
	save_ = new QPushButton(tunes ? tr("Save as &MIDI...") : tr("Save as &WAV..."));
	replace_ = new QPushButton(tr("&Replace..."));
	replace_->setToolTip(tunes ? tr("With a MIDI file") : tr("With a WAV file"));
	about_ = new QLabel(tunes
		? tr("Played here with plain sounds. The game plays them on the sound card or MT-32 it is set up for. A script or a music item starts a tune by its number.")
		: tr("A script starts an effect by its number."));
	about_->setWordWrap(true);
	auto *bar = new FlowLayout;
	for (QPushButton *b : {play_, stop_, save_, replace_})
		bar->addWidget(b);
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(4, 4, 4, 4);
	v->addWidget(list_, 1);
	v->addLayout(bar);
	v->addWidget(about_);
	connect(play_, &QPushButton::clicked, this, &SoundsView::play);
	connect(stop_, &QPushButton::clicked, player_, &Player::stop);
	connect(save_, &QPushButton::clicked, this, &SoundsView::save);
	connect(replace_, &QPushButton::clicked, this, &SoundsView::replace);
	connect(list_, &QTreeWidget::itemDoubleClicked, this, &SoundsView::play);
	connect(list_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *now) {
		for (QPushButton *b : {play_, save_, replace_})
			b->setEnabled(now);
	});
	fill();
}

QString SoundsView::path() const { return kind_ == Tunes_ ? QStringLiteral("SOUND/MUSIC.FLX") : QStringLiteral("SOUND/SOUND.FLX"); }
int SoundsView::count() const { return list_->topLevelItemCount(); }
int SoundsView::selected() const { return list_->currentItem() ? list_->currentItem()->data(0, Qt::UserRole).toInt() : -1; }

bool SoundsView::select(int number)
{
	for (int i = 0; i < count(); i++)
		if (list_->topLevelItem(i)->data(0, Qt::UserRole).toInt() == number)
		{
			list_->setCurrentItem(list_->topLevelItem(i));
			return true;
		}
	return false;
}

void SoundsView::setWorld(const World *world)
{
	player_->stop();
	world_ = world;
	fill();
}

void SoundsView::reload(const QString &changed)
{
	if (changed == path())
		fill();
}

void SoundsView::fill()
{
	const int was = selected();
	list_->clear();
	Flex flex;
	QString error;
	if (world_ && flex.setData(world_->media(path()), path(), &error))
	{
		const QStringList names = kind_ == Tunes_ ? Tunes::names(flex.record(0)) : Effects::names(flex.record(0));
		for (int n = 1; n < flex.count() && n < names.size(); n++)
		{
			if (!flex.size(n))
				continue;
			double seconds = double(Voices::samplesIn(flex.record(n))) / Voices::Rate;
			if (QVector<Tunes::Event> events; kind_ == Tunes_)
				seconds = Tunes::readXmi(flex.record(n), &events, &error) ? Tunes::seconds(events) : 0;
			auto *row = new QTreeWidgetItem(list_, {QString::number(n), names[n], QString::number(seconds, 'f', 1)});
			row->setData(0, Qt::UserRole, n);
			row->setTextAlignment(2, Qt::AlignRight | Qt::AlignVCenter);
		}
	}
	if (!select(was) && count())
		list_->setCurrentItem(list_->topLevelItem(0));
	for (QPushButton *b : {play_, stop_, save_, replace_})
		b->setEnabled(count() > 0);
}

QByteArray SoundsView::exported(QString *error) const
{
	Flex flex;
	if (!world_ || selected() < 0 || !flex.setData(world_->media(path()), path(), error))
		return QByteArray();
	if (kind_ == Tunes_)
	{
		QVector<Tunes::Event> events;
		return Tunes::readXmi(flex.record(selected()), &events, error) ? Tunes::writeMidi(events) : QByteArray();
	}
	QByteArray samples;
	int rate = 0;
	return Voices::decode(flex.record(selected()), &samples, &rate, error) ? Voices::writeWav(samples, rate) : QByteArray();
}

QByteArray SoundsView::with(const QByteArray &file, QString *note, QString *error) const
{
	Flex flex;
	const int n = selected();
	if (!world_ || n < 0 || !flex.setData(world_->media(path()), path(), error))
		return QByteArray();
	QVector<QByteArray> records;
	for (int i = 0; i < flex.count(); i++)
		records << flex.record(i);
	if (kind_ == Effects_)
	{
		QByteArray samples;
		if (!Voices::readWav(file, false, &samples, error))
			return QByteArray();
		if (samples.size() > Voices::MaxSamples)
		{
			*error = tr("It is too long: %1 seconds, and there is room for %2.").arg(samples.size() / Voices::Rate).arg(Voices::MaxSamples / Voices::Rate);
			return QByteArray();
		}
		records[n] = Voices::encode(samples);
		return buildFlex(flex.bytes(), records, false);
	}
	QVector<Tunes::Event> events;
	if (!Tunes::readMidi(file, &events, error))
		return QByteArray();
	// One tune for both kinds of card: the AdLib's has no other drums than these.
	const int drums = Tunes::withoutMissingDrums(&events);
	QStringList unknown;
	for (int i : Tunes::missing(events, flex.record(Tunes::Instruments)))
		unknown << tr("%1 of bank %2").arg(i & 0xff).arg(i >> 8);
	if (!unknown.isEmpty())
	{
		*error = tr("It uses instruments the game has not, and the game would stop: %1.").arg(unknown.join(", "));
		return QByteArray();
	}
	const QByteArray xmi = Tunes::writeXmi(events);
	if (xmi.size() > 0xfff0)
	{
		*error = tr("It is too big: %1 bytes, and there is room for 65520.").arg(xmi.size());
		return QByteArray();
	}
	if (note && drums)
		*note = tr("%n notes of drums the game has no sound for were left out.", nullptr, drums);
	records[n] = xmi;
	if (n + Tunes::AdLib < records.size() && !records[n + Tunes::AdLib].isEmpty())
		records[n + Tunes::AdLib] = xmi;
	return buildFlex(flex.bytes(), records, false);
}

void SoundsView::play()
{
	QString error;
	QByteArray wav;
	if (kind_ == Tunes_)
	{
		Flex flex;
		QVector<Tunes::Event> events;
		if (world_ && selected() >= 0 && flex.setData(world_->media(path()), path(), &error) && Tunes::readXmi(flex.record(selected()), &events, &error))
			wav = Voices::writeWav(Tunes::render(events), Tunes::RenderRate);
	}
	else
		wav = exported(&error);
	if (wav.isEmpty() || !player_->play(wav, &error))
		emit refused(error);
}

void SoundsView::save()
{
	QString error;
	const QByteArray bytes = exported(&error);
	if (bytes.isEmpty())
		return emit refused(error);
	const QString name = list_->currentItem()->text(1).isEmpty() ? QString::number(selected()) : list_->currentItem()->text(1);
	const QString to = kind_ == Tunes_ ? QFileDialog::getSaveFileName(this, tr("Save the Tune"), name + ".mid", tr("MIDI files (*.mid)"))
		: QFileDialog::getSaveFileName(this, tr("Save the Sound"), name + ".wav", tr("Sounds (*.wav)"));
	if (to.isEmpty())
		return;
	QSaveFile f(to);
	if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit())
		emit refused(tr("%1: %2").arg(to, f.errorString()));
}

void SoundsView::replace()
{
	const QString from = kind_ == Tunes_ ? QFileDialog::getOpenFileName(this, tr("Another Tune"), QString(), tr("MIDI files (*.mid *.midi *.rmi)"))
		: QFileDialog::getOpenFileName(this, tr("Another Sound"), QString(), tr("Sounds (*.wav)"));
	if (from.isEmpty())
		return;
	QFile f(from);
	if (!f.open(QIODevice::ReadOnly))
		return emit refused(tr("%1: %2").arg(from, f.errorString()));
	QString note, error;
	const QByteArray made = with(f.readAll(), &note, &error);
	if (made.isEmpty())
		return emit refused(error);
	emit changeAsked(path(), made, kind_ == Tunes_ ? tr("Replace tune %1").arg(selected()) : tr("Replace sound %1").arg(selected()));
	if (!note.isEmpty())
		emit told(note);
}

void SoundsView::hideEvent(QHideEvent *e)
{
	player_->stop();
	QWidget::hideEvent(e);
}
