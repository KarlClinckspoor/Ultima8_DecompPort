#include "ui/livelink.h"

#include <QHash>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUuid>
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
		emit ended();
	}
	going_ = false;
	items_ = ItemCacheFile();
	flags_.clear();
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
	else if (kind == 'S')
	{
		if (!items_.setMemory(data.left(ItemCacheFile::memorySize())))
			return;
		flags_ = data.mid(ItemCacheFile::memorySize());
		emit stateChanged();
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

QVector<MapItem> LiveLink::changed(const World &world, int map) const
{
	QVector<MapItem> out;
	if (!items_.valid() || items_.mapIn() != map || !world.mapNumbers().contains(map))
		return out;
	auto key = [](const MapItem &i) { return quint64(i.shape) << 40 | quint64(i.z) << 32 | quint64(i.x) << 16 | i.y; };
	QHash<quint64, int> here;
	for (const MapItem &i : world.map(map).items)
		if (i.onMap())
			here[key(i)]++;
	for (int rx = 0; rx < ItemCacheFile::Regions; rx++)
		for (int ry = 0; ry < ItemCacheFile::Regions; ry++)
			for (int r : items_.chain(rx, ry))
			{
				MapItem i = items_.slot(r);
				if (r < ItemCacheFile::Npcs)
					i.source = MapItem::Npc;
				else if (auto it = here.find(key(i)); it != here.end() && *it > 0)
				{
					--*it;
					continue;
				}
				i.record = r;
				if (i.onMap())
					out << i;
			}
	return out;
}
