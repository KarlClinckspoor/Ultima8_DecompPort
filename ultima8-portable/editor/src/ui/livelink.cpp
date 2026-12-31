#include "ui/livelink.h"

#include "data/language.h"

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUuid>
#include <utility>
#include <QtEndian>

enum { HeadBytes = 5, MaxFrame = 1 << 22 };

LiveLink::LiveLink(QObject *parent)
	: QObject(parent), server_(new QTcpServer(this))
{
	connect(server_, &QTcpServer::newConnection, this, &LiveLink::accept);
}

int LiveLink::port() const
{
	return server_->serverPort();
}

bool LiveLink::listen()
{
	if (QTcpSocket *s = socket_)
	{
		socket_ = nullptr;
		s->disconnect(this);
		connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
		s->disconnectFromHost();
		stopped_ = StoppedScript();
		refuseAll();
		emit ended();
	}
	going_ = false;
	items_ = ItemCacheFile();
	flags_.clear();
	match_.clear();
	people_.clear();
	scripts_.clear();
	speech_.clear();
	npcFrames_.clear();
	where_ = Where();
	home_.clear();
	mode_.clear();
	dataDir_.clear();
	joined_ = false;
	token_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
	const bool ok = server_->isListening() || server_->listen(QHostAddress::LocalHost);
	writeOffer();
	return ok;
}

void LiveLink::offer(const QString &home)
{
	offered_ = QDir(home).filePath(QStringLiteral("u8edit.link"));
	if (server_->isListening() || listen())
		writeOffer();
}

// For this user alone to read: who has the token can lead the editor on. QSaveFile makes it so.
void LiveLink::writeOffer()
{
	if (offered_.isEmpty() || !server_->isListening() || !QDir().mkpath(QFileInfo(offered_).path()))
		return;
	QSaveFile f(offered_);
	if (!f.open(QIODevice::WriteOnly))
		return;
	f.setPermissions(QFile::ReadOwner | QFile::WriteOwner);
	f.write(QStringLiteral("%1 %2\n").arg(port()).arg(token_).toLatin1());
	f.commit();
}

LiveLink::~LiveLink()
{
	// Another editor may have written its own since.
	QFile f(offered_);
	if (!offered_.isEmpty() && f.open(QIODevice::ReadOnly) && f.readAll().contains(token_.toLatin1()))
	{
		f.close();
		f.remove();
	}
}

void LiveLink::accept()
{
	while (QTcpSocket *s = server_->nextPendingConnection())
	{
		connect(s, &QTcpSocket::readyRead, this, [this, s] { read(s); });
		connect(s, &QTcpSocket::disconnected, this, [this, s] {
			s->deleteLater();
			if (s != socket_)
				return;
			socket_ = nullptr;
			going_ = false;
			items_ = ItemCacheFile();
			flags_.clear();
			people_.clear();
			scripts_.clear();
			stopped_ = StoppedScript();
			speech_.clear();
			match_.clear();
			refuseAll();
			emit ended();
		});
		read(s);
	}
}

void LiveLink::read(QTcpSocket *s)
{
	while (s->bytesAvailable() >= HeadBytes)
	{
		const QByteArray head = s->peek(HeadBytes);
		const quint32 n = qFromLittleEndian<quint32>(head.constData());
		if (n > MaxFrame || (s != socket_ && (socket_ || head[4] != 'T')))
			return s->abort();	// not the game this editor started
		if (s->bytesAvailable() < qint64(n) + HeadBytes)
			return;
		s->read(HeadBytes);
		const QByteArray data = s->read(n);
		if (s == socket_)
			frame(head[4], data);
		else if (data != token_.toUtf8())
			return s->abort();
		else
		{
			socket_ = s;
			joined_ = false;
			send(wantState_ ? "state 1" : "state 0");
			for (auto p = points_.cbegin(); p != points_.cend(); ++p)
				sendPoint(p.key());
			emit started();
		}
		// What a signal led to may have let go of the game.
		if (s != socket_)
			return;
	}
}

void LiveLink::frame(char kind, const QByteArray &data)
{
	if (kind == 'H')
	{
		for (const QByteArray &line : data.split('\n'))
			if (line.startsWith("home "))
				home_ = QString::fromLocal8Bit(line.mid(5));
			else if (line.startsWith("mode "))
				mode_ = QString::fromLatin1(line.mid(5));
			else if (line.startsWith("data "))
				dataDir_ = QString::fromLocal8Bit(line.mid(5));
			else if (line == "joined 1")
				joined_ = true;
		if (joined_)
			emit joinedIn();
	}
	else if (kind == 'M')
		emit modsAsked();
	else if (kind == 'W')
	{
		const QList<QByteArray> v = data.split(' ');
		if (v.size() < 9)
			return;
		const Where now = {v[0].toInt(), v[1].toInt(), v[2].toInt(), v[3].toInt(), v[4].toInt(), v[5].toInt(), v[6].toInt(),
			v[7].toInt(), v[8].toInt() != 0, v.value(9).toInt() != 0};
		// 0, 0, 0 is nowhere: taken off the map, by a death or between two maps. The last place stands.
		if (now.x || now.y || now.z)
			where_ = now;
		else
		{
			where_.seconds = now.seconds;
			where_.free = now.free;
			where_.dead = now.dead;
		}
		heard_.start();
		ask();
		emit moved();
	}
	else if (kind == 'N')
	{
		people_.clear();
		npcFrames_ = QByteArray(ItemCacheFile::Npcs * 2, char(0xff));
		for (int at = 0; at + 14 <= data.size(); at += 14)
		{
			quint16 v[7];
			for (int k = 0; k < 7; k++)
				v[k] = qFromLittleEndian<quint16>(data.constData() + at + k * 2);
			if (v[0] >= ItemCacheFile::Npcs)
				continue;
			MapItem it;
			it.source = MapItem::Npc;
			it.record = it.slot = v[0];
			it.x = v[1];
			it.y = v[2];
			it.z = uint8_t(v[3]);
			it.shape = v[4];
			it.frame = v[5];
			it.flags = v[6];
			people_ << it;
			qToLittleEndian(v[5], npcFrames_.data() + v[0] * 2);
		}
		emit peopleMoved();
	}
	else if (kind == 'U')
	{
		scripts_.clear();
		for (const QByteArray &line : data.split('\n'))
			if (const QList<QByteArray> v = line.split(' '); v.size() >= 3)
				scripts_ << Script{v[0].toInt(), v[1].toInt(), v[2].toInt(), v.value(3).toInt()};
		emit scriptsChanged();
	}
	else if (kind == 'D')
	{
		StoppedScript now;
		now.read(data);		// "running": nothing
		if (now.why == QLatin1String("set") && stopped())	// where it was, with another value: why it stopped stands
		{
			now.why = stopped_.why;
			now.point = stopped_.point;
			now.old = stopped_.old;
			now.now = stopped_.now;
			now.byEngine = stopped_.byEngine;
			now.by = stopped_.by;
		}
		stopped_ = now;
		emit stoppedChanged();
	}
	else if (kind == 'R')
	{
		ran_.clear();
		for (int at = 0; at + 8 <= data.size(); at += 8)
		{
			quint16 v[4];
			for (int k = 0; k < 4; k++)
				v[k] = qFromLittleEndian<quint16>(data.constData() + at + k * 2);
			ran_ << Ran{v[0], v[1], v[2], v[3]};
		}
	}
	else if (kind == 'L')
	{
		const QList<QByteArray> parts = data.split('\0'), v = parts[0].split(' ');
		if (v.size() != 5)
			return;
		QStringList values;
		for (int k = 1; k < parts.size(); k++)
			values << Language::fromCp437(parts[k]);
		emit logged(v[0].toInt(), Script{v[3].toInt(), v[4].toInt(), v[2].toInt(), v[1].toInt()}, values);
	}
	else if (kind == 'E')
		emit pointEnded(data.mid(6).toInt());
	else if (kind == 'A' && data.startsWith("refused ") && data.contains(": "))
		emit refused(QString::fromLatin1(data.mid(data.lastIndexOf(": ") + 2)));
	else if (kind == 'K')
	{
		speech_.clear();
		for (const QByteArray &one : data.split('\0'))
			if (const int space = int(one.indexOf(' ')); space > 0)
				speech_ << qMakePair(one.left(space).toInt(), Language::fromCp437(one.mid(space + 1)));
		emit scriptsChanged();
	}
	else if (kind == 'S')
	{
		if (!items_.setMemory(data.left(ItemCacheFile::memorySize())))
			return;
		items_.setNpcFrames(npcFrames_);
		flags_ = data.mid(ItemCacheFile::memorySize());
		matchStale_ = true;
		emit stateChanged();
	}
	else if (kind == 'A' && data.startsWith("item "))
	{
		const QString text = QString::fromLatin1(data);
		const int number = text.section(QLatin1Char(' '), 1, 1).toInt();
		if (const Done done = changes_.take(number))
			text.section(QLatin1Char(' '), 2, 2) == QLatin1String("done") ? done(text.section(QLatin1Char(' '), 3, 3).toInt(), QString())
				: done(0, text.section(QLatin1Char(' '), 3));
	}
	else if (kind == 'A' && data == "done goto" && going_)
	{
		going_ = false;
		where_.map = target_.map;
		where_.x = target_.x;
		where_.y = target_.y;
		where_.z = target_.z;
		emit arrived();
	}
}

bool LiveLink::playing() const
{
	return socket_ && heard_.isValid() && where_.map > 0 && heard_.elapsed() < 1500;
}

void LiveLink::send(const QByteArray &line)
{
	if (socket_)
		socket_->write(line + '\n');
}

void LiveLink::sendPoint(int id)
{
	for (const QByteArray &line : points_.value(id))
	{
		const int space = int(line.indexOf(' '));
		send((space < 0 ? line + ' ' : line.left(space + 1)) + QByteArray::number(id) + (space < 0 ? QByteArray() : line.mid(space)));
	}
}

void LiveLink::setPoints(const Points &points)
{
	const Points before = points_;
	points_ = points;
	for (auto p = before.cbegin(); p != before.cend(); ++p)
		if (points.value(p.key()) != *p)
			send("unpoint " + QByteArray::number(p.key()));
	for (auto p = points.cbegin(); p != points.cend(); ++p)
		if (before.value(p.key()) != *p)
			sendPoint(p.key());
}

void LiveLink::setValue(int bp, const DebugPlace &place, const QByteArray &value)
{
	send("set " + QByteArray::number(bp) + ' ' + place.line() + ' ' + value);
}

void LiveLink::stepScript(const char *how, int from, int to)
{
	send(QStringLiteral("step %1 %2 %3").arg(QLatin1String(how)).arg(from).arg(to).toLatin1());
}

void LiveLink::wantState(bool on)
{
	wantState_ = on;
	send(on ? "state 1" : "state 0");
	if (!on)
	{
		items_ = ItemCacheFile();
		flags_.clear();
		emit stateChanged();
	}
}

void LiveLink::goTo(int map, int x, int y, int z)
{
	target_ = Where();
	target_.map = map;
	target_.x = x;
	target_.y = y;
	target_.z = z;
	going_ = true;
	asked_.invalidate();
	ask();
}

// The game may still refuse (it is paused, say), so it is asked again after a while.
void LiveLink::ask()
{
	if (!going_ || !playing() || !where_.free || (asked_.isValid() && asked_.elapsed() < 1000))
		return;
	asked_.start();
	send(QStringLiteral("goto %1 %2 %3 %4").arg(target_.map).arg(target_.x).arg(target_.y).arg(target_.z).toLatin1());
}

void LiveLink::quitGame()
{
	if (joined_)
		return;
	send("quit");
	if (socket_)
		socket_->flush();
}

const LiveMatch &LiveLink::match(const World &world, int map)
{
	if (!items_.valid() || items_.mapIn() != map || !world.mapNumbers().contains(map))
		match_.clear();
	else if (matchStale_ || match_.map() != map)
		match_.update(world, map, items_);
	matchStale_ = false;
	return match_;
}

void LiveLink::change(const QString &what, Done done)
{
	if (!socket_)
		return done(0, tr("no game is running"));
	changes_.insert(++lastChange_, std::move(done));
	send(QStringLiteral("item %1 %2").arg(lastChange_).arg(what).toLatin1());
}

void LiveLink::refuseAll()
{
	const QHash<int, Done> all = std::exchange(changes_, {});
	for (const Done &done : all)
		done(0, tr("the game ended"));
}

void LiveLink::moveItem(int slot, int shape, int x, int y, int z, Done done)
{
	change(QStringLiteral("move %1 %2 %3 %4 %5").arg(slot).arg(shape).arg(x).arg(y).arg(z), std::move(done));
}

void LiveLink::putInto(int slot, int shape, int holder, int holderShape, Done done)
{
	change(QStringLiteral("into %1 %2 %3 %4").arg(slot).arg(shape).arg(holder).arg(holderShape), std::move(done));
}

void LiveLink::makeItem(const MapItem &i, int holder, int holderShape, Done done)
{
	const QString fields = QStringLiteral("%1 %2 %3 %4 %5 %6").arg(i.shape).arg(i.frame).arg(i.flags).arg(i.quality).arg(i.npcNum).arg(i.mapNum);
	change(holder > 0 ? QStringLiteral("makein %1 %2 %3").arg(fields).arg(holder).arg(holderShape)
		: QStringLiteral("make %1 %2 %3 %4").arg(fields).arg(i.x).arg(i.y).arg(i.z), std::move(done));
}

void LiveLink::removeItem(int slot, int shape, Done done)
{
	change(QStringLiteral("remove %1 %2").arg(slot).arg(shape), std::move(done));
}
