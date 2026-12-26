// The Tunes and Effects tabs: what MUSIC.FLX and SOUND.FLX hold, to hear, save and replace.
#pragma once

#include <QWidget>

class Player;
class QLabel;
class QPushButton;
class QTreeWidget;
class World;

class SoundsView : public QWidget
{
	Q_OBJECT

public:
	enum Kind { Tunes_, Effects_ };
	explicit SoundsView(Kind kind, QWidget *parent = nullptr);
	void setWorld(const World *world);
	void reload(const QString &path);	// World::media changed
	QString path() const;
	int count() const;
	bool select(int number);
	int selected() const;
	// The selected one as a MIDI or a WAV file, and the game's file with another in its place; empty, with error.
	QByteArray exported(QString *error) const;
	QByteArray with(const QByteArray &file, QString *note, QString *error) const;

signals:
	void changeAsked(const QString &path, const QByteArray &file, const QString &what);
	void refused(const QString &why);
	void told(const QString &what);

protected:
	void hideEvent(QHideEvent *e) override;

private:
	void fill();
	void play();
	void save();
	void replace();

	Kind kind_;
	const World *world_ = nullptr;
	Player *player_;
	QTreeWidget *list_;
	QLabel *about_;
	QPushButton *play_, *stop_, *save_, *replace_;
};
