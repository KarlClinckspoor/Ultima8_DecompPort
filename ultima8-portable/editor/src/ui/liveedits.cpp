#include "ui/liveedits.h"

#include <algorithm>
#include <memory>

#include "ui/livelink.h"
#include "ui/names.h"

// On the stack when it has been done, so the first redo does nothing.
class LiveCommand : public QUndoCommand
{
public:
	LiveCommand(LiveEdits *edits, QVector<LiveEdits::Step> steps, const QString &what)
		: QUndoCommand(what), edits_(edits), steps_(std::move(steps)) {}

	void redo() override
	{
		if (!done_)
			done_ = true;
		else
			go(false);
	}
	void undo() override { go(true); }

private:
	void go(bool back)
	{
		LiveEdits *e = edits_;
		const QString what = text();
		e->run(steps_, back, [e, what, back](int, const QString &why) {
			if (!why.isEmpty())
				emit e->said((back ? LiveEdits::tr("The running game could not take back \"%1\": %2.") : LiveEdits::tr("The running game could "
					"not do \"%1\" again: %2.")).arg(what, why));
		});
	}

	LiveEdits *edits_;
	QVector<LiveEdits::Step> steps_;
	bool done_ = false;
};

LiveEdits::LiveEdits(LiveLink *link, QObject *parent) : QObject(parent), link_(link)
{
}

void LiveEdits::setWorld(const World *world, int map)
{
	if (world == world_ && map == map_)
		return;
	world_ = world;
	map_ = map;
	age_++;
	slots_.clear();
	undo_.clear();
}

const MapItem *LiveEdits::at(int slot) const
{
	if (!world_ || map_ < 0 || slot <= 0 || slot >= int(world_->map(map_).items.size()))
		return nullptr;
	const MapItem &it = world_->map(map_).items[slot];
	return it.deleted ? nullptr : &it;
}

int LiveEdits::idOf(int slot)
{
	const MapItem *it = at(slot);
	for (auto s = slots_.cbegin(); s != slots_.cend(); ++s)
		if (s->first == slot && it && s->second == it->shape)
			return s.key();
	slots_.insert(++lastId_, {slot, it ? it->shape : 0});
	return lastId_;
}

LiveEdits::Place LiveEdits::placeOf(int slot)
{
	Place p;
	if (const MapItem *it = at(slot))
	{
		if (it->parent >= 0 && it->contained())
			p.holder = idOf(it->parent);
		else
		{
			p.x = it->x;
			p.y = it->y;
			p.z = it->z;
		}
	}
	return p;
}

LiveEdits::Tree LiveEdits::treeOf(int slot) const
{
	Tree t;
	if (const MapItem *it = at(slot))
	{
		t.item = *it;
		// The game puts each new thing before the others.
		for (auto c = it->contents.rbegin(); c != it->contents.rend(); ++c)
			t.contents << treeOf(*c);
	}
	return t;
}

int LiveEdits::count(const Tree &t)
{
	int n = 1;
	for (const Tree &c : t.contents)
		n += count(c);
	return n;
}

void LiveEdits::fill(const Tree &t, int slot, int next, std::function<void(const QString &)> then)
{
	if (next >= t.contents.size())
		return then(QString());
	const Tree child = t.contents[next];
	link_->makeItem(child.item, slot, t.item.shape, [this, t, child, slot, next, then, age = age_](int made, const QString &why) {
		if (age != age_)
			return then(tr("the game went to another map"));
		if (!why.isEmpty())
			return then(why);
		fill(child, made, 0, [this, t, slot, next, then](const QString &trouble) {
			if (!trouble.isEmpty())
				return then(trouble);
			fill(t, slot, next + 1, then);
		});
	});
}

void LiveEdits::make(const Tree &t, int id, const Place &to, std::function<void(const QString &)> then)
{
	MapItem it = t.item;
	const QPair<int, int> holder = slots_.value(to.holder);
	if (to.holder && !holder.first)
		return then(tr("what it was in is gone"));
	it.x = uint16_t(to.x);
	it.y = uint16_t(to.y);
	it.z = uint8_t(to.z);
	link_->makeItem(it, holder.first, holder.second, [this, t, id, then, age = age_](int made, const QString &why) {
		if (age != age_)
			return then(tr("the game went to another map"));
		if (!why.isEmpty())
			return then(why);
		slots_.insert(id, {made, t.item.shape});
		fill(t, made, 0, then);
	});
}

void LiveEdits::step(const Step &s, bool back, std::function<void(const QString &)> then)
{
	const QPair<int, int> now = slots_.value(s.item);
	const Place to = back ? s.from : s.to;
	if (s.kind != Step::Move && (s.kind == Step::Make) != back)
		return make(s.tree, s.item, to, then);
	if (!now.first)
		return then(tr("the item is gone"));
	if (s.kind != Step::Move)
	{
		link_->removeItem(now.first, now.second, [this, then, id = s.item, age = age_](int, const QString &why) {
			if (why.isEmpty() && age == age_)
				slots_[id].first = 0;
			then(why);
		});
		return;
	}
	auto done = [then](int, const QString &why) { then(why); };
	if (to.holder)
	{
		const QPair<int, int> holder = slots_.value(to.holder);
		if (!holder.first)
			return then(tr("what it was in is gone"));
		link_->putInto(now.first, now.second, holder.first, holder.second, done);
	}
	else
		link_->moveItem(now.first, now.second, to.x, to.y, to.z, done);
}

void LiveEdits::run(QVector<Step> steps, bool back, std::function<void(int, const QString &)> then)
{
	if (back)
		std::reverse(steps.begin(), steps.end());
	// Each waits for the one before: what is made has its slot only then.
	auto next = std::make_shared<std::function<void(int)>>();
	*next = [this, steps, back, then, next, age = age_](int i) {
		if (i >= steps.size() || age != age_)
		{
			then(i, i >= steps.size() ? QString() : tr("the game went to another map"));
			*next = nullptr;
			return;
		}
		step(steps[i], back, [i, then, next](const QString &why) {
			if (why.isEmpty())
				return (*next)(i + 1);
			then(i, why);
			*next = nullptr;
		});
	};
	(*next)(0);
}

void LiveEdits::begin(const QVector<Step> &steps, const QString &what)
{
	if (steps.isEmpty())
		return;
	run(steps, false, [this, steps, what, age = age_](int done, const QString &why) {
		if (!why.isEmpty())
			emit said(tr("The running game refused: %1.").arg(why)
				+ (done ? tr(" %n of them was done.", nullptr, done) : QString()));
		if (!done || age != age_)
			return;
		undo_.push(new LiveCommand(this, steps.mid(0, done), what));
		QVector<int> fresh;
		for (int i = 0; i < done; i++)
			if (steps[i].kind == Step::Make)
				fresh << slots_.value(steps[i].item).first;
		if (!fresh.isEmpty())
			emit made(fresh);
		if (why.isEmpty())
			emit said(tr("Done in the running game: %1.").arg(what));
	});
}

void LiveEdits::move(const QVector<int> &items, int dx, int dy, int dz)
{
	QVector<Step> steps;
	int people = 0;
	for (int i : items)
		if (const MapItem *it = at(i); it && it->onMap())
		{
			if (i < ItemCacheFile::Npcs)
			{
				people++;
				continue;
			}
			Step s{Step::Move, idOf(i), placeOf(i), {}, {}};
			s.to.x = std::clamp(it->x + dx, 0, 0x7fff);
			s.to.y = std::clamp(it->y + dy, 0, 0x7fff);
			s.to.z = std::clamp(it->z + dz, 0, 249);
			steps << s;
		}
	if (people && steps.isEmpty())
		emit said(tr("Characters are not moved in the running game. Play from Here puts the Avatar somewhere."));
	// What lies on another first, or it would fall when that goes.
	std::stable_sort(steps.begin(), steps.end(), [](const Step &a, const Step &b) { return a.from.z > b.from.z; });
	begin(steps, steps.size() == 1 ? tr("Move %1").arg(world_->describe(*at(slots_.value(steps[0].item).first)))
		: tr("Move %n items", nullptr, int(steps.size())));
}

void LiveEdits::place(const QVector<MapItem> &items, const QString &what)
{
	QVector<Step> steps;
	for (const MapItem &it : items)
	{
		Step s{Step::Make, ++lastId_, {}, {}, {}};
		s.to = {it.x, it.y, it.z, 0};
		s.tree.item = it;
		steps << s;
	}
	begin(steps, what);
}

void LiveEdits::copy(const QVector<int> &items, int dx, int dy)
{
	QVector<Step> steps;
	for (int i : items)
		if (const MapItem *it = at(i); it && i >= ItemCacheFile::Npcs)
		{
			Step s{Step::Make, ++lastId_, {}, placeOf(i), treeOf(i)};
			if (!s.to.holder)
			{
				s.to.x = std::clamp(s.to.x + dx, 0, 0x7fff);
				s.to.y = std::clamp(s.to.y + dy, 0, 0x7fff);
			}
			steps << s;
		}
	begin(steps, steps.size() == 1 ? tr("Copy %1").arg(world_->describe(steps[0].tree.item)) : tr("Copy %n items", nullptr, int(steps.size())));
}

void LiveEdits::remove(const QVector<int> &items)
{
	QVector<Step> steps;
	for (int i : items)
		if (const MapItem *it = at(i); it && i >= ItemCacheFile::Npcs)
		{
			Step s{Step::Remove, idOf(i), placeOf(i), {}, treeOf(i)};
			steps << s;
		}
	if (steps.isEmpty() && !items.isEmpty())
		emit said(tr("Characters are not taken away in the running game."));
	std::stable_sort(steps.begin(), steps.end(), [](const Step &a, const Step &b) { return a.from.z > b.from.z; });
	begin(steps, steps.size() == 1 ? tr("Delete %1").arg(world_->describe(steps[0].tree.item)) : tr("Delete %n items", nullptr, int(steps.size())));
}

void LiveEdits::putNew(int holder, int shape, int frame)
{
	const MapItem *h = at(holder);
	if (!h)
		return;
	Step s{Step::Make, ++lastId_, {}, {}, {}};
	s.to.holder = idOf(holder);
	s.tree.item.shape = uint16_t(shape);
	s.tree.item.frame = uint8_t(frame);
	const int family = world_->shapes().type(shape).family;
	s.tree.item.quality = family == FamilyQuantity || family == FamilyReagent ? 1 : 0;
	begin({s}, tr("Put %1 in %2").arg(world_->describe(s.tree.item), world_->describe(*h)));
}

void LiveEdits::putInto(int item, int holder)
{
	const MapItem *it = at(item), *h = at(holder);
	if (!it || !h || item < ItemCacheFile::Npcs)
		return;
	Step s{Step::Move, idOf(item), placeOf(item), {}, {}};
	s.to.holder = idOf(holder);
	begin({s}, tr("Put %1 in %2").arg(world_->describe(*it), world_->describe(*h)));
}

void LiveEdits::takeOut(int item)
{
	const MapItem *it = at(item);
	if (!it || !it->contained())
		return;
	const int root = world_->map(map_).root(item);
	const MapItem *top = at(root);
	if (!top || root == item)
		return;
	Step s{Step::Move, idOf(item), placeOf(item), {}, {}};
	// Beside it, on the side the player looks from.
	s.to = {std::min(0x7fff, top->x + 32), std::min(0x7fff, top->y + 32), top->z, 0};
	begin({s}, tr("Take %1 out of %2").arg(world_->describe(*it), world_->describe(*top)));
}
