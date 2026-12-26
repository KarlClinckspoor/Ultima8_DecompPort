#include "data/workcopy.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QStorageInfo>

bool WorkCopy::make(const QString &from, const QString &to, const std::function<bool(qint64, qint64)> &progress, QString *error)
{
	auto fail = [&](const QString &why) {
		if (error)
			*error = why;
		return false;
	};
	const QDir source(from), target(to);
	if (!source.exists())
		return fail(QObject::tr("%1 is not there").arg(from));
	const QString inside = source.relativeFilePath(QFileInfo(to).absoluteFilePath());
	if (!inside.startsWith(QLatin1String("..")) && !QDir::isAbsolutePath(inside))
		return fail(QObject::tr("The copy cannot be inside the game's own folder."));
	const bool was = target.exists();
	if (was && !target.isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot))
		return fail(QObject::tr("%1 has files in it already. Choose a new or empty folder.").arg(to));

	QStringList dirs, files;
	qint64 total = 0, done = 0;
	for (QDirIterator it(from, QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories); it.hasNext();)
	{
		it.next();
		const QString name = source.relativeFilePath(it.filePath());
		if (it.fileInfo().isDir())
			dirs << name;
		else if (it.fileInfo().isFile())
		{
			files << name;
			total += it.fileInfo().size();
		}
	}
	const QStorageInfo disk(QFileInfo(to).absolutePath());
	if (disk.isValid() && disk.bytesAvailable() < total)
		return fail(QObject::tr("The copy needs %1 MB, and the disk has %2 MB free.").arg(total >> 20).arg(disk.bytesAvailable() >> 20));

	QStringList madeFiles, madeDirs;
	auto undo = [&](const QString &why) {
		for (const QString &f : madeFiles)
			QFile::remove(f);
		for (auto d = madeDirs.crbegin(); d != madeDirs.crend(); ++d)
			QDir().rmdir(*d);
		if (!was)
			QDir().rmdir(to);
		return fail(why);
	};
	if (!QDir().mkpath(to))
		return fail(QObject::tr("%1 cannot be made").arg(to));
	for (const QString &d : dirs)
	{
		if (!target.mkpath(d))
			return undo(QObject::tr("%1 cannot be made").arg(target.filePath(d)));
		madeDirs << target.filePath(d);
	}
	for (const QString &f : files)
	{
		if (progress && !progress(done, total))
			return undo(QObject::tr("Stopped: nothing was copied."));
		const QString path = target.filePath(f);
		QFile in(source.filePath(f));
		if (!in.copy(path))
			return undo(QObject::tr("%1: %2").arg(f, in.errorString()));
		madeFiles << path;
		// From a CD the files are read-only, and the copy is for changing.
		QFile::setPermissions(path, QFile::permissions(path) | QFileDevice::WriteOwner);
		done += QFileInfo(path).size();
	}
	if (progress)
		progress(total, total);
	return true;
}

QString WorkCopy::suggestion(const QString &from)
{
	const QFileInfo folder(QDir(from).absolutePath());
	const QDir beside = folder.absoluteDir();
	QString name = folder.fileName() + QStringLiteral("-edit");
	for (int n = 2; beside.exists(name); n++)
		name = folder.fileName() + QStringLiteral("-edit%1").arg(n);
	return beside.filePath(name);
}
