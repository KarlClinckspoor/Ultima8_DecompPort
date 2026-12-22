#include "data/gamefiles.h"

#include <QCryptographicHash>
#include <QFile>

GameFiles *GameFiles::current_ = nullptr;

GameFiles::GameFiles(const Instead &instead) : outer_(current_), instead_(instead)
{
	current_ = this;
}

GameFiles::~GameFiles()
{
	current_ = outer_;
}

QByteArray GameFiles::hash(const QByteArray &bytes)
{
	return QCryptographicHash::hash(bytes, QCryptographicHash::Sha1);
}

QByteArray GameFiles::hashOf(const QString &path)
{
	QFile f(path);
	return f.open(QIODevice::ReadOnly) ? hash(f.readAll()) : QByteArray();
}

bool GameFiles::read(const QString &path, QByteArray *out, QString *error)
{
	if (current_)
	{
		const auto other = current_->instead_.constFind(path);
		if (other != current_->instead_.constEnd())
		{
			current_->hashes_.insert(path, hashOf(path));
			*out = *other;
			if (!other->isNull())
				return true;
			if (error)
				*error = QStringLiteral("Cannot open %1").arg(path);
			return false;
		}
	}
	QFile f(path);
	const bool ok = !path.isEmpty() && f.open(QIODevice::ReadOnly);
	*out = ok ? f.readAll() : QByteArray();
	if (current_ && !path.isEmpty())
		current_->hashes_.insert(path, ok ? hash(*out) : QByteArray());
	if (!ok && error)
		*error = QStringLiteral("Cannot open %1: %2").arg(path, f.errorString());
	return ok;
}

bool GameFiles::exists(const QString &path)
{
	if (current_)
	{
		const auto other = current_->instead_.constFind(path);
		if (other != current_->instead_.constEnd())
			return !other->isNull();
	}
	return QFile::exists(path);
}
