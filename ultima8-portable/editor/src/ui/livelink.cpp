#include "ui/livelink.h"

#include "data/language.h"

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
	token_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
	return server_->isListening() || server_->listen(QHostAddress::LocalHost);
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
			send(wantState_ ? "state 1" : "state 0");
			for (const auto &b : std::as_const(breaks_))
				send(QStringLiteral("break %1 %2").arg(b.first).arg(b.second).toLatin1());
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
	}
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
		stopped_ = now;
		emit stoppedChanged();
	}
	else if (kind == 'A' && (data.startsWith("refused break") || data.startsWith("refused pause") || data.startsWith("refused step")))
		emit refused(QString::fromLatin1(data).section(QLatin1Char(' '), 2));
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

void LiveLink::setBreaks(const QSet<QPair<int, int>> &breaks)
{
	auto tell = [&](const char *what, const QSet<QPair<int, int>> &some) {
		for (const auto &b : some)
			send(QStringLiteral("%1 %2 %3").arg(QLatin1String(what)).arg(b.first).arg(b.second).toLatin1());
	};
	tell("unbreak", breaks_ - breaks);
	tell("break", breaks - breaks_);
	breaks_ = breaks;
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
