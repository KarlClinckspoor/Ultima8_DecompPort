// Reading the game's files. While a GameFiles is in use every file World::load reads goes through it:
// it keeps a hash of what the disk has, which tells later whether another program changed the file,
// and it can give other bytes in place of the disk's (work recovered after a crash, or the original of
// a changed file).
#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>

class GameFiles
{
public:
	// Bytes in place of a file's, by path; null bytes (QByteArray()) for a file taken as not there.
	using Instead = QHash<QString, QByteArray>;

	explicit GameFiles(const Instead &instead = Instead());
	~GameFiles();
	GameFiles(const GameFiles &) = delete;
	GameFiles &operator=(const GameFiles &) = delete;

	// The hash of each file asked for, as the disk has it: empty for one that is not there.
	const QHash<QString, QByteArray> &hashes() const { return hashes_; }

	// These also work with no GameFiles in use: then they just read.
	static bool read(const QString &path, QByteArray *out, QString *error);
	static bool exists(const QString &path);
	// A file as the disk has it now.
	static QByteArray hashOf(const QString &path);
	static QByteArray hash(const QByteArray &bytes);

private:
	static GameFiles *current_;	// the editor loads on one thread
	GameFiles *outer_;
	Instead instead_;
	QHash<QString, QByteArray> hashes_;
};
