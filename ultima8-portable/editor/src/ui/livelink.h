// The link to a running game (docs/LIVE-VIEW.md): the editor listens on this computer's loopback
// address and starts u8port with the port's number (--link) and a token; the game connects and tells
// where the Avatar is and what it holds in memory, and does the few things the editor asks for.
#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QObject>

#include "data/itemcache.h"
#include "data/world.h"

class QTcpServer;
class QTcpSocket;

class LiveLink : public QObject
{
	Q_OBJECT

public:
	struct Where
	{
		int map = 0, x = 0, y = 0, z = 0;		// the Avatar
		int cx = 0, cy = 0, cz = 0;				// the camera
		int seconds = 0;						// played, by the game's clock
		bool free = false;						// the player has control
		bool dead = false;						// the Avatar is; the place is then where they fell
	};

	explicit LiveLink(QObject *parent = nullptr);

	// Gets ready for a new game, letting go of the one before; false when no port can be had.
	bool listen();
	int port() const;
	QString token() const { return token_; }

	bool connected() const { return socket_; }
	// The player is walking about: not in the introduction, a menu or a load.
	bool playing() const;
	const Where &where() const { return where_; }
	// The game's folders and whether it plays, records or replays, from its first message.
	QString home() const { return home_; }
	QString mode() const { return mode_; }

	// The items and flags in the game's memory, sent while wanted.
	void wantState(bool on);
	const ItemCacheFile &items() const { return items_; }
	const QByteArray &flags() const { return flags_; }
	// The items the game has on this map that the editor's map does not, as they are there: those
	// moved, made or changed since. NPCs always.
	QVector<MapItem> changed(const World &world, int map) const;

	// Puts the Avatar there, as soon as the player has control.
	void goTo(int map, int x, int y, int z);
	bool going() const { return going_; }
	void quitGame();

signals:
	void started();
	void moved();
	void stateChanged();
	// The Avatar was put where goTo said.
	void arrived();
	void ended();

private:
	void accept();
	void read(QTcpSocket *s);
	void frame(char kind, const QByteArray &data);
	void send(const QByteArray &line);
	void ask();

	QTcpServer *server_;
	QTcpSocket *socket_ = nullptr;	// the game's, once it gave the token
	QString token_, home_, mode_;
	Where where_, target_;
	bool going_ = false, wantState_ = true;
	QElapsedTimer asked_, heard_;
	ItemCacheFile items_;
	QByteArray flags_;
};
