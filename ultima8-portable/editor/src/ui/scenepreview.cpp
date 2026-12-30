#include "ui/scenepreview.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QSettings>
#include <QToolButton>

#include "data/flex.h"
#include "data/tunes.h"
#include "data/voices.h"
#include "ui/mapview.h"
#include "ui/player.h"

ScenePreview::ScenePreview(MapView *view, QWidget *parent) : QFrame(parent), view_(view), tune_(new Player(this))
{
	setObjectName(QStringLiteral("scenePreview"));
	setStyleSheet(QStringLiteral("#scenePreview { background: #54400c; } #scenePreview QLabel, #scenePreview QCheckBox { color: #ffeec0; }"));
	for (int i = 0; i < 3; i++)
		effects_ << new Player(this);
	auto *row = new QHBoxLayout(this);
	row->setContentsMargins(8, 3, 8, 3);
	auto button = [&](const QString &text, const QString &tip) {
		auto *b = new QToolButton;
		b->setText(text);
		b->setToolTip(tip);
		row->addWidget(b);
		return b;
	};
	pause_ = button(tr("Pause"), tr("Hold the scene where it is, or go on"));
	stop_ = button(tr("Stop"), tr("End it: the map is as it was"));
	auto *back = button(tr("Back to the Steps"), tr("End it, and open the scene at the step it was at"));
	sound_ = new QCheckBox(tr("Sound"));
	sound_->setChecked(QSettings().value(QStringLiteral("scenes/sound"), true).toBool());
	row->addWidget(sound_);
	label_ = new QLabel;
	label_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	row->addWidget(label_, 1);
	connect(pause_, &QToolButton::clicked, this, [this] {
		if (!play_)
			return;
		if (play_->over())
		{
			const Scene scene = scene_;
			QString error;
			start(*world_, scene, from_, map_, &error);
		}
		else
			setPaused(!paused_);
	});
	connect(stop_, &QToolButton::clicked, this, &ScenePreview::stop);
	connect(back, &QToolButton::clicked, this, &ScenePreview::backAsked);
	connect(sound_, &QCheckBox::toggled, this, [this](bool on) {
		QSettings().setValue(QStringLiteral("scenes/sound"), on);
		setSound(on);
	});
	timer_.setInterval(1000 / ScenePlay::TicksASecond);
	timer_.setTimerType(Qt::PreciseTimer);
	connect(&timer_, &QTimer::timeout, this, [this] {
		// As many as the time that went by, but no jump after the computer was busy.
		const qint64 due = clock_.elapsed() * ScenePlay::TicksASecond / 1000;
		const int n = int(std::min<qint64>(due - gone_, 6));
		gone_ = due;
		if (n > 0)
			advance(n);
	});
	hide();
}

ScenePreview::~ScenePreview() = default;

bool ScenePreview::start(const World &world, const Scene &scene, int from, int map, QString *error)
{
	stop();
	auto play = std::make_unique<ScenePlay>(world, scene, from, map);
	if (!play->problem().isEmpty())
	{
		*error = play->problem();
		return false;
	}
	world_ = &world;
	scene_ = scene;
	from_ = from;
	map_ = map;
	play_ = std::move(play);
	tunes_.clear();
	sounds_.clear();
	mute_.clear();
	told_ = -2;
	show();
	view_->setZoom(std::max<qreal>(1, view_->zoom()));	// the small picture of the whole map has no one moving
	setPaused(false);
	show_();
	return true;
}

void ScenePreview::setPaused(bool on)
{
	paused_ = on;
	gone_ = 0;
	clock_.start();
	if (on || !play_)
		timer_.stop();
	else
		timer_.start();
	pause_->setText(play_ && play_->over() ? tr("Play Again") : on ? tr("Go On") : tr("Pause"));
	showText();
}

void ScenePreview::setSound(bool on)
{
	const QSignalBlocker quiet(sound_);
	sound_->setChecked(on);
	if (!on)
	{
		tune_->stop();
		for (Player *p : effects_)
			p->stop();
	}
}

void ScenePreview::stop()
{
	if (!play_)
		return;
	timer_.stop();
	tune_->stop();
	for (Player *p : effects_)
		p->stop();
	play_.reset();
	hide();
	view_->setCast({}, {});
	view_->setLive(LiveOverlay());
	emit stepChanged(-1, -1, -1);
	emit stopped();
}

void ScenePreview::advance(int ticks)
{
	if (!play_ || play_->over())
		return;
	for (int i = 0; i < ticks && play_->tick(); i++)
		;
	hear();
	show_();
	if (play_ && play_->over())
	{
		timer_.stop();
		tune_->stop();
		setPaused(true);
	}
}

// On one line; all of it in the tooltip.
void ScenePreview::showText()
{
	if (!play_)
		return;
	QString line = play_->over() ? tr("%1 has ended.").arg(scene_.name) : tr("%1, step %2 of %3.").arg(scene_.name).arg(play_->step() + 1).arg(scene_.steps.size());
	if (!play_->skipped().isEmpty())
		line += QLatin1Char(' ') + tr("Steps not played: %1 (point here to see which).").arg(play_->skipped().size());
	if (!mute_.isEmpty())
		line += QLatin1Char(' ') + mute_;
	label_->setText(line);
	label_->setToolTip(QStringLiteral("<p>%1</p>").arg(text().toHtmlEscaped()));
}

QString ScenePreview::text() const
{
	if (!play_)
		return QString();
	QString out;
	if (play_->over())
		out = tr("%1 has ended.").arg(scene_.name);
	else if (play_->step() < scene_.steps.size())
		out = tr("%1, step %2 of %3: %4").arg(scene_.name).arg(play_->step() + 1).arg(scene_.steps.size())
			.arg(says_ ? says_(scene_.steps[play_->step()]).simplified() : QString());
	if (!play_->skipped().isEmpty())
		out += QLatin1Char(' ') + tr("Not played: %1.").arg(play_->skippedText());
	if (!mute_.isEmpty())
		out += QLatin1Char(' ') + mute_;
	return out;
}

void ScenePreview::hear()
{
	for (const ScenePlay::Heard &h : play_->takeHeard())
	{
		if (!sound_->isChecked() || !mute_.isEmpty())
			continue;
		QMap<int, QByteArray> &known = h.music ? tunes_ : sounds_;
		QString error;
		if (!known.contains(h.number))
		{
			QByteArray wav;
			Flex flex;
			if (flex.setData(world_->media(h.music ? QStringLiteral("SOUND/MUSIC.FLX") : QStringLiteral("SOUND/SOUND.FLX")), QStringLiteral("SOUND"), &error)
				&& h.number > 0 && h.number < flex.count())
			{
				QVector<Tunes::Event> events;
				QByteArray samples;
				int rate = 0;
				if (h.music ? Tunes::readXmi(flex.record(h.number), &events, &error) : Voices::decode(flex.record(h.number), &samples, &rate, &error))
					wav = h.music ? Voices::writeWav(Tunes::render(events), Tunes::RenderRate) : Voices::writeWav(samples, rate);
			}
			known.insert(h.number, wav);
		}
		const QByteArray wav = known[h.number];
		if (h.music)
			tune_->stop();		// tune 0 is silence
		if (wav.isEmpty())
			continue;
		Player *p = h.music ? tune_ : effects_[nextEffect_++ % effects_.size()];
		if (!p->play(wav, &error))
			mute_ = tr("Nothing is heard: %1").arg(error);
	}
}

void ScenePreview::show_()
{
	if (showing_)
		return;
	showing_ = true;
	if (view_->mapNumber() != play_->map())
		emit mapNeeded(play_->map());
	showing_ = false;
	if (!play_)
		return;
	QVector<MapItem> cast;
	QSet<int> hidden;
	LiveOverlay o;
	o.map = play_->map();
	o.preview = true;
	o.cx = play_->cameraX();
	o.cy = play_->cameraY();
	o.cz = play_->cameraZ();
	o.faded = play_->faded();
	o.white = play_->white();
	for (const ScenePlay::Actor &a : play_->actors())
	{
		if (a.home == play_->map())
			hidden << a.item;
		if (a.map == play_->map())
			cast << a.now;
	}
	for (const ScenePlay::Said &s : play_->said())
	{
		const MapItem &it = play_->actors()[s.who].now;
		o.said << LiveOverlay::Said{it.x, it.y, it.z + world_->shapes().type(it.shape).zSize * 8, s.text};
	}
	if (!play_->over() && play_->step() < scene_.steps.size())
		o.caption = tr("Step %1: %2").arg(play_->step() + 1).arg(says_ ? says_(scene_.steps[play_->step()]).simplified() : QString());
	view_->setCast(cast, hidden);
	view_->setLive(o);
	view_->centerOn(MapRender::playerScreen(o.cx, o.cy, o.cz).center());
	const int now = play_->over() ? -1 : play_->step();
	if (now != told_)
	{
		told_ = now;
		showText();
		emit stepChanged(scene_.classId, scene_.routine, now);
	}
}
