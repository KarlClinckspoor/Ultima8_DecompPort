// Work not saved yet, kept as it is made, for when the editor ends without saving (a crash, a power
// cut). It is what World::prepare would write, in a folder of the editor's own: the game's files are not
// touched. Each open game (its folder and saved game) has a folder there, and a lock tells whether an
// editor still running is using it.
#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QLockFile>
#include <QString>
#include <QStringList>

#include <memory>

#include "data/world.h"

class Recovery
{
public:
	~Recovery() { close(); }

	// Where the folders are: the editor's data folder, unless a test says otherwise.
	static void setFolder(const QString &path);

	struct Kept
	{
		World::Recovered work;
		QDateTime when;
		int typedClass = -1;	// text typed in the Source page and not applied: of this class
		QString typed;
	};

	// Takes the place for a game. inUse: another editor has the same game open. later: not the place
	// that holds work to recover, which is left for another time.
	void open(const QString &dataDir, const QString &save, bool *inUse, bool later = false);
	// Whether an editor that ended left work here.
	bool has() const;
	// False with error when what is there is damaged.
	bool read(Kept *out, QString *error) const;
	// Puts this in place of what was kept.
	bool write(const World &world, int typedClass, const QString &typed, QString *error);
	// Forgets what was kept: it was saved, or is not wanted.
	void clear();
	// Leaves what was kept, and the place free for another editor.
	void close();

private:
	static QString folder_;
	QString place_;		// this game's folder; empty: none
	std::unique_ptr<QLockFile> lock_;
};
