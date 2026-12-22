#include "data/recovery.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

#include "data/gamefiles.h"

QString Recovery::folder_;

static const char manifestName[] = "work.json";

void Recovery::setFolder(const QString &path)
{
	folder_ = path;
}

static QString manifest(const QString &place)
{
	return QDir(place).filePath(QString::fromLatin1(manifestName));
}

void Recovery::open(const QString &dataDir, const QString &save, bool *inUse, bool later)
{
	close();
	if (inUse)
		*inUse = false;
	const QString root = folder_.isEmpty()
		? QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)).filePath(QStringLiteral("recovery")) : folder_;
	if (!QDir().mkpath(root))
		return;
	const auto whole = [](const QString &path) {
		const QString real = QFileInfo(path).canonicalFilePath();
		return real.isEmpty() ? path : real;
	};
	const QString key = QString::fromLatin1(QCryptographicHash::hash((whole(dataDir) + '\n' + whole(save)).toUtf8(),
		QCryptographicHash::Sha1).toHex().left(16));
	// Several editors on one game have a place each. One with work left in it is taken before an empty one.
	std::unique_ptr<QLockFile> empty;
	QString emptyPlace;
	for (int n = 1; n < 10; n++)
	{
		const QString place = QDir(root).filePath(n == 1 ? key : QStringLiteral("%1-%2").arg(key).arg(n));
		auto lock = std::make_unique<QLockFile>(place + QStringLiteral(".lock"));
		lock->setStaleLockTime(0);	// only an editor that is gone leaves a stale one
		if (!lock->tryLock(0))
		{
			if (inUse && lock->error() == QLockFile::LockFailedError)
				*inUse = true;
			continue;
		}
		// Ended between putting the old away and the new in its place (write).
		if (!QFile::exists(manifest(place)) && QFile::exists(manifest(place + QStringLiteral(".new"))))
		{
			QDir(place).removeRecursively();
			QDir().rename(place + QStringLiteral(".new"), place);
		}
		const bool work = QFile::exists(manifest(place));
		if (work && !later)
		{
			place_ = place;
			lock_ = std::move(lock);
			return;
		}
		if (!work && !empty)
		{
			empty = std::move(lock);
			emptyPlace = place;
		}
	}
	place_ = emptyPlace;
	lock_ = std::move(empty);
}

bool Recovery::has() const
{
	return !place_.isEmpty() && QFile::exists(manifest(place_));
}

bool Recovery::read(Kept *out, QString *error) const
{
	auto bad = [&](const QString &why) {
		if (error)
			*error = why;
		return false;
	};
	QFile f(manifest(place_));
	if (!f.open(QIODevice::ReadOnly))
		return bad(f.errorString());
	const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
	if (o["version"].toInt() != 1)
		return bad(QStringLiteral("it was written by another version of the editor"));
	out->when = QDateTime::fromString(o["when"].toString(), Qt::ISODate);
	out->typedClass = o["typedClass"].toInt(-1);
	out->typed = o["typed"].toString();
	for (const QJsonValue &v : o["files"].toArray())
	{
		const QJsonObject e = v.toObject();
		QFile file(QDir(place_).filePath(e["kept"].toString()));
		if (!file.open(QIODevice::ReadOnly))
			return bad(file.errorString());
		const QByteArray bytes = file.readAll();
		if (GameFiles::hash(bytes).toHex() != e["hash"].toString().toLatin1())
			return bad(QStringLiteral("%1 is damaged").arg(QFileInfo(e["path"].toString()).fileName()));
		out->work.files.insert(e["path"].toString(), bytes);
	}
	const QJsonObject from = o["madeFrom"].toObject();
	for (auto h = from.begin(); h != from.end(); ++h)
		out->work.madeFrom.insert(h.key(), QByteArray::fromHex(h.value().toString().toLatin1()));
	return true;
}

bool Recovery::write(const World &world, int typedClass, const QString &typed, QString *error)
{
	if (place_.isEmpty())
		return true;
	World::Prepared p;
	if (!world.prepare(&p, false, error))
		return false;
	const QString fresh = place_ + QStringLiteral(".new");
	QDir(fresh).removeRecursively();
	auto put = [&](const QString &name, const QByteArray &bytes) {
		QFile f(QDir(fresh).filePath(name));
		if (f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size() && f.flush())
			return true;
		if (error)
			*error = f.errorString();
		return false;
	};
	if (!QDir().mkpath(fresh))
	{
		if (error)
			*error = QStringLiteral("Cannot make %1").arg(fresh);
		return false;
	}
	QJsonArray files;
	QJsonObject from;
	auto madeFrom = [&](const QString &path) { from.insert(path, QString::fromLatin1(world.onDisk().value(path).toHex())); };
	for (const World::Prepared::File &f : p.files)
	{
		const QString kept = QStringLiteral("%1-%2").arg(files.size()).arg(QFileInfo(f.path).fileName());
		if (!put(kept, f.bytes))
			return false;
		files.append(QJsonObject{{"path", f.path}, {"kept", kept}, {"hash", QString::fromLatin1(GameFiles::hash(f.bytes).toHex())}});
		madeFrom(f.path);
	}
	for (const QString &path : p.from)
		madeFrom(path);
	// Last, and only then in the place of the old: a manifest means the files are whole.
	QJsonObject o{{"version", 1}, {"when", QDateTime::currentDateTime().toString(Qt::ISODate)},
		{"game", world.dataDir()}, {"save", world.saveSource()}, {"files", files}, {"madeFrom", from}};
	if (typedClass >= 0)
	{
		o.insert("typedClass", typedClass);
		o.insert("typed", typed);
	}
	if (!put(QString::fromLatin1(manifestName), QJsonDocument(o).toJson()))
		return false;
	QDir(place_).removeRecursively();
	if (QDir().rename(fresh, place_))
		return true;
	if (error)
		*error = QStringLiteral("Cannot make %1").arg(place_);
	return false;
}

void Recovery::clear()
{
	if (place_.isEmpty())
		return;
	QDir(place_ + QStringLiteral(".new")).removeRecursively();
	QDir(place_).removeRecursively();
}

void Recovery::close()
{
	lock_.reset();
	place_.clear();
}
