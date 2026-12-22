// The names the user gives to maps, shapes and global flags, and the notes on flags. The game has no
// place for them: they are kept in u8edit-names.json in the game's folder, so they go with it.
#pragma once

#include <QByteArray>
#include <QMap>
#include <QPair>
#include <QString>

struct GameNames
{
	struct Flag
	{
		QString name, notes;
		bool operator==(const Flag &o) const { return name == o.name && notes == o.notes; }
	};
	QMap<int, QString> maps, shapes;
	QMap<QPair<int, int>, Flag> flags;	// by bit and width

	bool operator==(const GameNames &o) const { return maps == o.maps && shapes == o.shapes && flags == o.flags; }
	bool operator!=(const GameNames &o) const { return !(*this == o); }
	bool empty() const { return maps.isEmpty() && shapes.isEmpty() && flags.isEmpty(); }

	// An empty name takes it away.
	void setMap(int map, const QString &name) { set(maps, map, name); }
	void setShape(int shape, const QString &name) { set(shapes, shape, name); }
	void setFlag(int bit, int width, const Flag &flag);

	QByteArray toJson() const;
	// False with why when the bytes are no such file.
	bool fromJson(const QByteArray &bytes, QString *error);

private:
	static void set(QMap<int, QString> &names, int number, const QString &name);
};
