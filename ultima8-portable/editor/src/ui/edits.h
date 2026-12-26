// Every change goes through here as an undoable command, and the views hear about it.
#pragma once

#include <QMap>
#include <QObject>
#include <QUndoStack>

#include <functional>

#include "data/clip.h"
#include "data/importmap.h"
#include "data/world.h"

struct TableSnapshot
{
	QVector<WeaponStats> weapons;
	QVector<ArmourTable> armour;
	QVector<MonsterStats> monsters;
};

class Editor : public QObject
{
	Q_OBJECT

public:
	explicit Editor(QObject *parent = nullptr);
	void setWorld(World *world);
	World *world() const { return world_; }
	QUndoStack *undo() { return &undo_; }

	// Each returns false (and says why through refused) when the item cannot be changed.
	bool editItem(int map, int item, const MapItem &fields, const QString &what);
	bool moveItem(int map, int item, int dx, int dy, int dz);
	int addItem(int map, const MapItem &item, int parent, const QString &what);
	// Several new items on the map as one step to undo; returns their indices.
	QVector<int> addItems(int map, const QVector<MapItem> &items, const QString &what);
	// Puts the items a glob egg makes on the map as items of their own, and deletes the egg, as one
	// step to undo; returns the new items (empty, after saying why, when it cannot).
	QVector<int> breakApartGlob(int map, int egg);

	// Selected fixed items as globs: one glob egg a 512-unit region they are in, its glob a record
	// of GLOB.FLX holding them (one already holding the same is used again, else a free one).
	struct GlobPlan
	{
		struct Glob
		{
			QVector<int> items;		// the map's items it takes
			MapItem egg;
			QByteArray record;
			bool reused = false;		// a glob with the same items was there already
		};
		QVector<Glob> globs;
		int moved = 0;				// items moved by a unit onto the glob's 2-unit grid
		QMap<QString, int> left;		// items left as they are, by why
		QString error;				// why nothing can be done
	};
	GlobPlan planGlobs(int map, const QVector<int> &items) const;
	// Carries out a plan as one step to undo; returns the new glob eggs.
	QVector<int> makeGlobs(int map, const GlobPlan &plan);
	// One glob egg in each egg's 512-unit square, as one step to undo. Where a glob egg is already, it gets
	// the new one's glob and height and any other goes; or, without replace, the square stays as it is.
	// Returns how many squares changed.
	int paintGlobs(int map, const QVector<MapItem> &eggs, bool replace);
	// Changes what a glob puts down, at every egg that has it. The items are as for an egg at
	// 0, 0, 0 (World::globItems). Eggs and containers are refused: a glob keeps no quality or contents.
	bool editGlob(int glob, const QVector<MapItem> &items, const QString &what);
	// Gives a glob egg a copy of its glob; returns the copy's number, or -1.
	int copyGlobFor(int map, int egg);
	void notifyGlob(int glob) { emit globChanged(glob); }
	// Begins an empty map; false when the number is taken or no map's.
	bool startMap(int map, const QString &name);
	void notifyMaps() { emit mapsChanged(); }
	// The user's names; nothing when they are the same.
	void editNames(const GameNames &after, const QString &what);
	void nameMap(int map, const QString &name);
	void nameShape(int shape, const QString &name);
	void nameFlag(int bit, int width, const GameNames::Flag &flag);
	void setNames(const GameNames &names);	// for the commands
	bool deleteItem(int map, int item);
	// ---- A new adventure (data/adventure) ----
	// The game begins here; false after saying why.
	bool startHere(int map, int x, int y, int z);
	// A new character with a script of their own, that says their name; their index on the map, or -1 after saying why.
	int addCharacter(int map, int x, int y, int z, int shape, const QString &name);
	// Another one like a character, with the same looks, statistics and things on them, beside them; the script is
	// a new one that says the name. Their index, or -1 after saying why.
	int copyCharacter(int map, int item, int dx, int dy, const QString &name);
	// Takes a character away with all they carry, and their script when it is no more than addCharacter made.
	bool removeCharacter(int map, int item);
	// Takes everything off every map, and every character, but the Avatar and the egg the game begins with, and
	// makes it begin where the Avatar stands. One step to undo.
	bool emptyWorld();
	int duplicateItem(int map, int item, int dx, int dy);
	// A new item of a shape in a container or on a character, as the game would put it: worn when
	// the character has nothing in its place, else in the backpack when there is one. Returns it, or
	// -1 after saying why.
	int putInside(int map, int holder, int shape, int frame);
	// The same for several items, as one step to undo. Items that cannot be changed are left
	// as they are (and said why); the others are changed.
	bool moveItems(int map, const QVector<int> &items, int dx, int dy, int dz);
	bool editItems(int map, const QVector<int> &items, const std::function<void(MapItem &)> &change, const QString &what);
	bool deleteItems(int map, const QVector<int> &items);
	// Puts copied items on the map, moved by this much, as one step to undo; returns those that are on the
	// map itself (none, after saying why, when it cannot). A glob the game does not have comes along.
	QVector<int> paste(int map, const Clip &clip, int dx, int dy, int dz);
	// Carries out a plan as one step to undo; false after saying why.
	bool importMap(const MapImport &plan);
	// Copies, with what they hold; their indices, in the order of items.
	QVector<int> duplicateItems(int map, const QVector<int> &items, int dx, int dy);
	void editNpc(int npc, const NpcStats &stats);
	// AVATAR.DAT (World::avatarData): the name, and how far each statistic is from going up. False after saying why.
	bool editAvatar(const QByteArray &after);
	// A global flag's value (World::setFlag), width bits from bit.
	void editFlag(int bit, int width, int value);
	// A shape's TYPEFLAG.DAT record: its size and flags, for every item of it.
	void editShapeType(int shape, const TypeInfo &after, const QString &what);
	// EUSECODE.FLX with a class changed (Uclink::apply's file).
	bool editUsecode(int classId, const QByteArray &after, const QString &what);
	// The same with the names and comments that go with it; the code may be the same.
	bool editUsecode(int classId, const QByteArray &after, const UcNotes &notes, const QString &what);
	// The same with the eggs (map and item) that start what is no longer there, in one step.
	bool deleteScene(int classId, const QByteArray &after, const UcNotes &notes, const QVector<QPair<int, int>> &eggs, const QString &what);
	void notifyUsecode(int classId) { emit usecodeChanged(classId); }
	void notifyShape(int shape) { emit shapeChanged(shape); }
	// A shape's frames (U8SHAPES.FLX); false (after saying why) when they cannot be written.
	bool editShapeFrames(int shape, const QVector<Frame> &after, const QString &what);
	// The recordings of a voice file (World::voiceFile); false when they are the same.
	bool editVoices(const QString &name, const QByteArray &after, const QString &what);
	// The same for one of World::mediaPaths.
	bool editMedia(const QString &path, const QByteArray &after, const QString &what);
	void notifyMedia(const QString &path) { emit mediaChanged(path); }
	void notifyVoices(const QString &name) { emit voicesChanged(name); }
	TableSnapshot tables() const;
	void editTables(const TableSnapshot &after, const QString &what);

	// Called by the commands. While a group of commands runs, the views hear once, at the end.
	void notifyMap(int map, int item);
	void hold() { held_++; }
	void release();
	void notifyNpc(int npc) { emit npcChanged(npc); }
	void notifyTables() { emit tablesChanged(); }
	void notifyFlag(int bit) { emit flagChanged(bit); }
	void restoreTables(const TableSnapshot &t);

signals:
	void mapChanged(int map, int item);
	void npcChanged(int npc);
	void tablesChanged();
	void flagChanged(int bit);
	void shapeChanged(int shape);
	void globChanged(int glob);
	void namesChanged(bool flags);	// flags: also those of flags
	void mapsChanged();	// a map was begun, or that was undone
	void usecodeChanged(int classId);
	void voicesChanged(const QString &name);
	void mediaChanged(const QString &path);
	void refused(const QString &why);

private:
	QString whyNot(int map, int item, bool forDelete) const;
	QString whyNotThese(int map, int item, const MapItem &fields) const;

	World *world_ = nullptr;
	QUndoStack undo_;
	int held_ = 0;
	int heldMap_ = -1, heldItem_ = -1;
	bool heldAny_ = false;
};
