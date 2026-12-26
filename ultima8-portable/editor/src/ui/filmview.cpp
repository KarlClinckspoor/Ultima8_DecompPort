#include "ui/filmview.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QSpinBox>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QSaveFile>
#include <QSignalBlocker>
#include <QSlider>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "data/language.h"
#include "data/tunes.h"
#include "data/voices.h"
#include "data/world.h"
#include "ui/flowlayout.h"
#include "ui/player.h"

// The picture as large as fits, its pixels a little taller than wide as on the screens of the time.
class FilmScreen : public QWidget
{
public:
	FilmScreen() { setMinimumSize(Film::Width, Film::Height * 6 / 5); }
	void set(const QImage &image)
	{
		image_ = image;
		update();
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter p(this);
		p.fillRect(rect(), Qt::black);
		if (image_.isNull())
			return;
		QSize s(Film::Width * 5, Film::Height * 6);
		s.scale(size(), Qt::KeepAspectRatio);
		p.drawImage(QRect(QPoint((width() - s.width()) / 2, (height() - s.height()) / 2), s), image_);
	}

private:
	QImage image_;
};

static QString clockText(int ms)
{
	return QStringLiteral("%1:%2.%3").arg(ms / 60000).arg(ms / 1000 % 60, 2, 10, QLatin1Char('0')).arg(ms / 100 % 10);
}

FilmView::FilmView(QWidget *parent) : QWidget(parent), player_(new Player(this))
{
	files_ = new QComboBox;
	files_->setMinimumContentsLength(16);
	screen_ = new FilmScreen;
	caption_ = new QLabel;
	caption_->setAlignment(Qt::AlignCenter);
	caption_->setWordWrap(true);
	caption_->setMinimumHeight(2 * fontMetrics().height() + 4);
	slider_ = new QSlider(Qt::Horizontal);
	where_ = new QLabel;
	play_ = new QPushButton(tr("&Play"));
	back_ = new QPushButton(tr("Picture &Before"));
	forward_ = new QPushButton(tr("&Next Picture"));
	picture_ = new QPushButton(tr("Save the Pi&cture..."));
	speech_ = new QPushButton(tr("Save the &Speech..."));
	speech_->setToolTip(tr("What is being said, as a WAV"));
	hear_ = new QCheckBox(tr("With the speech"));
	hear_->setChecked(true);
	hear_->setToolTip(tr("Music and sound effects are listed only"));
	list_ = new QTreeWidget;
	list_->setHeaderLabels({tr("At"), tr("What")});
	list_->setRootIsDecorated(false);
	list_->setAlternatingRowColors(true);
	list_->setUniformRowHeights(true);
	list_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);

	auto *left = new QWidget;
	auto *l = new QVBoxLayout(left);
	l->setContentsMargins(0, 0, 0, 0);
	auto *top = new FlowLayout;
	top->addWidget(new QLabel(tr("Film")));
	top->addWidget(files_);
	top->addWidget(where_);
	l->addLayout(top);
	l->addWidget(screen_, 1);
	l->addWidget(caption_);
	l->addWidget(slider_);
	auto *bar = new FlowLayout;
	for (QPushButton *b : {play_, back_, forward_, picture_, speech_})
		bar->addWidget(b);
	bar->addWidget(hear_);
	skip_ = new QPushButton(tr("S&kip This Film"));
	skip_->setToolTip(tr("The game goes on at once where it would play it"));
	replace_ = new QPushButton(tr("&Replace..."));
	replace_->setToolTip(tr("With another film file (SKF)"));
	slides_ = new QPushButton(tr("&Make from Pictures..."));
	slides_->setToolTip(tr("Pictures shown one after the other, with a tune"));
	for (QPushButton *b : {skip_, replace_, slides_})
		bar->addWidget(b);
	connect(skip_, &QPushButton::clicked, this, &FilmView::skip);
	connect(replace_, &QPushButton::clicked, this, &FilmView::replace);
	connect(slides_, &QPushButton::clicked, this, &FilmView::makeSlides);
	l->addLayout(bar);
	auto *split = new QSplitter;
	split->setChildrenCollapsible(false);
	split->addWidget(left);
	split->addWidget(list_);
	list_->setMinimumWidth(120);
	split->setStretchFactor(0, 1);
	split->setSizes({800, 330});
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(4, 4, 4, 4);
	v->addWidget(split);

	timer_.setInterval(20);
	connect(&timer_, &QTimer::timeout, this, &FilmView::tick);
	connect(files_, &QComboBox::activated, this, [this] { showFilm(files_->currentText()); });
	connect(play_, &QPushButton::clicked, this, [this] { playing() ? pause() : play(); });
	connect(back_, &QPushButton::clicked, this, [this] { step(-1); });
	connect(forward_, &QPushButton::clicked, this, [this] { step(1); });
	connect(slider_, &QSlider::valueChanged, this, [this](int ms) {
		if (!filling_)
			seek(ms);
	});
	connect(list_, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *row) { seek(row->data(0, Qt::UserRole).toInt()); });
	auto save = [this](bool picture) {
		pause();
		const QString path = QFileDialog::getSaveFileName(this, picture ? tr("Save the Picture") : tr("Save the Speech"), QString(),
			picture ? tr("Pictures (*.png)") : tr("Sounds (*.wav)"));
		QString error;
		if (!path.isEmpty() && !(picture ? savePicture(path, &error) : saveSpeech(path, &error)))
			emit refused(error);
	};
	connect(picture_, &QPushButton::clicked, this, [save] { save(true); });
	connect(speech_, &QPushButton::clicked, this, [save] { save(false); });
	setGame(nullptr);
}

QStringList FilmView::films() const
{
	QStringList out;
	for (int i = 0; i < files_->count(); i++)
		out << files_->itemText(i);
	return out;
}

void FilmView::setGame(const World *world)
{
	pause();
	const QString was = files_->currentText();
	world_ = world;
	files_->clear();
	film_ = Film();
	if (world_)
		for (const QString &path : World::mediaPaths())
			if (path.endsWith(QLatin1String(".SKF")) && !world_->media(path).isNull())
				files_->addItem(path.section('/', 1));
	files_->setCurrentIndex(std::max(0, files_->findText(was)));
	showFilm(files_->currentText());
}

QString FilmView::path() const
{
	return "STATIC/" + files_->currentText();
}

void FilmView::reload(const QString &changed)
{
	if (changed == path())
		showFilm(files_->currentText());
}

void FilmView::skip()
{
	emit changeAsked(path(), Film::nothing(world_->media(path())), tr("Skip the film %1").arg(files_->currentText()));
}

void FilmView::replace()
{
	const QString from = QFileDialog::getOpenFileName(this, tr("Another Film"), QString(), tr("Films (*.SKF *.skf)"));
	if (from.isEmpty())
		return;
	QFile f(from);
	Film film;
	QString error;
	const QByteArray bytes = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
	if (bytes.isEmpty() || !film.load(bytes, &error))
		emit refused(tr("%1: %2").arg(from, bytes.isEmpty() ? f.errorString() : error));
	else
		emit changeAsked(path(), bytes, tr("Replace the film %1").arg(files_->currentText()));
}

void FilmView::makeSlides()
{
	QStringList from = QFileDialog::getOpenFileNames(this, tr("Pictures, in the Order of Their Names"), QString(), tr("Pictures (*.png *.jpg *.jpeg *.bmp *.gif)"));
	if (from.isEmpty())
		return;
	from.sort();
	QDialog d(this);
	d.setWindowTitle(tr("Make a Film from %n Pictures", nullptr, int(from.size())));
	auto *form = new QFormLayout(&d);
	auto *seconds = new QSpinBox;
	seconds->setRange(1, 600);
	seconds->setValue(6);
	auto *tune = new QComboBox;
	tune->addItem(tr("no music"), 0);
	Flex music;
	QString error;
	if (music.setData(world_->media("SOUND/MUSIC.FLX"), "MUSIC.FLX", &error))
	{
		const QStringList names = Tunes::names(music.record(0));
		for (int n = 1; n < names.size(); n++)
			if (!names[n].isEmpty())
				tune->addItem(tr("%1, %2").arg(n).arg(names[n]), n);
	}
	form->addRow(tr("Seconds for each"), seconds);
	form->addRow(tr("Tune"), tune);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	if (d.exec() != QDialog::Accepted)
		return;
	QVector<QImage> pictures;
	for (const QString &p : from)
	{
		pictures << QImage(p);
		if (pictures.last().isNull())
			return emit refused(tr("%1: not a picture").arg(p));
	}
	const QByteArray film = Film::slides(world_->media(path()), pictures, seconds->value(), tune->currentData().toInt(), &error);
	if (film.isEmpty())
		emit refused(error);
	else
		emit changeAsked(path(), film, tr("Make the film %1").arg(files_->currentText()));
}

bool FilmView::showFilm(const QString &name)
{
	pause();
	problem_.clear();
	film_ = Film();
	const int row = files_->findText(name);
	if (name.isEmpty() || row < 0)
		problem_ = tr("This folder has no films (STATIC/*.SKF).");
	else
	{
		files_->setCurrentIndex(row);
		film_.load(world_->media("STATIC/" + name), &problem_);
	}
	const bool there = problem_.isEmpty();
	for (QPushButton *b : {skip_, replace_, slides_})
		b->setEnabled(row >= 0);
	list_->clear();
	for (const FilmMoment &m : film_.moments())
	{
		if (m.what == FilmMoment::Picture)
			continue;
		auto *item = new QTreeWidgetItem(list_, {clockText(m.ms), describe(m)});
		item->setToolTip(1, item->text(1));
		item->setData(0, Qt::UserRole, m.ms);
	}
	for (QWidget *w : {static_cast<QWidget *>(slider_), static_cast<QWidget *>(play_), static_cast<QWidget *>(back_),
		static_cast<QWidget *>(forward_), static_cast<QWidget *>(picture_)})
		w->setEnabled(there);
	filling_ = true;
	slider_->setRange(0, film_.length());
	slider_->setPageStep(5000);
	filling_ = false;
	if (there)
		show(0);
	else
	{
		ms_ = 0;
		screen_->set(QImage());
		caption_->setText(problem_);
		where_->clear();
		speech_->setEnabled(false);
	}
	return there;
}

QString FilmView::describe(const FilmMoment &m) const
{
	switch (m.what)
	{
	case FilmMoment::Picture: return tr("Picture %1").arg(m.frame + 1);
	case FilmMoment::Palette: return tr("New colours");
	case FilmMoment::FadeOut: return tr("Fades to black");
	case FilmMoment::FadeIn: return tr("Comes back from black");
	case FilmMoment::Flash: return tr("Fades to white");
	case FilmMoment::Unflash: return tr("Comes back from white");
	case FilmMoment::Music: return tr("Music %1").arg(m.value);
	case FilmMoment::StopMusic: return tr("The music stops");
	case FilmMoment::Sound: return tr("Sound %1").arg(m.value);
	case FilmMoment::StopSound: return tr("Sound %1 stops").arg(m.value);
	case FilmMoment::Say:
	{
		const QByteArray w = film_.words(m.value);
		return w.isEmpty() ? tr("Speech, without words for it") : tr("Speech: \u201c%1\u201d").arg(Language::fromCp437(w).simplified());
	}
	case FilmMoment::ClearText: return tr("The words go away");
	case FilmMoment::Speed: return tr("%1 pictures a second").arg(m.value / 2.0);
	case FilmMoment::Wait: return tr("Waits %1 seconds").arg(m.value / 1000.0, 0, 'f', 1);
	case FilmMoment::End: return tr("The end");
	}
	return QString();
}

int FilmView::speechAt(int ms) const
{
	int out = -1;
	for (const FilmMoment &m : film_.moments())
		if (m.ms <= ms && m.what == FilmMoment::Say && !film_.speech(m.value).isEmpty())
			out = m.value;
	return out;
}

void FilmView::show(int ms)
{
	ms_ = std::clamp(ms, 0, film_.length());
	screen_->set(film_.at(ms_));
	caption_->setText(Language::fromCp437(film_.caption(ms_)));
	int picture = 0, row = -1, n = -1;
	for (const FilmMoment &m : film_.moments())
	{
		if (m.ms > ms_)
			break;
		if (m.what == FilmMoment::Picture)
			picture = m.frame + 1;
		else
			row = ++n;
	}
	where_->setText(tr("%1 of %2, picture %3 of %4").arg(clockText(ms_), clockText(film_.length())).arg(picture).arg(film_.pictures()));
	filling_ = true;
	slider_->setValue(ms_);
	filling_ = false;
	if (row >= 0 && list_->topLevelItem(row) != list_->currentItem())
		list_->setCurrentItem(list_->topLevelItem(row));
	speech_->setEnabled(speechAt(ms_) >= 0);
}

void FilmView::seek(int ms)
{
	if (film_.moments().isEmpty())
		return;
	player_->stop();
	show(ms);
	from_ = ms_;
	clock_.restart();
}

void FilmView::play()
{
	if (film_.moments().isEmpty())
		return;
	if (ms_ >= film_.length())
		show(0);
	from_ = ms_;
	clock_.start();
	timer_.start();
	play_->setText(tr("&Pause"));
}

void FilmView::pause()
{
	timer_.stop();
	player_->stop();
	play_->setText(tr("&Play"));
}

void FilmView::tick()
{
	const int was = ms_, now = std::min(film_.length(), from_ + int(clock_.elapsed()));
	if (hear_->isChecked())
		for (const FilmMoment &m : film_.moments())
			if (m.what == FilmMoment::Say && m.ms > was && m.ms <= now)
				say(m.value);
	show(now);
	if (ms_ >= film_.length())
	{
		// What is being said goes on to its end.
		timer_.stop();
		play_->setText(tr("&Play"));
	}
}

void FilmView::say(int record)
{
	int rate = 0;
	QString error;
	const QByteArray samples = film_.speech(record, &rate);
	if (!samples.isEmpty() && !player_->play(Voices::writeWav(samples, rate), &error))
	{
		hear_->setChecked(false);	// told once
		problem_ = error;
		emit refused(error);
	}
}

void FilmView::step(int by)
{
	pause();
	const auto &all = film_.moments();
	if (by > 0)
	{
		for (const FilmMoment &m : all)
			if (m.what == FilmMoment::Picture && m.ms > ms_)
				return show(m.ms);
		return show(film_.length());
	}
	// The picture on the screen is the last not after now; the one before that.
	int last = 0, before = 0;
	for (const FilmMoment &m : all)
		if (m.what == FilmMoment::Picture && m.ms <= ms_)
		{
			before = last;
			last = m.ms;
		}
	show(before);
}

static bool write(const QString &path, const QByteArray &bytes, QString *error)
{
	QSaveFile f(path);
	if (f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() && f.commit())
		return true;
	*error = f.errorString();
	return false;
}

bool FilmView::savePicture(const QString &path, QString *error)
{
	if (film_.moments().isEmpty())
	{
		*error = problem_;
		return false;
	}
	if (film_.at(ms_).save(path, "PNG"))
		return true;
	*error = tr("%1: cannot be written").arg(path);
	return false;
}

bool FilmView::saveSpeech(const QString &path, QString *error)
{
	int rate = 0;
	const int record = speechAt(ms_);
	if (record < 0)
	{
		*error = tr("Nothing has been said yet.");
		return false;
	}
	const QByteArray samples = film_.speech(record, &rate);
	return write(path, Voices::writeWav(samples, rate), error);
}

void FilmView::hideEvent(QHideEvent *e)
{
	pause();
	QWidget::hideEvent(e);
}
