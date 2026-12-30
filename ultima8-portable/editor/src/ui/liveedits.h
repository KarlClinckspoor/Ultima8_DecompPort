// Changes to the running game's items (LiveLink), undoable on a stack of their own. The game answers a
// moment later, and may refuse: a change is on the stack once it was done, and one that cannot be taken back any
// more says so.
#pragma once

#include <QObject>
#include <QUndoStack>
#include <QVector>

#include <functional>

#include "data/world.h"

class LiveLink;

class LiveEdits : public QObject
{
	Q_OBJECT

public:
	explicit LiveEdits(LiveLink *link, QObject *parent = nullptr);
	QUndoStack *undo() { return &undo_; }
	// The running game's world (World::showRunning); null when there is none, and what was done is forgotten.
	void setWorld(const World *world, int map);

	// Items are slots. Each is one step to undo.
	void move(const QVector<int> &items, int dx, int dy, int dz);
	// New ones on the map; with what they hold in made, by item, when they are copies.
	void place(const QVector<MapItem> &items, const QString &what);
	void copy(const QVector<int> &items, int dx, int dy);
	void remove(const QVector<int> &items);
	void putNew(int holder, int shape, int frame);
	void putInto(int item, int holder);
	// Out of what holds it, to lie beside that.
	void takeOut(int item);

signals:
	void said(const QString &text);
	// New items, once the game has them (their slots).
	void made(const QVector<int> &items);

private:
	friend class LiveCommand;
	// An item with all it holds, to make it again.
	struct Tree
	{
		MapItem item;
		QVector<Tree> contents;
	};
	// Where an item is: on the map, or in a holder.
	struct Place
	{
		int x = 0, y = 0, z = 0;
		int holder = 0;		// a step's own number of it (Step::item)
	};
	// One thing done to one item. Items go by numbers of the editor's own, for one made again has another slot.
	struct Step
	{
		enum Kind { Move, Make, Remove } kind;
		int item;
		Place from, to;
		Tree tree;		// of one made or removed
	};
	int idOf(int slot);
	const MapItem *at(int slot) const;
	Place placeOf(int slot);
	Tree treeOf(int slot) const;
	static int count(const Tree &t);
	void begin(const QVector<Step> &steps, const QString &what);
	// Does them one after another, or takes them back from the last to the first; then is told how many were
	// done, and why it stopped.
	void run(QVector<Step> steps, bool back, std::function<void(int done, const QString &why)> then);
	void step(const Step &s, bool back, std::function<void(const QString &why)> then);
	void make(const Tree &t, int id, const Place &to, std::function<void(const QString &why)> then);
	void fill(const Tree &t, int slot, int next, std::function<void(const QString &why)> then);

	LiveLink *link_;
	const World *world_ = nullptr;
	int map_ = -1;
	int age_ = 0;			// of the map: a change begun before the last setWorld is not for this one
	QUndoStack undo_;
	QHash<int, QPair<int, int>> slots_;		// by number: slot (0: gone) and shape
	int lastId_ = 0;
};
