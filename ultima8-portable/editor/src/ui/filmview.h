// The Films tab: the game's opening and ending, played, stopped and looked through.
#pragma once

#include <QElapsedTimer>
#include <QTimer>
#include <QWidget>

#include "data/film.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSlider;
class QTreeWidget;
class FilmScreen;
class Player;

class FilmView : public QWidget
{
	Q_OBJECT

public:
	explicit FilmView(QWidget *parent = nullptr);
	// The films of a game's folder.
	void setGame(const QString &dataDir);
	// The files there are: "EINTRO.SKF".
	QStringList films() const;
	bool showFilm(const QString &name);
	const Film &film() const { return film_; }
	int time() const { return ms_; }
	void seek(int ms);
	void play();
	void pause();
	bool playing() const { return timer_.isActive(); }
	// To the next picture, or the one before.
	void step(int by);
	bool savePicture(const QString &path, QString *error);
	// The recording that is playing at this time, or the last before it.
	bool saveSpeech(const QString &path, QString *error);
	QString problem() const { return problem_; }

signals:
	void refused(const QString &why);

protected:
	void hideEvent(QHideEvent *e) override;

private:
	void tick();
	void show(int ms);
	void say(int record);
	int speechAt(int ms) const;
	QString describe(const FilmMoment &m) const;

	QString dir_;
	Film film_;
	int ms_ = 0;
	int from_ = 0;		// where playing began
	bool filling_ = false;
	QString problem_;
	QTimer timer_;
	QElapsedTimer clock_;
	Player *player_;
	QComboBox *files_;
	FilmScreen *screen_;
	QLabel *caption_, *where_;
	QSlider *slider_;
	QPushButton *play_, *back_, *forward_, *picture_, *speech_;
	QCheckBox *hear_;
	QTreeWidget *list_;
};
