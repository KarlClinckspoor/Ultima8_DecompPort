// The link to a running game (docs/LIVE-VIEW.md): the editor listens on this computer's loopback
// address and starts u8port with the port's number (--link) and a token; the game connects and tells
// where the Avatar is and what it holds in memory, and does the few things the editor asks for.
#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QPair>
#include <QMap>

#include <functional>

#include "data/itemcache.h"
#include "data/livematch.h"
#include "data/stoppedscript.h"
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
	// Writes where it listens to u8edit.link in the port's home folder, now and whenever it changes, so that a
	// game that is on already can join (docs/LIVE-VIEW.md). Gone again when this is.
	void offer(const QString &home);
	~LiveLink() override;
	QString token() const { return token_; }

	bool connected() const { return socket_; }
	// The player is walking about: not in the introduction, a menu or a load.
	bool playing() const;
	const Where &where() const { return where_; }
	// The game's folders and whether it plays, records or replays, from its first message.
	QString home() const { return home_; }
	QString mode() const { return mode_; }
	QString dataDir() const { return dataDir_; }
	// The player started this game and joined it to the editor: it is not the editor's to end.
	bool joined() const { return joined_; }

	// The items and flags in the game's memory, sent while wanted.
	void wantState(bool on);
	// The characters on the game's map, as they are now: where, and which picture. More often than items().
	const QVector<MapItem> &people() const { return people_; }
	// The scripts that run: the class, how far its code is, the item it is for, and the game's number for it.
	struct Script
	{
		int classId, offset, item, pid;
	};
	const QVector<Script> &scripts() const { return scripts_; }
	// What is said now: the item that says it, and the text.
	const QVector<QPair<int, QString>> &speech() const { return speech_; }
	const ItemCacheFile &items() const { return items_; }
	const QByteArray &flags() const { return flags_; }
	// Which of its items those of the edited map are, and what is not as that has it. Follows the items
	// for as long as it is asked at each stateChanged; empty when the game is on another map.
	const LiveMatch &match(const World &world, int map);
	// The items are of another world from now on.
	void forgetMatch() { match_.clear(); }

	// ---- Changing the running game's items (docs/LIVE-VIEW.md): done is told the slot, or why not ----
	using Done = std::function<void(int slot, const QString &why)>;
	void moveItem(int slot, int shape, int x, int y, int z, Done done);
	void putInto(int slot, int shape, int holder, int holderShape, Done done);
	// A new one with the fields of item, on the map; or in holder, when it is one (shape and slot).
	void makeItem(const MapItem &item, int holder, int holderShape, Done done);
	void removeItem(int slot, int shape, Done done);
	int waiting() const { return int(changes_.size()); }

	// ---- Stopping the scripts (docs/LIVE-VIEW.md) ----
	// The script the game is stopped in, or null while it plays.
	const StoppedScript *stopped() const { return stopped_.frames.isEmpty() ? nullptr : &stopped_; }
	// Where to stop or write values down, by a number of the editor's own: the lines that make each, without that number
	// ("point at 82 10", "when local -2 2 == 3"). Kept for the games started later.
	using Points = QMap<int, QList<QByteArray>>;
	void setPoints(const Points &points);
	// Another value, in the stopped script or the game: refused says why when it cannot be.
	void setValue(int bp, const DebugPlace &place, const QByteArray &value);
	// The instructions run before the stop, the last one last: it is the one about to run.
	struct Ran
	{
		int classId, offset, pid, bp;
	};
	const QVector<Ran> &ran() const { return ran_; }
	void pauseScripts() { send("pause"); }
	void resumeScripts() { send("continue"); }
	// Goes on until the stopped script is out of the code from one offset to another: "into" or in what it calls, "over" not;
	// "out": back in what called it.
	void stepScript(const char *how, int from, int to);

	// Puts the Avatar there, as soon as the player has control.
	void goTo(int map, int x, int y, int z);
	bool going() const { return going_; }
	void quitGame();

signals:
	void started();
	// A game the player started is here, its folders known.
	void joinedIn();
	// The player asked in the game for the mods that come with it.
	void modsAsked();
	void moved();
	void stateChanged();
	void peopleMoved();
	void scriptsChanged();
	// Stopped in a script, or going on.
	void stoppedChanged();
	// A point wrote its values down, as the game tells them.
	void logged(int point, const LiveLink::Script &where, const QStringList &values);
	// The call whose variable was watched has ended.
	void pointEnded(int point);
	// The game would not do as it was told: why.
	void refused(const QString &why);
	// The Avatar was put where goTo said.
	void arrived();
	void ended();

private:
	void accept();
	void read(QTcpSocket *s);
	void frame(char kind, const QByteArray &data);
	void send(const QByteArray &line);
	void change(const QString &what, Done done);
	void refuseAll();
	void ask();

	QTcpServer *server_;
	QTcpSocket *socket_ = nullptr;	// the game's, once it gave the token
	QString token_, home_, mode_, dataDir_, offered_;
	bool joined_ = false;
	void writeOffer();
	Where where_, target_;
	bool going_ = false, wantState_ = true;
	QElapsedTimer asked_, heard_;
	ItemCacheFile items_;
	LiveMatch match_;
	QVector<MapItem> people_;
	QVector<Script> scripts_;
	StoppedScript stopped_;
	Points points_;
	QVector<Ran> ran_;
	void sendPoint(int id);
	QVector<QPair<int, QString>> speech_;
	QByteArray npcFrames_;
	bool matchStale_ = true;
	QHash<int, Done> changes_;		// changes not answered yet, by number
	int lastChange_ = 0;
	QByteArray flags_;
};
