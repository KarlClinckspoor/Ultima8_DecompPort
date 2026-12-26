#include "data/importmap.h"

#include <QCoreApplication>
#include <QFile>

#include <algorithm>

#include "data/language.h"
#include "data/scene.h"
#include "data/uclink.h"

static QString tr(const char *text, int n = -1)
{
	return QCoreApplication::translate("MapImport", text, nullptr, n);
}

static QByteArray original(const World &w, const QHash<QString, QByteArray> &changed, const char *name)
{
	const QString path = World::filePath(w.dataDir(), QString::fromLatin1(name));
	if (changed.contains(path))
		return changed.value(path);
	QFile f(path);
	return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static QString few(const QStringList &all)
{
	return all.size() <= 12 ? all.join(QStringLiteral(", ")) : QStringList(all.mid(0, 12)).join(QStringLiteral(", "))
		+ tr(" and %n more", int(all.size()) - 12);
}

// Whether a class does the same in both: the same code, calling the same routines of the same classes.
static bool sameClass(const Usecode &a, const Usecode &b, int c)
{
	QByteArray x = a.record(c), y = b.record(c);
	if (x == y)
		return true;
	if (x.size() != y.size())
		return false;
	const QVector<Uclink::Reference> p = Uclink::references(x), q = Uclink::references(y);
	if (p.size() != q.size())
		return false;
	for (int i = 0; i < p.size(); i++)
	{
		if (p[i].at != q[i].at || p[i].classId != q[i].classId)
			return false;
		if (p[i].offset != q[i].offset && Uclink::routines(a.record(p[i].classId)).indexOf(p[i].offset)
			!= Uclink::routines(b.record(q[i].classId)).indexOf(q[i].offset))
			return false;
		for (int k = 2; k < 4; k++)
			x[p[i].at + k] = y[p[i].at + k] = 0;
	}
	return x == y;
}

QVector<int> MapImport::freeNumbers(const World &here)
{
	const QVector<int> used = here.mapNumbers();
	QVector<int> out;
	for (int m = 1; m < 256; m++)
		if (!used.contains(m) && here.map(m).empty())
			out << m;
	return out;
}

MapImport MapImport::plan(const World &here, const World &there, int from, int to, bool changed)
{
	enum Standing { Same, Missing, Another, Differs };
	MapImport out;
	out.from = from;
	out.to = to;
	out.names = *here.gameNames();
	auto fail = [&](const QString &why) {
		out.error = why;
		return out;
	};
	if (!freeNumbers(here).contains(to))
		return fail(tr("Map %1 is not free here.").arg(to));

	// The items, characters and what they carry left where they are.
	QVector<int> all;
	QStringList people;
	const MapData &d = there.map(from);
	for (size_t i = 0; i < d.items.size(); i++)
	{
		const MapItem &it = d.items[i];
		if (it.deleted)
			continue;
		if (it.source == MapItem::Fixed || it.source == MapItem::NonFixed)
			all << int(i);
		else if (it.source == MapItem::Npc && it.parent < 0)
			people << there.usecode().className(there.classOf(it));
	}
	out.clip = Clip::of(there, from, all, nullptr);
	out.clip.game = here.dataDir();
	if (out.clip.empty())
		return fail(tr("There is nothing on map %1 there.").arg(from));
	if (out.clip.items.size() > World::mapItemLimit())
		return fail(tr("The map has %1 items; the game cannot load more than about %2.").arg(out.clip.items.size()).arg(World::mapItemLimit()));
	const Shapes &theirs = there.shapes(), &ours = here.shapes();
	for (const MapItem &i : out.clip.items)
		if (here.saveSource().isEmpty() && i.parent < 0 && !theirs.type(i.shape).fixed)
			return fail(tr("There is no saved game to put movable items in."));

	// ---- What there is here ----
	const QHash<QString, QByteArray> orig = World::originals(here.dataDir(), QString());
	Flex shapesHere, shapesThere, shapesFirst;
	Usecode first;
	shapesHere.setData(ours.shapeFile(), QString(), nullptr);
	shapesThere.setData(theirs.shapeFile(), QString(), nullptr);
	shapesFirst.setData(original(here, orig, "STATIC/U8SHAPES.FLX"), QString(), nullptr);
	first.setData(original(here, orig, "USECODE/EUSECODE.FLX"), nullptr);
	const Usecode &a = here.usecode(), &b = there.usecode();
	auto shapeStands = [&](int s) {
		char x[8] = {}, y[8] = {};
		ours.type(s).encode(x);
		theirs.type(s).encode(y);
		if (!shapesThere.size(s) || (shapesHere.record(s) == shapesThere.record(s) && memcmp(x, y, 8) == 0))
			return Same;
		return !shapesHere.size(s) ? Missing : !shapesFirst.size(s) ? Another : Differs;
	};
	QHash<int, Standing> known;
	auto classStands = [&](int c) {
		if (!known.contains(c))
			known.insert(c, !b.hasClass(c) ? Same : c >= a.classCount() ? Another : !a.hasClass(c) ? Missing
				: sameClass(a, b, c) ? Same : !first.hasClass(c) ? Another : Differs);
		return known.value(c);
	};

	// ---- Shapes ----
	QSet<int> shapes, monsters;
	auto needs = [&](const MapItem &i) {
		shapes.insert(i.shape);
		if (i.parent < 0 && theirs.type(i.shape).family == FamilyMonsterEgg)
			monsters.insert(EggInfo::monsterShape(i));
	};
	for (const MapItem &i : out.clip.items)
		needs(i);
	QMap<int, QByteArray> globs;
	for (auto g = out.clip.globs.cbegin(); g != out.clip.globs.cend(); ++g)
	{
		globs.insert(g.key(), g.value());
		for (int at = 2; at + 6 <= g.value().size(); at += 6)
			shapes.insert(read16(g.value().constData() + at + 3));
	}
	QVector<int> wanted(shapes.begin(), shapes.end());
	for (int s : monsters)
		if (!shapes.contains(s))
			wanted << s;
	std::sort(wanted.begin(), wanted.end());
	int next = 1;
	auto freeShape = [&] {	// under 1024: from there on its class would be a character's
		while (next < NpcClassBase && (shapesHere.size(next) || shapesThere.size(next) || shapesFirst.size(next) || a.hasClass(next)
			|| b.hasClass(next)))
			next++;
		return next < NpcClassBase ? next++ : -1;
	};
	QStringList came, renumbered, kept, statless;
	QVector<int> bring;	// classes, by their number there
	auto name = [&](const Usecode &u, int c) {
		const QString n = u.className(c);
		return n.isEmpty() ? QString::number(c) : QStringLiteral("%1 (%2)").arg(c).arg(n);
	};
	for (int s : wanted)
	{
		const Standing look = shapeStands(s), does = classStands(s);
		int number = s;
		// A monster's shape is what its statistics and animations go by, so it keeps its number.
		const bool fresh = !monsters.contains(s) && (look == Another || does == Another || (changed && look == Differs));
		if (fresh)
		{
			number = freeShape();
			if (number < 0)
				return fail(tr("There are not enough free shape numbers here."));
			renumbered << QStringLiteral("%1 → %2").arg(name(b, s)).arg(number);
		}
		else if (look == Missing)
			came << name(b, s);
		else if (look != Same)
			kept << name(b, s);
		if (fresh || look == Missing)
		{
			out.shapes.insert(number, shapesThere.record(s));
			out.types.insert(number, theirs.type(s));
			out.shapeNumbers.insert(s, number);
			const QString called = there.gameNames()->shapes.value(s);
			if (!called.isEmpty() && !out.names.shapes.contains(number))
				out.names.setShape(number, called);
			if (monsters.contains(s))
				statless << name(b, s);
		}
		if (b.hasClass(s) && (fresh || does == Missing))
		{
			out.classNumbers.insert(s, number);
			bring << s;
		}
	}
	auto shapeHere = [&](int s) { return out.shapeNumbers.value(s, s); };

	// ---- Usecode: eggs' classes, and those that are called ----
	QStringList other;
	const QVector<int> free = Scenes::freeClasses(a);
	int at = 0;
	bool room = true;
	QSet<int> looked;
	auto needClass = [&](int c) {
		if (out.classNumbers.contains(c) || looked.contains(c))
			return;
		looked.insert(c);
		const Standing s = classStands(c);
		if (s == Same || s == Differs)
			return;
		int number = c;
		if (s == Another)
		{
			while (at < free.size() && b.hasClass(free[at]))
				at++;
			if (at == free.size())
			{
				room = false;
				return;
			}
			number = free[at++];
		}
		out.classNumbers.insert(c, number);
		bring << c;
	};
	for (const MapItem &i : out.clip.items)
		if (theirs.type(i.shape).family == FamilyUsecodeEgg)
			needClass(UsecodeEggClassBase + i.quality);
	for (int k = 0; k < bring.size(); k++)
		for (const Uclink::Reference &r : Uclink::references(b.record(bring[k])))
			needClass(r.classId);
	if (!room)
		return fail(tr("There are not enough free usecode classes here."));
	QSet<int> differ;	// used by what came, and not the same here
	for (const MapItem &i : out.clip.items)
		if (const int c = theirs.type(i.shape).family == FamilyUsecodeEgg ? UsecodeEggClassBase + i.quality : int(i.shape);
			!out.classNumbers.contains(c) && classStands(c) == Differs)
			differ.insert(c);
	if (!bring.isEmpty())
	{
		QByteArray file = a.file();
		QHash<int, QByteArray> records;
		QStringList names, lost;
		// The table of record 1: 4 bytes of events and 9 of name a class.
		const int rows = int(read32(file.constData() + 0x80 + 8)), rowsThere = int(read32(b.file().constData() + 0x80 + 8));
		for (int c : bring)
		{
			const int number = out.classNumbers.value(c);
			QByteArray record = b.record(c);
			for (const Uclink::Reference &r : Uclink::references(record))
			{
				int offset = r.offset;
				if (!out.classNumbers.contains(r.classId) && b.hasClass(r.classId))
				{
					// To the routine that is in the same place in the order of its class here.
					const int which = int(Uclink::routines(b.record(r.classId)).indexOf(r.offset));
					const QVector<int> starts = Uclink::routines(a.record(r.classId));
					if (which < 0 || which >= starts.size())
						lost << tr("%1 in %2").arg(name(b, r.classId), name(b, c));
					else
						offset = starts[which];
					if (classStands(r.classId) == Differs)
						differ.insert(r.classId);
				}
				const int to = out.classNumbers.value(r.classId, r.classId);
				record[r.at] = char(to & 0xff);
				record[r.at + 1] = char(to >> 8);
				record[r.at + 2] = char(offset & 0xff);
				record[r.at + 3] = char(offset >> 8);
			}
			records.insert(number, record);
			file.replace(rows + number * 13, 13, b.file().mid(rowsThere + c * 13, 13));
			names << (number == c ? name(b, c) : QStringLiteral("%1 → %2").arg(name(b, c)).arg(number));
		}
		if (!lost.isEmpty())
			return fail(tr("The usecode that comes along calls routines this game does not have: %1.").arg(few(lost)));
		QString error;
		out.usecode = Language::replaceUsecodeClasses(file, records, &error);
		if (out.usecode.isEmpty())
			return fail(error);
		out.brings << tr("%n usecode class(es): %1", int(names.size())).arg(few(names));
		int leads = 0;
		for (const UsecodeTeleport &t : b.teleports())
			leads += bring.contains(t.classId) && t.map == from && from != to;
		if (leads)
			out.notes << tr("The usecode that comes along sends to map %1 in %n place(s), which is map %2 here: change it there.", leads)
				.arg(from).arg(to);
	}

	// ---- Globs, and the numbers in the items ----
	QHash<int, int> globNumbers;
	const QSet<int> used = here.globsInUse();
	int free1 = 1, fresh = 0;
	QSet<int> bare;	// empty there and here, and to stay so
	for (auto g = globs.begin(); g != globs.end(); ++g)
	{
		for (int i = 2; i + 6 <= g->size(); i += 6)
		{
			const int s = shapeHere(read16(g->constData() + i + 3));
			(*g)[i + 3] = char(s & 0xff);
			(*g)[i + 4] = char(s >> 8);
		}
		if (!g->isEmpty() && here.globRecord(g.key()) == g.value())
			continue;
		if (g->size() < 8 && here.globRecord(g.key()).size() < 8 && !out.globs.contains(g.key()))
		{
			bare.insert(g.key());
			continue;
		}
		int n = here.findGlob(g.value());
		for (auto o = out.globs.cbegin(); o != out.globs.cend() && n < 0; ++o)
			if (o.value() == g.value())
				n = o.key();
		if (n >= 0 && g->size() < 8)
			bare.insert(n);
		if (n < 0)
		{
			auto isFree = [&](int k) { return k > 0 && k < here.globCount() && !used.contains(k) && !bare.contains(k) && !out.globs.contains(k) && here.globRecord(k).size() < 8; };
			if (isFree(g.key()))
				n = g.key();
			else
			{
				// Not one a glob that comes after this could keep.
				while (free1 < here.globCount() && (!isFree(free1) || globs.contains(free1)))
					free1++;
				if (free1 >= here.globCount())
					return fail(tr("There are not enough free globs here."));
				n = free1;
			}
			if (g->size() < 8)
				bare.insert(n);	// the egg puts nothing down there: here too
			else
			{
				out.globs.insert(n, g.value());
				fresh++;
			}
		}
		globNumbers.insert(g.key(), n);
	}
	out.clip.globs.clear();
	QMap<int, int> leads;
	for (MapItem &i : out.clip.items)
	{
		switch (theirs.type(i.shape).family)
		{
		case FamilyGlobEgg:
			i.quality = uint16_t(globNumbers.value(i.quality, i.quality));
			break;
		case FamilyUsecodeEgg:
			i.quality = uint16_t(out.classNumbers.value(UsecodeEggClassBase + i.quality, UsecodeEggClassBase + i.quality) - UsecodeEggClassBase);
			break;
		case FamilyTeleportEgg:
			if (!EggInfo::sends(i))
				break;
			if (i.mapNum == from)
				i.mapNum = uint8_t(to);
			else
				leads[i.mapNum]++;
			break;
		}
		i.shape = uint16_t(shapeHere(i.shape));
	}

	const QString called = there.gameNames()->maps.value(from);
	if (!called.isEmpty())
		out.names.setMap(to, called);
	out.brings.prepend(tr("%n item(s)", int(out.clip.items.size())));
	if (fresh)
		out.brings.insert(1, tr("%n glob(s) this game does not have", fresh));
	if (!renumbered.isEmpty())
		out.brings.insert(1, tr("%n shape(s) under a new number: %1", int(renumbered.size())).arg(few(renumbered)));
	if (!came.isEmpty())
		out.brings.insert(1, tr("%n shape(s) this game does not have: %1", int(came.size())).arg(few(came)));

	if (!kept.isEmpty())
		out.notes << tr("%n shape(s) look or are otherwise there; this game's are used: %1.", int(kept.size())).arg(few(kept));
	if (!differ.isEmpty())
	{
		QVector<int> list(differ.begin(), differ.end());
		std::sort(list.begin(), list.end());
		QStringList names;
		for (int c : list)
			names << name(b, c);
		out.notes << tr("%n usecode class(es) do something else there; this game's are used: %1.", int(names.size())).arg(few(names));
	}
	if (!statless.isEmpty())
		out.notes << tr("Monsters this game does not have have no statistics or animations here: %1.").arg(few(statless));
	if (!leads.isEmpty())
	{
		QStringList maps;
		for (auto l = leads.cbegin(); l != leads.cend(); ++l)
			maps << QString::number(l.key());
		out.notes << tr("Teleport eggs lead to these maps, by the numbers they have there: %1.").arg(few(maps));
	}
	if (!people.isEmpty())
		out.notes << tr("%n character(s) stay behind: %1.", int(people.size())).arg(few(people));
	return out;
}
