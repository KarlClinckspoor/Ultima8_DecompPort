#include "data/adventure.h"
#include "data/ucdecomp.h"
#include "data/voices.h"
#include "data/flex.h"
#include "ui/names.h"
#include "ui/edits.h"

#include "data/sprites.h"

#include <algorithm>
#include <cstring>

namespace
{

enum { BackpackShape = 529 };

class EditItem : public QUndoCommand
{
public:
	EditItem(Editor *e, int map, int item, const MapItem &before, const MapItem &after, const QString &text,
		QUndoCommand *parent = nullptr)
		: QUndoCommand(text, parent), e_(e), map_(map), item_(item), before_(before), after_(after) {}
	void redo() override { apply(after_); }
	void undo() override { apply(before_); }

private:
	void apply(const MapItem &v)
	{
		e_->world()->setItem(map_, item_, v);
		e_->notifyMap(map_, item_);
	}
	Editor *e_;
	int map_, item_;
	MapItem before_, after_;
};

class AddItem : public QUndoCommand
{
public:
	AddItem(Editor *e, int map, const MapItem &item, int parent, const QString &text, QUndoCommand *group = nullptr)
		: QUndoCommand(text, group), e_(e), map_(map), item_(item), parent_(parent) {}
	void redo() override
	{
		if (index_ < 0)
			index_ = e_->world()->addItem(map_, item_, parent_);
		else
			e_->world()->setDeleted(map_, index_, false);
		e_->notifyMap(map_, index_);
	}
	void undo() override
	{
		e_->world()->setDeleted(map_, index_, true);
		e_->notifyMap(map_, -1);
	}
	int index() const { return index_; }

private:
	Editor *e_;
	int map_;
	MapItem item_;
	int parent_;
	int index_ = -1;
};

class DeleteItem : public QUndoCommand
{
public:
	DeleteItem(Editor *e, int map, int item, const QString &text, QUndoCommand *parent = nullptr)
		: QUndoCommand(text, parent), e_(e), map_(map), item_(item) {}
	void redo() override
	{
		e_->world()->setDeleted(map_, item_, true);
		e_->notifyMap(map_, -1);
	}
	void undo() override
	{
		e_->world()->setDeleted(map_, item_, false);
		e_->notifyMap(map_, item_);
	}

private:
	Editor *e_;
	int map_, item_;
};

// Several commands as one step; the views hear once, after the last.
class EditShapeType : public QUndoCommand
{
public:
	EditShapeType(Editor *e, int shape, const TypeInfo &before, const TypeInfo &after, const QString &text, QUndoCommand *group = nullptr)
		: QUndoCommand(text, group), e_(e), shape_(shape), before_(before), after_(after) {}
	void redo() override { set(after_); }
	void undo() override { set(before_); }

private:
	void set(const TypeInfo &t)
	{
		e_->world()->setShapeType(shape_, t);
		e_->notifyShape(shape_);
	}
	Editor *e_;
	int shape_;
	TypeInfo before_, after_;
};

class EditShapeFrames : public QUndoCommand
{
public:
	EditShapeFrames(Editor *e, int shape, const QByteArray &after, const QString &text)
		: QUndoCommand(text), e_(e), shape_(shape), before_(e->world()->shapes().record(shape)), after_(after) {}
	void redo() override { set(after_); }
	void undo() override { set(before_); }

private:
	void set(const QByteArray &record)
	{
		e_->world()->setShapeRecords({{shape_, record}});
		e_->notifyShape(shape_);
	}
	Editor *e_;
	int shape_;
	QByteArray before_, after_;	// the records themselves, so that undone is what it was, byte for byte
};

class SetGlobRecord : public QUndoCommand
{
public:
	SetGlobRecord(Editor *e, int glob, const QByteArray &after, QUndoCommand *parent)
		: QUndoCommand(parent), e_(e), glob_(glob), before_(e->world()->globRecord(glob)), after_(after) {}
	void redo() override { e_->world()->setGlobRecord(glob_, after_); }
	void undo() override { e_->world()->setGlobRecord(glob_, before_); }

private:
	Editor *e_;
	int glob_;
	QByteArray before_, after_;
};

// SetGlobRecord by itself: the views hear of it.
class EditGlob : public QUndoCommand
{
public:
	EditGlob(Editor *e, int glob, const QByteArray &after, const QString &text)
		: QUndoCommand(text), e_(e), glob_(glob), before_(e->world()->globRecord(glob)), after_(after) {}
	void redo() override { set(after_); }
	void undo() override { set(before_); }

private:
	void set(const QByteArray &record)
	{
		e_->world()->setGlobRecord(glob_, record);
		e_->notifyGlob(glob_);
	}
	Editor *e_;
	int glob_;
	QByteArray before_, after_;
};

// Shapes as another U8SHAPES.FLX has them.
class SetShapeRecords : public QUndoCommand
{
public:
	SetShapeRecords(Editor *e, const QMap<int, QByteArray> &after, QUndoCommand *group) : QUndoCommand(group), e_(e), after_(after)
	{
		Flex f;
		f.setData(e->world()->shapes().shapeFile(), QString(), nullptr);
		for (auto s = after.cbegin(); s != after.cend(); ++s)
			before_.insert(s.key(), f.record(s.key()));
	}
	void redo() override { set(after_); }
	void undo() override { set(before_); }

private:
	void set(const QMap<int, QByteArray> &records)
	{
		e_->world()->setShapeRecords(records);
		for (auto s = records.cbegin(); s != records.cend(); ++s)
			e_->notifyShape(s.key());
	}
	Editor *e_;
	QMap<int, QByteArray> before_, after_;
};

// An item with all it holds: one step, and what it holds goes and comes back with it.
class AddTree : public QUndoCommand
{
public:
	// items[0] goes in parent (-1: on the map); the others' parents are indices in items.
	AddTree(Editor *e, int map, const QVector<MapItem> &items, int parent, const QString &text, QUndoCommand *group = nullptr)
		: QUndoCommand(text, group), e_(e), map_(map), items_(items), parent_(parent) {}
	void redo() override
	{
		if (index_ < 0)
		{
			QVector<int> at;
			for (const MapItem &i : items_)
				at << e_->world()->addItem(map_, i, at.isEmpty() ? parent_ : at[i.parent]);
			index_ = at.first();
			items_.clear();
		}
		else
			e_->world()->setDeleted(map_, index_, false);
		e_->notifyMap(map_, index_);
	}
	void undo() override
	{
		e_->world()->setDeleted(map_, index_, true);
		e_->notifyMap(map_, -1);
	}
	int index() const { return index_; }

private:
	Editor *e_;
	int map_;
	QVector<MapItem> items_;
	int parent_;
	int index_ = -1;
};

// The item at root and what it holds, as AddTree takes them.
static QVector<MapItem> treeOf(const Clip &clip, int root)
{
	QVector<MapItem> out{clip.items[root]};
	QHash<int, int> at{{root, 0}};
	for (int i = root + 1; i < clip.items.size(); i++)
		if (at.contains(clip.items[i].parent))
		{
			at.insert(i, int(out.size()));
			out << clip.items[i];
			out.last().parent = at.value(clip.items[i].parent);
		}
	return out;
}

class Group : public QUndoCommand
{
public:
	Group(Editor *e, const QString &text) : QUndoCommand(text), e_(e) {}
	void redo() override
	{
		e_->hold();
		QUndoCommand::redo();
		e_->release();
	}
	void undo() override
	{
		e_->hold();
		QUndoCommand::undo();
		e_->release();
	}

private:
	Editor *e_;
};

class EditNpc : public QUndoCommand
{
public:
	EditNpc(Editor *e, int npc, const NpcStats &before, const NpcStats &after, const QString &text)
		: QUndoCommand(text), e_(e), npc_(npc), before_(before), after_(after) {}
	void redo() override { apply(after_); }
	void undo() override { apply(before_); }

private:
	void apply(const NpcStats &s)
	{
		e_->world()->setNpcStats(npc_, s);
		e_->notifyNpc(npc_);
	}
	Editor *e_;
	int npc_;
	NpcStats before_, after_;
};

// A change of EUSECODE.FLX (1.3 MB) without two copies of it: the table of records at its start, which
// a longer class changes throughout, packed; and of the rest only what lies between the parts that are
// the same at the start and at the end.
class FileChange
{
public:
	FileChange(const QByteArray &before, const QByteArray &after)
	{
		const int table = before.size() < 0x80 ? 0 : 0x80 + int(read32(before.constData() + 0x54)) * 8;
		split_ = table < 0 || table > std::min(before.size(), after.size()) ? 0 : table;
		const int most = int(std::min(before.size(), after.size()));
		from_ = split_;
		while (from_ < most && before[from_] == after[from_])
			from_++;
		int same = 0;
		while (same < most - from_ && before[before.size() - 1 - same] == after[after.size() - 1 - same])
			same++;
		before_ = side(before, same);
		after_ = side(after, same);
	}
	// The file on one side of the change, from the file on the other.
	QByteArray redone(const QByteArray &file) const { return change(file, before_, after_); }
	QByteArray undone(const QByteArray &file) const { return change(file, after_, before_); }

private:
	struct Side
	{
		QByteArray table, middle;
	};
	Side side(const QByteArray &file, int same) const
	{
		return {qCompress(file.left(split_)), QByteArray(file.constData() + from_, int(file.size()) - same - from_)};
	}
	QByteArray change(const QByteArray &file, const Side &was, const Side &is) const
	{
		return qUncompress(is.table) + file.mid(split_, from_ - split_) + is.middle + file.mid(from_ + was.middle.size());
	}
	int split_ = 0, from_ = 0;
	Side before_, after_;
};

class EditMedia : public QUndoCommand
{
public:
	EditMedia(Editor *e, const QString &path, const QByteArray &after, const QString &text)
		: QUndoCommand(text), e_(e), path_(path), before_(e->world()->media(path)), after_(after) {}
	void redo() override { set(after_); }
	void undo() override { set(before_); }

private:
	void set(const QByteArray &file)
	{
		e_->world()->setMedia(path_, file);
		e_->notifyMedia(path_);
	}
	Editor *e_;
	QString path_;
	QByteArray before_, after_;
};

class EditVoices : public QUndoCommand
{
public:
	EditVoices(Editor *e, const QString &name, const QByteArray &after, const QString &text)
		: QUndoCommand(text), e_(e), name_(name), before_(e->world()->voiceFile(name)), after_(after) {}
	void redo() override { set(after_); }
	void undo() override { set(before_); }

private:
	void set(const QByteArray &file)
	{
		e_->world()->setVoiceFile(name_, file);
		e_->notifyVoices(name_);
	}
	Editor *e_;
	QString name_;
	QByteArray before_, after_;
};

class EditUsecode : public QUndoCommand
{
public:
	EditUsecode(Editor *e, int classId, const QByteArray &after, const UcNotes &notes, const QString &text, QUndoCommand *group = nullptr)
		: QUndoCommand(text, group), e_(e), class_(classId), file_(e->world()->usecode().file(), after),
		notesBefore_(e->world()->ucNotes()), notesAfter_(notes) {}
	void redo() override { set(true, notesAfter_); }
	void undo() override { set(false, notesBefore_); }

private:
	void set(bool redo, const UcNotes &notes)
	{
		const QByteArray &now = e_->world()->usecode().file();
		e_->world()->setUsecodeFile(redo ? file_.redone(now) : file_.undone(now), nullptr);
		e_->world()->setUcNotes(notes);
		e_->notifyUsecode(class_);
	}
	Editor *e_;
	int class_;
	FileChange file_;
	UcNotes notesBefore_, notesAfter_;
};

// A character, with what they carry, on another map. The items are kept in both maps' lists, so
// that the steps before and after this one find them where they were.
class MoveNpc : public QUndoCommand
{
public:
	MoveNpc(Editor *e, int map, int item, int to, const QString &text)
		: QUndoCommand(text), e_(e), from_(map), to_(to), item_(item) {}
	void redo() override { move(from_, to_, false); }
	void undo() override { move(to_, from_, true); }

private:
	void move(int from, int to, bool back)
	{
		const int root = back ? fromTo_.value(item_, -1) : item_;
		const int at = e_->world()->moveNpc(from, root, to, back ? &toFrom_ : &fromTo_, back ? &fromTo_ : &toFrom_);
		e_->notifyMap(to, at);
	}
	Editor *e_;
	int from_, to_, item_;
	QHash<int, int> fromTo_, toFrom_;	// an item's index in one map, by its index in the other
};

// A character there or gone. The number is another's when they are gone.
class NpcThere : public QUndoCommand
{
public:
	NpcThere(Editor *e, int map, const MapItem &item, int n, const QByteArray &record, const QString &text, QUndoCommand *group = nullptr)
		: QUndoCommand(text, group), e_(e), map_(map), item_(item), n_(n), add_(true), after_(record) {}
	NpcThere(Editor *e, int map, int index, const QString &text, QUndoCommand *group = nullptr)
		: QUndoCommand(text, group), e_(e), map_(map), index_(index), n_(e->world()->map(map).items[index].record), add_(false) {}
	void redo() override { set(add_); }
	void undo() override { set(!add_); }
	int index() const { return index_; }

private:
	void set(bool there)
	{
		World *w = e_->world();
		if (there && index_ < 0)
			index_ = w->addNpc(map_, item_, n_);
		else
			w->setNpcGone(map_, index_, n_, !there);
		if (add_)
		{
			if (there)
				before_ = w->npcRecord(n_);
			w->setNpcRecord(n_, there ? after_ : before_);
		}
		e_->notifyMap(map_, there ? index_ : -1);
		e_->notifyNpc(n_);
	}
	Editor *e_;
	int map_, index_ = -1;
	MapItem item_;
	int n_;
	bool add_;
	QByteArray before_, after_;
};

class EditAvatar : public QUndoCommand
{
public:
	EditAvatar(Editor *e, const QByteArray &after)
		: QUndoCommand(QObject::tr("Change the Avatar")), e_(e), before_(e->world()->avatarData()), after_(after) {}
	void redo() override { set(after_); }
	void undo() override { set(before_); }

private:
	void set(const QByteArray &bytes)
	{
		e_->world()->setAvatarData(bytes);
		e_->notifyNpc(1);
	}
	Editor *e_;
	QByteArray before_, after_;
};

class ClearMap : public QUndoCommand
{
public:
	ClearMap(Editor *e, int map, int keep, QUndoCommand *group) : QUndoCommand(group), e_(e), map_(map), keep_(keep) {}
	void redo() override
	{
		gone_ = e_->world()->clearMap(map_, keep_);
		e_->notifyMap(map_, -1);
	}
	void undo() override
	{
		e_->world()->unclearMap(map_, gone_);
		e_->notifyMap(map_, -1);
	}

private:
	Editor *e_;
	int map_, keep_;
	QVector<int> gone_;
};

// An empty map begun; its name goes with it.
class StartMap : public QUndoCommand
{
public:
	StartMap(Editor *e, int map, const QString &name, const QString &text, QUndoCommand *group = nullptr)
		: QUndoCommand(text, group), e_(e), map_(map), name_(name), before_(*e->world()->gameNames()) {}
	void redo() override
	{
		e_->world()->startMap(map_);
		if (!name_.isEmpty())
		{
			GameNames n = before_;
			n.setMap(map_, name_);
			e_->setNames(n);
		}
		e_->notifyMaps();
	}
	void undo() override
	{
		e_->world()->dropMap(map_);
		if (!name_.isEmpty())
			e_->setNames(before_);
		e_->notifyMaps();
	}

private:
	Editor *e_;
	int map_;
	QString name_;
	GameNames before_;
};

class EditNames : public QUndoCommand
{
public:
	EditNames(Editor *e, const GameNames &after, const QString &text, QUndoCommand *group = nullptr)
		: QUndoCommand(text, group), e_(e), before_(*e->world()->gameNames()), after_(after) {}
	void redo() override { e_->setNames(after_); }
	void undo() override { e_->setNames(before_); }

private:
	Editor *e_;
	GameNames before_, after_;
};

class EditFlag : public QUndoCommand
{
public:
	EditFlag(Editor *e, int bit, int width, int before, int after, const QString &text)
		: QUndoCommand(text), e_(e), bit_(bit), width_(width), before_(before), after_(after) {}
	void redo() override { apply(after_); }
	void undo() override { apply(before_); }

private:
	void apply(int v)
	{
		e_->world()->setFlag(bit_, width_, v);
		e_->notifyFlag(bit_);
	}
	Editor *e_;
	int bit_, width_, before_, after_;
};

class EditTables : public QUndoCommand
{
public:
	EditTables(Editor *e, const TableSnapshot &before, const TableSnapshot &after, const QString &text)
		: QUndoCommand(text), e_(e), before_(before), after_(after) {}
	void redo() override { e_->restoreTables(after_); }
	void undo() override { e_->restoreTables(before_); }

private:
	Editor *e_;
	TableSnapshot before_, after_;
};

}

Editor::Editor(QObject *parent) : QObject(parent)
{
}

void Editor::setWorld(World *world)
{
	world_ = world;
	Names::use(world ? world->gameNames() : nullptr);
	undo_.clear();
}

void Editor::setNames(const GameNames &names)
{
	const bool flags = names.flags != world_->gameNames()->flags;
	world_->setGameNames(names);
	emit namesChanged(flags);
}

void Editor::editNames(const GameNames &after, const QString &what)
{
	if (world_ && after != *world_->gameNames())
		undo_.push(new EditNames(this, after, what));
}

void Editor::nameMap(int map, const QString &name)
{
	if (!world_)
		return;
	GameNames n = *world_->gameNames();
	n.setMap(map, name);
	editNames(n, tr("Name map %1").arg(map));
}

void Editor::nameShape(int shape, const QString &name)
{
	if (!world_)
		return;
	GameNames n = *world_->gameNames();
	n.setShape(shape, name);
	editNames(n, tr("Name shape %1").arg(shape));
}

void Editor::nameFlag(int bit, int width, const GameNames::Flag &flag)
{
	if (!world_)
		return;
	GameNames n = *world_->gameNames();
	n.setFlag(bit, width, flag);
	editNames(n, tr("Name flag %1").arg(bit));
}

void Editor::notifyMap(int map, int item)
{
	if (!held_)
	{
		emit mapChanged(map, item);
		return;
	}
	// Remembers the last item that is still there, else just the map.
	heldAny_ = true;
	heldMap_ = map;
	if (item >= 0)
		heldItem_ = item;
}

void Editor::release()
{
	if (--held_ > 0 || !heldAny_)
		return;
	heldAny_ = false;
	const int map = heldMap_;
	int item = heldItem_;
	heldItem_ = -1;
	if (item >= 0 && (item >= int(world_->map(map).items.size()) || world_->map(map).items[item].deleted))
		item = -1;
	emit mapChanged(map, item);
}

QString Editor::whyNot(int map, int item, bool forDelete) const
{
	const QString why = world_->readOnlyReason(map, item);
	if (!why.isEmpty())
		return why;
	if (forDelete && world_->map(map).items[item].source == MapItem::Npc && world_->map(map).items[item].parent < 0)
		return tr("A character is not deleted or copied as an item is: use Map > Take the Character Away, or give them another map in the Item panel.");
	return QString();
}

bool Editor::startHere(int map, int x, int y, int z)
{
	if (!world_)
		return false;
	QByteArray file;
	UcNotes notes;
	QString why;
	if (!Adventure::startHere(*world_, {map, x, y, z}, &file, &notes, &why))
	{
		emit refused(why);
		return false;
	}
	undo_.push(new EditUsecode(this, Adventure::FirstClass, file, notes, tr("Begin the game on map %1").arg(map)));
	return true;
}

int Editor::addCharacter(int map, int x, int y, int z, int shape, const QString &name)
{
	if (!world_)
		return -1;
	const int n = world_->freeNpcWithClass();
	QString why;
	QByteArray file;
	UcNotes notes;
	if (world_->openMap() < 0 || !world_->hasNpcData())
		why = tr("Characters can only be added in a saved game that has ITEMCACH.DAT and NPCDATA.DAT.");
	else if (n < 0)
		why = tr("There is no place left for a character with a script of their own (numbers %1 to %2).").arg(int(World::FirstNpc)).arg(int(World::LastNpc));
	else if (world_->shapes().type(shape).family != FamilyContainer || world_->animations(shape).isEmpty())
		why = tr("Shape %1 is not a person's or a monster's: it has no animations, or cannot carry anything.").arg(shape);
	else if (Adventure::newPerson(*world_, n, name.trimmed().isEmpty() ? tr("someone") : name.trimmed(), &file, &notes, &why))
	{
		MapItem it;
		it.shape = uint16_t(shape);
		it.x = uint16_t(std::clamp(x, 0, 0x7fff));
		it.y = uint16_t(std::clamp(y, 0, 0x7fff));
		it.z = uint8_t(std::clamp(z, 0, 0xfa));
		// A monster's as the game would make it; else as most of the townspeople are.
		NpcStats s;
		s.str = s.dex = s.intelligence = 15;
		s.hp = 30;
		s.alignment = 1;
		for (const MonsterStats &m : world_->exeTables().monsters)
			if (m.shape == shape)
			{
				s.hp = (m.minHp + m.maxHp) / 2;
				s.dex = (m.minDex + m.maxDex) / 2;
				s.alignment = m.alignment;
				break;
			}
		NpcDataFile one;
		QByteArray blank(NpcDataFile::Count * NpcDataFile::RecordSize, '\0');
		one.setAll(blank);
		one.set(n, s);
		auto *group = new Group(this, tr("Add %1, character %2").arg(name.trimmed()).arg(n));
		new EditUsecode(this, NpcClassBase + n, file, notes, QString(), group);
		auto *add = new NpcThere(this, map, it, n, one.record(n), QString(), group);
		undo_.push(group);
		return add->index();
	}
	emit refused(why);
	return -1;
}

int Editor::copyCharacter(int map, int item, int dx, int dy, const QString &name)
{
	if (!world_)
		return -1;
	const MapData &d = world_->map(map);
	const MapItem from = d.items[item];
	const int n = world_->freeNpcWithClass();
	QString why;
	QByteArray file;
	UcNotes notes;
	if (from.source != MapItem::Npc || from.parent >= 0)
		why = tr("This is not a character.");
	else if (from.record < World::FirstNpc)
		why = tr("There is only one Avatar.");
	else if (world_->openMap() < 0 || !world_->hasNpcData())
		why = tr("Characters can only be added in a saved game that has ITEMCACH.DAT and NPCDATA.DAT.");
	else if (n < 0)
		why = tr("There is no place left for a character with a script of their own (numbers %1 to %2).").arg(int(World::FirstNpc)).arg(int(World::LastNpc));
	else if (Adventure::newPerson(*world_, n, name.trimmed().isEmpty() ? tr("someone") : name.trimmed(), &file, &notes, &why))
	{
		MapItem it = from;
		it.contents.clear();
		it.next = 0;
		// What the game was doing with them.
		it.flags &= ~(FlagInDisplayList | FlagInNpcList | FlagGumpOpen | FlagEthereal | FlagFastArea | FlagHasGump);
		it.x = uint16_t(std::clamp(int(it.x) + dx, 0, 0x7fff));
		it.y = uint16_t(std::clamp(int(it.y) + dy, 0, 0x7fff));
		// Their numbers, and nothing of what they were at in a game in progress.
		NpcDataFile one;
		one.setAll(QByteArray(NpcDataFile::Count * NpcDataFile::RecordSize, '\0'));
		one.set(n, world_->npcStats(from.record));
		auto *group = new Group(this, tr("Copy %1 as character %2").arg(world_->describe(from)).arg(n));
		new EditUsecode(this, NpcClassBase + n, file, notes, QString(), group);
		auto *add = new NpcThere(this, map, it, n, one.record(n), QString(), group);
		const int holder = int(d.items.size());	// where addNpc puts them
		for (int c : from.contents)
		{
			if (d.items[c].deleted)
				continue;
			QVector<MapItem> tree = treeOf(Clip::of(*world_, map, {c}, nullptr), 0);
			tree[0].flags |= d.items[c].flags & (FlagContained | FlagEquipped);	// worn as theirs is
			tree[0].x = d.items[c].x;
			tree[0].y = d.items[c].y;
			tree[0].z = d.items[c].z;
			new AddTree(this, map, tree, holder, QString(), group);
		}
		undo_.push(group);
		return add->index();
	}
	emit refused(why);
	return -1;
}

bool Editor::removeCharacter(int map, int item)
{
	if (!world_)
		return false;
	const MapItem it = world_->map(map).items[item];
	QString why = world_->readOnlyReason(map, item);
	if (it.source != MapItem::Npc || it.parent >= 0)
		why = tr("This is not a character.");
	else if (it.record < World::FirstNpc)
		why = tr("The Avatar cannot be taken away.");
	else if (world_->gameInProgress())
		why = tr("Scripts of the game in progress may be about them. Take characters away in the game's starting state.");
	if (!why.isEmpty())
	{
		emit refused(why);
		return false;
	}
	auto *group = new Group(this, tr("Take away %1").arg(world_->describe(it)));
	new NpcThere(this, map, item, QString(), group);
	// The script goes along when it does nothing but say a name.
	QByteArray file;
	UcNotes notes;
	const int classId = NpcClassBase + it.record;
	QVector<Ucdecomp::Routine> routines;
	if (world_->usecode().hasClass(classId) && Ucdecomp::decompile(world_->usecode().record(classId), classId, &routines, nullptr)
		&& routines.size() == 1 && routines.first().name == QLatin1String("look")
		&& Adventure::noPerson(*world_, it.record, &file, &notes, nullptr))
		new EditUsecode(this, classId, file, notes, QString(), group);
	undo_.push(group);
	return true;
}

bool Editor::emptyWorld()
{
	if (!world_)
		return false;
	int map = -1, avatar = -1;
	const int open = world_->openMap(), egg = Adventure::startEgg(*world_);
	QString why;
	QByteArray file;
	UcNotes notes;
	if (!world_->startsNewGames() || world_->gameInProgress() || open < 1)
		why = tr("Open the game's starting state first (File > Use the Game's Starting State): that is what a new game begins from.");
	else if (egg < 0)
		why = tr("The egg that begins the game is not on map %1.").arg(open);
	else if (!world_->findNpc(1, &map, &avatar))
		why = tr("The Avatar is not on any map.");
	const Adventure::Start now = Adventure::start(*world_);
	if (why.isEmpty() && !now.valid())
	{
		const MapItem &a = world_->map(map).items[avatar];
		Adventure::startHere(*world_, {map, a.x, a.y, a.z}, &file, &notes, &why);
	}
	if (!why.isEmpty())
	{
		emit refused(why);
		return false;
	}
	auto *group = new Group(this, tr("Empty the world"));
	if (!file.isEmpty())
		new EditUsecode(this, Adventure::FirstClass, file, notes, QString(), group);
	for (int m : world_->mapNumbers())
	{
		const auto &items = world_->map(m).items;
		for (size_t i = 0; i < items.size(); i++)
			if (!items[i].deleted && items[i].source == MapItem::Npc && items[i].parent < 0 && items[i].record >= World::FirstNpc)
				new NpcThere(this, m, int(i), QString(), group);
		new ClearMap(this, m, m == open ? egg : -1, group);
	}
	undo_.push(group);
	return true;
}

bool Editor::moveItems(int map, const QVector<int> &items, int dx, int dy, int dz)
{
	if (items.size() == 1)
		return moveItem(map, items.first(), dx, dy, dz);
	return editItems(map, items, [&](MapItem &f) {
		if (f.contained())
			return;
		f.x = uint16_t(std::clamp(int(f.x) + dx, 0, 0x7fff));
		f.y = uint16_t(std::clamp(int(f.y) + dy, 0, 0x7fff));
		f.z = uint8_t(std::clamp(int(f.z) + dz, 0, 0xfa));
	}, tr("Move %n items", nullptr, int(items.size())));
}

bool Editor::editItems(int map, const QVector<int> &items, const std::function<void(MapItem &)> &change, const QString &what)
{
	if (!world_ || items.isEmpty())
		return false;
	auto *group = new Group(this, what);
	QString refusal;
	for (int item : items)
	{
		const QString why = whyNot(map, item, false);
		if (!why.isEmpty())
		{
			refusal = why;
			continue;
		}
		const MapItem &now = world_->map(map).items[item];
		MapItem next = now;
		change(next);
		if (now.sameRecord(next))
			continue;
		if (const QString no = whyNotThese(map, item, next); !no.isEmpty())
			refusal = no;
		else
			new EditItem(this, map, item, now, next, what, group);
	}
	if (!refusal.isEmpty())
		emit refused(refusal);
	if (group->childCount() == 0)
	{
		delete group;
		return false;
	}
	undo_.push(group);
	return true;
}

bool Editor::deleteItems(int map, const QVector<int> &items)
{
	if (!world_ || items.isEmpty())
		return false;
	if (items.size() == 1)
		return deleteItem(map, items.first());
	auto *group = new Group(this, tr("Delete %n items", nullptr, int(items.size())));
	QString refusal;
	const MapData &m = world_->map(map);
	for (int item : items)
	{
		// What is inside a deleted container goes with it.
		bool inside = false;
		for (int p = m.items[item].parent; p >= 0 && !inside; p = m.items[p].parent)
			inside = items.contains(p) && m.items[item].contained();
		if (inside)
			continue;
		const QString why = whyNot(map, item, true);
		if (!why.isEmpty())
			refusal = why;
		else
			new DeleteItem(this, map, item, tr("Delete %1").arg(world_->describe(m.items[item])), group);
	}
	if (!refusal.isEmpty())
		emit refused(refusal);
	if (group->childCount() == 0)
	{
		delete group;
		return false;
	}
	undo_.push(group);
	return true;
}

QVector<int> Editor::duplicateItems(int map, const QVector<int> &items, int dx, int dy)
{
	QVector<int> out;
	if (!world_ || items.isEmpty())
		return out;
	if (items.size() == 1)
	{
		const int added = duplicateItem(map, items.first(), dx, dy);
		if (added >= 0)
			out << added;
		return out;
	}
	auto *group = new Group(this, tr("Copy %n items", nullptr, int(items.size())));
	QVector<AddTree *> adds;
	QString refusal;
	for (int item : items)
	{
		const QString why = whyNot(map, item, true);
		if (!why.isEmpty())
		{
			refusal = why;
			continue;
		}
		MapItem copy = world_->map(map).items[item];
		if (copy.contained())
			continue;	// copied with its container, or not at all
		if (world_->saveSource().isEmpty() && !world_->shapes().type(copy.shape).fixed)
		{
			refusal = tr("There is no saved game to put movable items in.");
			continue;
		}
		QVector<MapItem> tree = treeOf(Clip::of(*world_, map, {item}, nullptr), 0);
		tree[0].x = uint16_t(std::clamp(int(copy.x) + dx, 0, 0x7fff));
		tree[0].y = uint16_t(std::clamp(int(copy.y) + dy, 0, 0x7fff));
		adds << new AddTree(this, map, tree, -1, tr("Copy %1").arg(world_->describe(copy)), group);
	}
	if (!refusal.isEmpty())
		emit refused(refusal);
	if (adds.isEmpty())
	{
		delete group;
		return out;
	}
	undo_.push(group);
	for (auto *a : adds)
		out << a->index();
	return out;
}

// Why an item cannot get these fields; empty when it can. A full container only stays one.
QString Editor::whyNotThese(int map, int item, const MapItem &fields) const
{
	const MapItem &now = world_->map(map).items[item];
	if (world_->holds(now) && !world_->holds(fields))
		for (int c : now.contents)
			if (!world_->map(map).items[c].deleted)
				return tr("%1 has things in it, and shape %2 is no container.").arg(world_->describe(now)).arg(fields.shape);
	return fields.npcNum == now.npcNum ? QString() : world_->cannotBe(map, fields);
}

bool Editor::editItem(int map, int item, const MapItem &wanted, const QString &what)
{
	MapItem fields = wanted;
	if (!world_)
		return false;
	const QString why = world_->readOnlyReason(map, item);
	if (!why.isEmpty())
	{
		emit refused(why);
		return false;
	}
	const MapItem &now = world_->map(map).items[item];
	if (now.sameRecord(fields))
		return true;
	if (now.source == MapItem::Npc && now.parent < 0 && fields.mapNum != now.mapNum)
	{
		const int to = fields.mapNum;
		if (now.record == 1)
		{
			emit refused(tr("The Avatar is on the map the game was saved on, which the saved game keeps in other places too."));
			emit mapChanged(map, item);
			return false;
		}
		if (!world_->mapNumbers().contains(to) || to == 0)
		{
			emit refused(tr("There is no map %1 to move them to.").arg(to));
			emit mapChanged(map, item);
			return false;
		}
		fields.mapNum = now.mapNum;
		if (!now.sameRecord(fields) && !editItem(map, item, fields, what))
			return false;
		undo_.push(new MoveNpc(this, map, item, to, tr("Move %1 to map %2").arg(world_->describe(world_->map(map).items[item])).arg(to)));
		return true;
	}
	if (const QString no = whyNotThese(map, item, fields); !no.isEmpty())
	{
		emit refused(no);
		emit mapChanged(map, item);	// shows what it is
		return false;
	}
	if (now.source == MapItem::Npc && world_->holds(now) && !world_->holds(fields))
		fields.quality = 0;	// it was the slot of its first item
	if (World::worn(fields) && now.parent >= 0)
	{
		const int other = world_->wearing(map, now.parent, fields.z);
		if (other >= 0 && other != item)
		{
			emit refused(tr("%1 is worn there. Take it off first.").arg(world_->describe(world_->map(map).items[other])));
			emit mapChanged(map, item);	// shows what it is
			return false;
		}
	}
	undo_.push(new EditItem(this, map, item, now, fields, what));
	return true;
}

bool Editor::moveItem(int map, int item, int dx, int dy, int dz)
{
	if (!world_ || (dx == 0 && dy == 0 && dz == 0))
		return false;
	MapItem f = world_->map(map).items[item];
	if (f.contained())
		return false;	// it has no place on the map
	f.x = uint16_t(std::clamp(int(f.x) + dx, 0, 0x7fff));
	f.y = uint16_t(std::clamp(int(f.y) + dy, 0, 0x7fff));
	f.z = uint8_t(std::clamp(int(f.z) + dz, 0, 0xfa));
	return editItem(map, item, f, tr("Move %1").arg(world_->describe(f)));
}

int Editor::addItem(int map, const MapItem &item, int parent, const QString &what)
{
	if (!world_)
		return -1;
	if (const QString no = world_->cannotBe(map, item); !no.isEmpty())
	{
		emit refused(no);
		return -1;
	}
	if (world_->saveSource().isEmpty() && !world_->shapes().type(item.shape).fixed && parent < 0)
	{
		emit refused(tr("There is no saved game to put movable items in."));
		return -1;
	}
	if (parent >= 0)
	{
		const QString why = world_->readOnlyReason(map, parent);
		if (!why.isEmpty())
		{
			emit refused(why);
			return -1;
		}
	}
	auto *c = new AddItem(this, map, item, parent, what);
	undo_.push(c);
	return c->index();
}

QVector<int> Editor::addItems(int map, const QVector<MapItem> &items, const QString &what)
{
	QVector<int> out;
	if (!world_ || items.isEmpty())
		return out;
	if (items.size() == 1)
	{
		const int added = addItem(map, items.first(), -1, what);
		if (added >= 0)
			out << added;
		return out;
	}
	if (world_->saveSource().isEmpty() && !world_->shapes().type(items.first().shape).fixed)
	{
		emit refused(tr("There is no saved game to put movable items in."));
		return out;
	}
	for (const MapItem &it : items)
		if (const QString no = world_->cannotBe(map, it); !no.isEmpty())
		{
			emit refused(no);
			return out;
		}
	auto *group = new Group(this, what);
	QVector<AddItem *> adds;
	for (const MapItem &it : items)
		adds << new AddItem(this, map, it, -1, what, group);
	undo_.push(group);
	for (auto *a : adds)
		out << a->index();
	return out;
}

bool Editor::editShapeFrames(int shape, const QVector<Frame> &after, const QString &what)
{
	if (!world_)
		return false;
	QString error;
	const QByteArray record = Sprites::encodeShape(shape, after, &error);
	if (record.isEmpty())
	{
		emit refused(error);
		return false;
	}
	undo_.push(new EditShapeFrames(this, shape, record, what));
	return true;
}

QVector<int> Editor::breakApartGlob(int map, int egg)
{
	QVector<int> out;
	if (!world_)
		return out;
	const MapData &m = world_->map(map);
	if (egg < 0 || egg >= int(m.items.size()) || m.items[egg].deleted ||
		world_->shapes().type(m.items[egg].shape).family != FamilyGlobEgg || m.items[egg].source == MapItem::Glob)
	{
		emit refused(tr("That is not a glob egg on the map."));
		return out;
	}
	const QString why = world_->readOnlyReason(map, egg);
	if (!why.isEmpty())
	{
		emit refused(why);
		return out;
	}
	QVector<MapItem> copies;
	bool movable = false;
	for (const MapItem &it : m.items)
		if (!it.deleted && it.source == MapItem::Glob && it.parent == egg)
		{
			MapItem c;
			c.x = it.x;
			c.y = it.y;
			c.z = it.z;
			c.shape = it.shape;
			c.frame = it.frame;
			c.flags = it.flags & FlagFlipped;
			copies << c;
			movable |= !world_->shapes().type(it.shape).fixed;
		}
	if (copies.isEmpty())
	{
		emit refused(tr("Glob %1 puts nothing down.").arg(m.items[egg].quality));
		return out;
	}
	if (movable && world_->saveSource().isEmpty())
	{
		emit refused(tr("Glob %1 has movable items, and there is no saved game to put them in.").arg(m.items[egg].quality));
		return out;
	}
	const int after = world_->savedItemCount(map) - 1 + int(copies.size());
	if (after > World::mapItemLimit())
	{
		emit refused(tr("That would make %1 items on the map; the game cannot load more than about %2 at once "
			"(glob items only take room near the Avatar).").arg(after).arg(World::mapItemLimit()));
		return out;
	}
	auto *group = new Group(this, tr("Break apart glob %1 (%n item(s))", nullptr, int(copies.size())).arg(m.items[egg].quality));
	new DeleteItem(this, map, egg, tr("Delete the glob egg"), group);
	QVector<AddItem *> adds;
	for (const MapItem &c : copies)
		adds << new AddItem(this, map, c, -1, tr("Add %1").arg(world_->describe(c)), group);
	undo_.push(group);
	for (auto *a : adds)
		out << a->index();
	return out;
}

Editor::GlobPlan Editor::planGlobs(int map, const QVector<int> &items) const
{
	GlobPlan plan;
	if (!world_)
		return plan;
	const int eggShape = world_->globEggShape();
	if (eggShape < 0)
	{
		plan.error = tr("The game has no glob egg shape.");
		return plan;
	}
	const MapData &m = world_->map(map);
	// By region, in the map's order.
	QMap<int, QVector<int>> regions;
	for (int i : items)
	{
		if (i < 0 || i >= int(m.items.size()))
			continue;
		const MapItem &it = m.items[i];
		const TypeInfo &t = world_->shapes().type(it.shape);
		QString why;
		if (it.deleted || !it.onMap())
			continue;
		if (it.source == MapItem::Glob)
			why = tr("already put down by a glob egg");
		else if (it.source != MapItem::Fixed)
			why = tr("movable or a character (a glob's items are never saved)");
		else if (t.isEgg())
			why = tr("an egg (a glob item has no quality to say what it does)");
		else if (t.family == FamilyContainer || !it.contents.empty())
			why = tr("a container (a glob item holds nothing)");
		else if (it.quality || it.npcNum || it.mapNum)
			why = tr("has a quality, npcNum or mapNum, which a glob item does not keep");
		else if (it.flags & ~(FlagDisposable | FlagFastOnly))
			why = tr("flipped, invisible or with other flags, which a glob item does not keep");
		if (!why.isEmpty())
		{
			plan.left[why]++;
			continue;
		}
		regions[(it.x >> 9) << 8 | (it.y >> 9)] << i;
	}
	const QSet<int> used = world_->globsInUse();
	QSet<int> taken;
	QHash<QByteArray, int> planned;
	for (auto r = regions.cbegin(); r != regions.cend(); ++r)
	{
		GlobPlan::Glob g;
		g.items = r.value();
		// The egg stands where the item nearest the viewer does, at the lowest item's height.
		int front = g.items.first();
		int low = 255;
		for (int i : g.items)
		{
			const MapItem &it = m.items[i];
			if (it.x + it.y > m.items[front].x + m.items[front].y)
				front = i;
			low = std::min(low, int(it.z));
		}
		g.egg.shape = uint16_t(eggShape);
		g.egg.x = m.items[front].x;
		g.egg.y = m.items[front].y;
		g.egg.z = uint8_t(low);
		QVector<MapItem> list;
		const int x0 = (g.egg.x & ~0x1ff) + 1, y0 = (g.egg.y & ~0x1ff) + 1;
		for (int i : g.items)
		{
			const MapItem &it = m.items[i];
			list << it;
			const int dx = int(it.x) - x0, dy = int(it.y) - y0;
			if (dx < 0 || (dx & 1) || dy < 0 || (dy & 1))
				plan.moved++;
		}
		if (list.size() > 0x7fff)
		{
			plan.error = tr("A region holds %1 of the items; a glob holds at most 32767.").arg(list.size());
			return plan;
		}
		g.record = World::encodeGlob(list, g.egg);
		// The same items as a glob already there, or as one made just now for another region,
		// share it.
		int number = planned.value(g.record, -1);
		if (number < 0)
			number = world_->findGlob(g.record);
		g.reused = number > 0;
		if (number <= 0)
		{
			number = -1;
			for (int n = 1; n < world_->globCount(); n++)
				if (!used.contains(n) && !taken.contains(n) && world_->globRecord(n).size() <= 2)
				{
					number = n;
					break;
				}
			g.reused = false;
		}
		if (number < 0)
		{
			plan.error = tr("GLOB.FLX has no free glob left (every one of its %1 is used).").arg(world_->globCount());
			return plan;
		}
		taken.insert(number);
		if (!g.reused)
			planned.insert(g.record, number);
		g.egg.quality = uint16_t(number);
		plan.globs << g;
	}
	if (plan.globs.isEmpty() && plan.error.isEmpty())
		plan.error = tr("None of the selected items can go in a glob.");
	return plan;
}

bool Editor::editGlob(int glob, const QVector<MapItem> &items, const QString &what)
{
	if (!world_ || glob <= 0 || glob >= world_->globCount())
		return false;
	if (items.size() > World::MaxGlobItems)
	{
		emit refused(tr("A glob holds at most %1 items; the game reads no more.").arg(int(World::MaxGlobItems)));
		return false;
	}
	// What is there already may stay as it is; what comes new has to be something a glob can keep.
	QSet<int> had;
	for (const MapItem &it : world_->globItems(glob, MapItem()))
		had << it.shape;
	for (const MapItem &it : items)
	{
		if (had.contains(it.shape))
			continue;
		const TypeInfo &t = world_->shapes().type(it.shape);
		QString why;
		if (it.shape == 0 || it.shape >= 2048 || world_->shapes().frameCount(it.shape) == 0)
			why = tr("it has no picture");
		else if (t.isEgg())
			why = tr("it is an egg, and a glob keeps no quality to say what it does");
		else if (t.family == FamilyContainer)
			why = tr("it is a container, and a glob keeps nothing inside it");
		if (!why.isEmpty())
		{
			emit refused(tr("Shape %1 cannot go in a glob: %2.").arg(it.shape).arg(why));
			return false;
		}
	}
	const QByteArray record = World::encodeGlob(items, MapItem());
	if (record == world_->globRecord(glob))
		return true;
	undo_.push(new EditGlob(this, glob, record, what));
	return true;
}

int Editor::copyGlobFor(int map, int egg)
{
	if (!world_)
		return -1;
	MapItem it = world_->map(map).items[egg];
	const QString why = whyNot(map, egg, false);
	const int free = world_->freeGlob();
	if (!why.isEmpty() || free < 0)
	{
		emit refused(!why.isEmpty() ? why : tr("GLOB.FLX has no free glob left."));
		return -1;
	}
	const QVector<MapItem> items = world_->globItems(it.quality, MapItem());
	undo_.beginMacro(tr("Copy glob %1 to %2 for one egg").arg(it.quality).arg(free));
	it.quality = uint16_t(free);
	const bool done = editGlob(free, items, QString()) && editItem(map, egg, it, QString());
	undo_.endMacro();
	return done ? free : -1;
}

QVector<int> Editor::makeGlobs(int map, const GlobPlan &plan)
{
	QVector<int> eggs;
	if (!world_ || plan.globs.isEmpty() || !plan.error.isEmpty())
		return eggs;
	int count = 0;
	for (const auto &g : plan.globs)
		count += int(g.items.size());
	auto *group = new Group(this, tr("Make %n glob(s)", nullptr, int(plan.globs.size())) +
		tr(" of %n item(s)", nullptr, count));
	QVector<AddItem *> adds;
	for (const auto &g : plan.globs)
	{
		if (!g.reused)
			new SetGlobRecord(this, g.egg.quality, g.record, group);
		adds << new AddItem(this, map, g.egg, -1, tr("Add glob egg %1").arg(g.egg.quality), group);
	}
	for (const auto &g : plan.globs)
		for (int i : g.items)
			new DeleteItem(this, map, i, tr("Delete %1").arg(world_->describe(world_->map(map).items[i])), group);
	undo_.push(group);
	for (AddItem *a : adds)
		eggs << a->index();
	return eggs;
}

int Editor::paintGlobs(int map, const QVector<MapItem> &eggs, bool replace)
{
	if (!world_ || eggs.isEmpty())
		return 0;
	const QHash<int, QVector<int>> there = world_->globEggsBySquare(map);
	const auto &items = world_->map(map).items;
	QVector<int> squares;
	QVector<const MapItem *> paint;
	for (const MapItem &egg : eggs)
	{
		const int square = World::squareOf(egg.x, egg.y);
		const QVector<int> old = there.value(square);
		if (squares.contains(square) || (!old.isEmpty() && !replace))
			continue;
		if (old.size() == 1 && items[old.first()].quality == egg.quality && items[old.first()].z == egg.z)
			continue;
		if (std::any_of(old.begin(), old.end(), [&](int i) { return !world_->readOnlyReason(map, i).isEmpty(); }))
			continue;
		squares << square;
		paint << &egg;
	}
	if (paint.isEmpty())
		return 0;
	auto *group = new Group(this, tr("Paint %n square(s) with globs", nullptr, int(paint.size())));
	for (int n = 0; n < paint.size(); n++)
	{
		const MapItem &egg = *paint[n];
		const QVector<int> old = there.value(squares[n]);
		if (old.isEmpty())
		{
			new AddItem(this, map, egg, -1, QString(), group);
			continue;
		}
		// The egg that is there is kept, with its place in the file and in its square.
		MapItem after = items[old.first()];
		after.quality = egg.quality;
		after.z = egg.z;
		new EditItem(this, map, old.first(), items[old.first()], after, QString(), group);
		for (int i = 1; i < old.size(); i++)
			new DeleteItem(this, map, old[i], QString(), group);
	}
	undo_.push(group);
	return int(paint.size());
}

void Editor::editShapeType(int shape, const TypeInfo &after, const QString &what)
{
	if (!world_)
		return;
	const TypeInfo before = world_->shapes().type(shape);
	char a[8] = {}, b[8] = {};
	before.encode(b);
	after.encode(a);
	if (memcmp(a, b, 8) == 0)
		return;
	undo_.push(new EditShapeType(this, shape, before, after, what));
}

bool Editor::deleteItem(int map, int item)
{
	if (!world_)
		return false;
	const QString why = world_->readOnlyReason(map, item);
	if (!why.isEmpty())
	{
		emit refused(why);
		return false;
	}
	if (world_->map(map).items[item].source == MapItem::Npc && world_->map(map).items[item].parent < 0)
	{
		emit refused(tr("NPCs cannot be deleted; move them off the map (z 251) or to another map instead."));
		return false;
	}
	undo_.push(new DeleteItem(this, map, item, tr("Delete %1").arg(world_->describe(world_->map(map).items[item]))));
	return true;
}

int Editor::duplicateItem(int map, int item, int dx, int dy)
{
	if (!world_)
		return -1;
	const QString why = world_->readOnlyReason(map, item);
	if (!why.isEmpty())
	{
		emit refused(why);
		return -1;
	}
	MapItem copy = world_->map(map).items[item];
	if (copy.source == MapItem::Npc && copy.parent < 0)
	{
		emit refused(tr("A character is copied one at a time, with a name of their own: Map > Copy a Character."));
		return -1;
	}
	if (world_->saveSource().isEmpty() && copy.parent < 0 && !world_->shapes().type(copy.shape).fixed)
	{
		emit refused(tr("There is no saved game to put movable items in."));
		return -1;
	}
	// One in a container goes in it too: not worn, and where the game finds it a place.
	QVector<MapItem> tree = treeOf(Clip::of(*world_, map, {item}, nullptr), 0);
	if (!copy.contained())
	{
		tree[0].x = uint16_t(std::clamp(int(copy.x) + dx, 0, 0x7fff));
		tree[0].y = uint16_t(std::clamp(int(copy.y) + dy, 0, 0x7fff));
	}
	auto *c = new AddTree(this, map, tree, copy.contained() ? copy.parent : -1, tr("Copy %1").arg(world_->describe(copy)));
	undo_.push(c);
	return c->index();
}

bool Editor::importMap(const MapImport &plan)
{
	if (!world_)
		return false;
	Usecode check;
	QString why = plan.error;
	if (why.isEmpty() && !plan.usecode.isNull())
		check.setData(plan.usecode, &why);
	if (!why.isEmpty())
	{
		emit refused(why);
		return false;
	}
	auto *group = new Group(this, tr("Import map %1").arg(plan.to));
	// The shapes' flags first: they say which file an item goes in.
	if (!plan.shapes.isEmpty())
		new SetShapeRecords(this, plan.shapes, group);
	for (auto t = plan.types.cbegin(); t != plan.types.cend(); ++t)
		new EditShapeType(this, t.key(), world_->shapes().type(t.key()), t.value(), QString(), group);
	if (!plan.usecode.isNull())
		new EditUsecode(this, plan.classNumbers.cbegin().value(), plan.usecode, world_->ucNotes(), QString(), group);
	for (auto g = plan.globs.cbegin(); g != plan.globs.cend(); ++g)
		new SetGlobRecord(this, g.key(), g.value(), group);
	new StartMap(this, plan.to, QString(), QString(), group);
	if (plan.names != *world_->gameNames())
		new EditNames(this, plan.names, QString(), group);
	for (int r : plan.clip.roots())
		new AddTree(this, plan.to, treeOf(plan.clip, r), -1, QString(), group);
	undo_.push(group);
	return true;
}

QVector<int> Editor::paste(int map, const Clip &clip, int dx, int dy, int dz)
{
	QVector<int> out;
	if (!world_ || clip.empty() || map <= 0)
		return out;
	for (const MapItem &it : clip.items)
		if (const QString no = world_->cannotBe(map, it); !no.isEmpty())
		{
			emit refused(no);
			return out;
		}
	const int count = world_->savedItemCount(map) + int(clip.items.size());
	if (count > World::mapItemLimit())
	{
		emit refused(tr("Map %1 would have %2 items; the game cannot load more than about %3.").arg(map).arg(count).arg(World::mapItemLimit()));
		return out;
	}
	// From another game: its globs may be other ones here.
	QHash<int, int> numbers;
	QVector<QPair<int, QByteArray>> fresh;
	if (clip.game != world_->dataDir())
	{
		const QSet<int> used = world_->globsInUse();
		int next = 1;
		for (auto g = clip.globs.cbegin(); g != clip.globs.cend(); ++g)
		{
			int n = world_->globRecord(g.key()) == g.value() ? g.key() : g.value().isEmpty() ? -1 : world_->findGlob(g.value());
			if (n < 0 && !g.value().isEmpty())
			{
				while (next < world_->globCount() && (used.contains(next) || clip.globs.contains(next) || world_->globRecord(next).size() >= 8))
					next++;
				if (next >= world_->globCount())
				{
					emit refused(tr("There is no free glob for those that come with the items."));
					return out;
				}
				n = next++;
				fresh.append({n, g.value()});
			}
			numbers.insert(g.key(), n < 0 ? g.key() : n);
		}
	}
	const QVector<int> roots = clip.roots();
	auto *group = new Group(this, roots.size() == 1 ? tr("Paste %1").arg(world_->describe(clip.items[roots[0]]))
		: tr("Paste %n items", nullptr, int(roots.size())));
	for (const auto &g : fresh)
		new SetGlobRecord(this, g.first, g.second, group);
	QVector<AddTree *> adds;
	bool movable = false;
	for (int r : roots)
	{
		QVector<MapItem> tree = treeOf(clip, r);
		MapItem &it = tree[0];
		const TypeInfo &t = world_->shapes().type(it.shape);
		if (world_->saveSource().isEmpty() && !t.fixed)
		{
			movable = true;
			continue;
		}
		it.x = uint16_t(std::clamp(int(it.x) + dx, 0, 0x7fff));
		it.y = uint16_t(std::clamp(int(it.y) + dy, 0, 0x7fff));
		it.z = uint8_t(std::clamp(int(it.z) + dz, 0, 0xfa));
		if (t.family == FamilyGlobEgg)
			it.quality = uint16_t(numbers.value(it.quality, it.quality));
		adds << new AddTree(this, map, tree, -1, QString(), group);
	}
	if (movable)
		emit refused(tr("There is no saved game to put movable items in."));
	if (adds.isEmpty())
	{
		delete group;
		return out;
	}
	undo_.push(group);
	for (AddTree *a : adds)
		out << a->index();
	return out;
}

int Editor::putInside(int map, int holder, int shape, int frame)
{
	if (!world_)
		return -1;
	const MapData &d = world_->map(map);
	const TypeInfo &t = world_->shapes().type(shape);
	QString why = world_->readOnlyReason(map, holder);
	if (why.isEmpty() && !world_->holds(d.items[holder]))
		why = tr("%1 is no container.").arg(world_->describe(d.items[holder]));
	if (why.isEmpty() && t.fixed)
		why = tr("Shape %1 is fixed: it cannot be carried.").arg(shape);
	if (!why.isEmpty())
	{
		emit refused(why);
		return -1;
	}
	MapItem it;
	it.shape = uint16_t(shape);
	it.frame = uint8_t(frame);
	it.quality = t.family == FamilyQuantity || t.family == FamilyReagent ? 1 : 0;
	int into = holder;
	if (d.items[holder].source == MapItem::Npc && d.items[holder].parent < 0)
	{
		const int place = world_->wornPlace(shape);
		if (place >= 0 && place < NpcDataFile::Worn && world_->wearing(map, holder, place) < 0)
		{
			it.flags = FlagEquipped;
			it.z = uint8_t(place);
		}
		else
			for (int c : d.items[holder].contents)
				if (!d.items[c].deleted && d.items[c].shape == BackpackShape)
					into = c;
	}
	return addItem(map, it, into, tr("Put %1 in %2").arg(world_->describe(it), world_->describe(d.items[into])));
}

void Editor::editNpc(int npc, const NpcStats &stats)
{
	if (!world_ || !world_->hasNpcData())
		return;
	const NpcStats before = world_->npcStats(npc);
	if (memcmp(&before, &stats, sizeof stats) == 0)
		return;
	undo_.push(new EditNpc(this, npc, before, stats, tr("Change NPC %1").arg(npc)));
}

bool Editor::startMap(int map, const QString &name)
{
	if (!world_ || map <= 0 || world_->mapNumbers().contains(map) || !world_->startMap(map))
		return false;
	undo_.push(new StartMap(this, map, name.trimmed(), tr("New map %1").arg(map)));
	return true;
}

bool Editor::editUsecode(int classId, const QByteArray &after, const QString &what)
{
	return world_ && editUsecode(classId, after, world_->ucNotes(), what);
}

bool Editor::editUsecode(int classId, const QByteArray &after, const UcNotes &notes, const QString &what)
{
	if (!world_)
		return false;
	const bool code = after != world_->usecode().file();
	if (!code && notes == world_->ucNotes())
		return false;
	Usecode check;
	QString error;
	if (code && !check.setData(after, &error))
	{
		emit refused(error);
		return false;
	}
	undo_.push(new EditUsecode(this, classId, after, notes, what));
	return true;
}

bool Editor::deleteScene(int classId, const QByteArray &after, const UcNotes &notes, const QVector<QPair<int, int>> &eggs, const QString &what)
{
	if (!world_)
		return false;
	for (const auto &[map, item] : eggs)
		if (const QString why = whyNot(map, item, true); !why.isEmpty())
		{
			emit refused(why);
			return false;
		}
	auto *group = new Group(this, what);
	new EditUsecode(this, classId, after, notes, what, group);
	for (const auto &[map, item] : eggs)
		new DeleteItem(this, map, item, what, group);
	undo_.push(group);
	return true;
}

bool Editor::editMedia(const QString &path, const QByteArray &after, const QString &what)
{
	// The game stops without one of these files, so none is ever taken away.
	if (!world_ || after.isEmpty() || world_->media(path).isNull() || after == world_->media(path))
		return false;
	undo_.push(new EditMedia(this, path, after, what));
	return true;
}

bool Editor::editVoices(const QString &name, const QByteArray &after, const QString &what)
{
	if (!world_ || after == world_->voiceFile(name))
		return false;
	if (!world_->canHaveVoices())
	{
		emit refused(tr("The game folder has no SOUND folder."));
		return false;
	}
	QVector<Voices::Phrase> phrases;
	if (Voices::read(after, &phrases, nullptr) && Voices::textBytes(phrases) > Voices::MaxTexts)
	{
		emit refused(tr("The recorded lines of %1 would have %2 letters together. The game stops for good when they pass %3: "
			"leave some lines without a recording.").arg(name).arg(Voices::textBytes(phrases)).arg(int(Voices::MaxTexts)));
		return false;
	}
	undo_.push(new EditVoices(this, name, after, what));
	return true;
}

bool Editor::editAvatar(const QByteArray &after)
{
	if (!world_ || after == world_->avatarData())
		return false;
	QString why;
	if (after.size() != World::AvatarBytes || world_->avatarData().size() != World::AvatarBytes)
		why = tr("The saved game has no AVATAR.DAT.");
	// A name there is how the game knows a story that has begun (u8/preamble.cpp): it would go past its start.
	else if (world_->startsNewGames() && after[World::AvatarName])
		why = tr("New games begin from this saved game, and the player gives the name then: with one here already, the game would skip its beginning.");
	if (!why.isEmpty())
	{
		emit refused(why);
		return false;
	}
	undo_.push(new EditAvatar(this, after));
	return true;
}

void Editor::editFlag(int bit, int width, int value)
{
	if (!world_)
		return;
	const int before = world_->flag(bit, width);
	const int after = int(int16_t(value & ((1 << width) - 1)));
	if (before == after)
		return;
	undo_.push(new EditFlag(this, bit, width, before, after, tr("Set flag %1 to %2").arg(bit).arg(after)));
}

TableSnapshot Editor::tables() const
{
	TableSnapshot t;
	if (world_)
	{
		t.weapons = world_->exeTables().weapons;
		t.armour = world_->exeTables().armour;
		t.monsters = world_->exeTables().monsters;
	}
	return t;
}

void Editor::restoreTables(const TableSnapshot &t)
{
	world_->exeTables().weapons = t.weapons;
	world_->exeTables().armour = t.armour;
	world_->exeTables().monsters = t.monsters;
	emit tablesChanged();
}

void Editor::editTables(const TableSnapshot &after, const QString &what)
{
	if (!world_)
		return;
	const TableSnapshot before = tables();
	if (before.weapons == after.weapons && before.armour == after.armour && before.monsters == after.monsters)
	{
		emit tablesChanged();	// shows the old value again in a cell that did not take
		return;
	}
	undo_.push(new EditTables(this, before, after, what));
}
