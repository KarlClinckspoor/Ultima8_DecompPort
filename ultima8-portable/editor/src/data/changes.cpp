#include "data/changes.h"

#include <QCoreApplication>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QStringList>

#include <algorithm>
#include <climits>
#include <cmath>

#include "data/anims.h"
#include "data/ucdecomp.h"
#include "data/ucode.h"
#include "data/language.h"
#include "data/effects.h"
#include "data/tunes.h"
#include "data/voices.h"
#include "data/world.h"

namespace Changes
{

static QString tr(const char *text)
{
	return QCoreApplication::translate("Changes", text);
}

QString kindName(Change::Kind kind)
{
	return kind == Change::Added ? tr("New") : kind == Change::Removed ? tr("Gone") : tr("Changed");
}

// The numbers that are not the same, as "name 3 -> 5".
class Differences
{
public:
	Differences &operator()(const char *name, int a, int b)
	{
		if (a != b)
			out_ << QStringLiteral("%1 %2 → %3").arg(tr(name)).arg(a).arg(b);
		return *this;
	}
	Differences &bits(const char *name, int a, int b)
	{
		if (a != b)
			out_ << QStringLiteral("%1 0x%2 → 0x%3").arg(tr(name)).arg(a, 0, 16).arg(b, 0, 16);
		return *this;
	}
	Differences &say(bool so, const QString &text)
	{
		if (so)
			out_ << text;
		return *this;
	}
	QString text() const { return out_.join(QStringLiteral("; ")); }
	bool none() const { return out_.isEmpty(); }

private:
	QStringList out_;
};

// ---- Items ----

// The status bits that say something of the item, not of what the game was doing with it.
static int lasting(uint16_t flags)
{
	return flags & ~(FlagInDisplayList | FlagInNpcList | FlagGumpOpen | FlagEthereal | FlagFastArea | FlagHasGump);
}

static bool character(const MapItem &i)
{
	return i.source == MapItem::Npc && i.parent < 0;
}

struct Look
{
	const World &w;
	const MapData &d;

	bool holds(int i) const
	{
		for (int c : d.items[i].contents)
			if (!d.items[c].deleted)
				return true;
		return false;
	}
	// A full container's quality is where its first item is, and a contained item's x how deep it is.
	int quality(int i) const { return holds(i) ? 0 : d.items[i].quality; }
	QString key(int i) const
	{
		const MapItem &it = d.items[i];
		QString k = QStringLiteral("%1/%2/%3/%4/%5/%6").arg(it.shape).arg(it.frame).arg(lasting(it.flags)).arg(quality(i)).arg(it.npcNum)
			.arg(it.mapNum);
		if (it.parent < 0)
			return k + QStringLiteral("@%1/%2/%3").arg(it.x).arg(it.y).arg(it.z);
		if (World::worn(it))
			k += QStringLiteral("w%1").arg(it.z);
		const int r = d.root(i);
		const MapItem &root = d.items[r];
		return k + (character(root) ? QStringLiteral(">n%1").arg(root.record) : QStringLiteral(">%1/%2/%3/%4").arg(root.shape).arg(root.x)
			.arg(root.y).arg(root.z));
	}
	QString place(int i) const
	{
		const int r = d.root(i);
		const MapItem &root = d.items[r];
		return r == i ? QStringLiteral("%1, %2, %3").arg(root.x).arg(root.y).arg(root.z)
			: tr("in %1").arg(character(root) ? w.describe(root) : tr("%1 at %2, %3, %4").arg(w.describe(root)).arg(root.x).arg(root.y).arg(root.z));
	}
};

static void items(const World &before, const World &now, int m, QVector<Change> *out)
{
	const Look a{before, before.map(m)}, b{now, now.map(m)};
	QHash<QString, QVector<int>> had;
	QMap<int, QVector<int>> gone, come;	// what has no equal, by shape
	auto counts = [](const MapItem &i) { return !i.deleted && i.source != MapItem::Glob && !character(i); };
	for (size_t i = 0; i < a.d.items.size(); i++)
		if (counts(a.d.items[i]))
			had[a.key(int(i))] << int(i);
	for (size_t i = 0; i < b.d.items.size(); i++)
		if (counts(b.d.items[i]))
		{
			const auto same = had.find(b.key(int(i)));
			if (same == had.end() || same->isEmpty())
				come[b.d.items[i].shape] << int(i);
			else
				same->removeLast();
		}
	for (const QVector<int> &left : had)
		for (int i : left)
			gone[a.d.items[i].shape] << i;

	const QString group = tr("Map %1").arg(m, 3);
	auto add = [&](Change::Kind kind, const Look &l, int i, const QString &text) {
		const MapItem &root = l.d.items[l.d.root(i)];
		Change c;
		c.kind = kind;
		c.group = group;
		c.what = l.w.describe(l.d.items[i]);
		c.text = text;
		c.map = m;
		c.item = kind == Change::Removed ? -1 : i;
		c.placed = true;
		c.x = root.x;
		c.y = root.y;
		c.z = root.z;
		out->append(c);
	};
	for (auto s = come.begin(); s != come.end(); ++s)
	{
		// A new item and one gone, of one shape: the nearest two are one that changed.
		QVector<int> &old = gone[s.key()];
		std::sort(old.begin(), old.end());
		for (int i : s.value())
		{
			const MapItem &it = b.d.items[i];
			int best = -1;
			double least = 0;
			for (int k = 0; k < old.size(); k++)
			{
				const MapItem &o = a.d.items[old[k]];
				const MapItem &r = b.d.items[b.d.root(i)], &p = a.d.items[a.d.root(old[k])];
				double far = std::abs(r.x - p.x) + std::abs(r.y - p.y) + std::abs(r.z - p.z);
				far += 64 * ((o.frame != it.frame) + (a.quality(old[k]) != b.quality(i)) + (o.npcNum != it.npcNum) + (o.mapNum != it.mapNum));
				far += 100000 * ((o.parent < 0) != (it.parent < 0));
				if (best < 0 || far < least)
				{
					best = k;
					least = far;
				}
			}
			if (best < 0 || least > 2048)	// too far to be called the same one
			{
				add(Change::Added, b, i, b.place(i));
				continue;
			}
			const int was = old.takeAt(best);
			const MapItem &o = a.d.items[was];
			Differences d;
			d.say(a.place(was) != b.place(i), tr("moved from %1 to %2").arg(a.place(was), b.place(i)));
			d("frame", o.frame, it.frame)("quality", a.quality(was), b.quality(i))("npcNum", o.npcNum, it.npcNum)("mapNum", o.mapNum, it.mapNum);
			d.say(lasting(o.flags) != lasting(it.flags), tr("flags %1 → %2").arg(flagNames(uint16_t(lasting(o.flags))),
				flagNames(uint16_t(lasting(it.flags)))));
			add(Change::Changed, b, i, d.none() ? tr("put on or taken off") : d.text());
		}
	}
	for (const QVector<int> &left : gone)
		for (int i : left)
			add(Change::Removed, a, i, a.place(i));
}

struct Person
{
	int map = -1, item = -1;
};

static QMap<int, Person> people(const World &w)
{
	QMap<int, Person> out;
	for (int m = 0; m < 256; m++)
	{
		const auto &all = w.map(m).items;
		for (size_t i = 0; i < all.size(); i++)
			if (!all[i].deleted && character(all[i]))
				out.insert(all[i].record, {m, int(i)});
	}
	return out;
}

// ---- Usecode ----

struct Routine
{
	QString name;
	QByteArray code;	// with nothing where it says where other routines are
};

static QVector<Routine> routines(const Usecode &u, int c)
{
	QVector<Routine> out;
	QVector<Ucdecomp::Routine> all;
	std::vector<Ucode::Instruction> ins;
	QByteArray code = u.code(c);
	if (!Ucode::decode(code, &ins, nullptr) || !Ucdecomp::decompile(u.record(c), c, &all, nullptr))
		return out;
	for (const Ucode::Instruction &i : ins)
		if (const int at = i.op == 0x11 || i.op == 0x58 ? i.at + 3 : i.op == 0x57 ? i.at + 5 : 0)
			code[at] = code[at + 1] = 0;
	for (const Ucdecomp::Routine &r : all)
		out.append({r.name, code.mid(r.start, r.end - r.start)});
	return out;
}

static void usecode(const World &before, const World &now, QVector<Change> *out)
{
	const Usecode &a = before.usecode(), &b = now.usecode();
	if (a.file() == b.file())
		return;
	for (int c = 0; c < std::max(a.classCount(), b.classCount()); c++)
	{
		const bool had = a.hasClass(c), has = b.hasClass(c);
		if ((!had && !has) || (had == has && a.record(c) == b.record(c)))
			continue;
		Change ch;
		ch.group = tr("Usecode");
		ch.classId = has ? c : -1;
		ch.what = tr("class %1 (%2)").arg(c).arg(has ? b.className(c) : a.className(c));
		ch.kind = !had ? Change::Added : !has ? Change::Removed : Change::Changed;
		QStringList names;
		if (has)
		{
			const QVector<Routine> x = had ? routines(a, c) : QVector<Routine>(), y = routines(b, c);
			for (int r = 0; r < y.size(); r++)
			{
				// A routine without an event goes by where it is, which may be all that is new.
				const QString name = y[r].name;
				if (r >= x.size())
					names << (had ? tr("%1 (new)").arg(name) : name);
				else if (x[r].code != y[r].code)
					names << name;
			}
			if (had && names.isEmpty())
				continue;	// only its calls point to where another class's routines went
		}
		ch.text = names.join(QStringLiteral(", "));
		out->append(ch);
	}
}

// ---- The rest ----

static void shapes(const World &before, const World &now, QVector<Change> *out)
{
	const Shapes &a = before.shapes(), &b = now.shapes();
	const bool pictures = a.shapeFile() != b.shapeFile();
	Flex x, y;
	if (pictures)
	{
		x.setData(a.shapeFile(), QString(), nullptr);
		y.setData(b.shapeFile(), QString(), nullptr);
	}
	for (int s = 0; s < 2048; s++)
	{
		Differences d;
		const TypeInfo &p = a.type(s), &q = b.type(s);
		d("x size", p.xSize, q.xSize)("y size", p.ySize, q.ySize)("z size", p.zSize, q.zSize)("weight", p.weight, q.weight)
			("volume", p.volume, q.volume)("worn at", p.equipType, q.equipType)("family", p.family, q.family)
			("animation type", p.animType, q.animType)("animation data", p.animData, q.animData)("animation speed", p.animSpeed, q.animSpeed);
		static const struct { const char *name; bool TypeInfo::*flag; } flags[] = {{"fixed", &TypeInfo::fixed}, {"solid", &TypeInfo::solid},
			{"sea", &TypeInfo::sea}, {"land", &TypeInfo::land}, {"occl", &TypeInfo::occl}, {"bag", &TypeInfo::bag},
			{"damaging", &TypeInfo::damaging}, {"noisy", &TypeInfo::noisy}, {"draw", &TypeInfo::draw}, {"ignore", &TypeInfo::ignore},
			{"roof", &TypeInfo::roof}, {"trans", &TypeInfo::trans}, {"editor", &TypeInfo::editor}, {"explode", &TypeInfo::explode},
			{"on top", &TypeInfo::unknown1}, {"unknown2", &TypeInfo::unknown2}};
		for (const auto &f : flags)
			d.say(p.*f.flag != q.*f.flag, (q.*f.flag ? tr("%1 on") : tr("%1 off")).arg(QLatin1String(f.name)));
		const bool drawn = pictures && x.record(s) != y.record(s), fresh = drawn && !x.size(s);
		d.say(drawn, fresh ? tr("%1 pictures").arg(b.frameCount(s)) : a.frameCount(s) == b.frameCount(s) ? tr("pictures changed")
			: tr("pictures changed, %1 → %2").arg(a.frameCount(s)).arg(b.frameCount(s)));
		if (d.none())
			continue;
		Change c;
		c.kind = fresh ? Change::Added : Change::Changed;
		c.group = tr("Shapes");
		const QString name = now.usecode().className(s);
		c.what = name.isEmpty() ? tr("shape %1").arg(s) : tr("shape %1 (%2)").arg(s).arg(name);
		c.text = d.text();
		c.shape = s;
		out->append(c);
	}
}

static void tables(const World &before, const World &now, QVector<Change> *out)
{
	auto add = [&](const QString &group, const QString &what, const Differences &d) {
		if (d.none())
			return;
		Change c;
		c.group = group;
		c.what = what;
		c.text = d.text();
		c.table = true;
		out->append(c);
	};
	const ExeTables &a = before.exeTables(), &b = now.exeTables();
	if (a.loaded() && b.loaded() && !ExeTables::sameOutside(a.file(), b.file()))
	{
		int bytes = std::abs(int(a.file().size() - b.file().size()));
		const QByteArray rest = ExeTables::withTablesOf(a.file(), b.file());
		for (int i = 0; i < std::min(rest.size(), b.file().size()); i++)
			bytes += rest[i] != b.file()[i];
		Change c;
		c.group = tr("U8.EXE");
		c.what = tr("the program itself");
		c.text = tr("%1 bytes that are not in its tables of statistics: not this editor's doing").arg(bytes);
		out->append(c);
	}
	auto called = [&](const char *name, int shape) {
		const QString s = QString::fromLatin1(name);
		return s.isEmpty() ? now.usecode().className(shape) : s;
	};
	for (int i = 0; i < std::min(a.weapons.size(), b.weapons.size()); i++)
	{
		const WeaponStats &p = a.weapons[i], &q = b.weapons[i];
		add(tr("Weapons"), called(ExeTables::weaponName(i), q.shape), Differences()("shape", p.shape, q.shape)("overlay", p.overlay, q.overlay)
			("damage", p.baseDamage, q.baseDamage)("damage modifier", p.damageModifier, q.damageModifier)
			("attack", p.dexAttack, q.dexAttack)("defence", p.dexDefend, q.dexDefend)("armour class", p.armourClass, q.armourClass)
			.bits("damage type", p.damageType, q.damageType));
	}
	for (int i = 0; i < std::min(a.armour.size(), b.armour.size()); i++)
	{
		Differences d;
		d("shape", a.armour[i].shape, b.armour[i].shape);
		for (int k = 0; k < std::min(a.armour[i].bonus.size(), b.armour[i].bonus.size()); k++)
			if (a.armour[i].bonus[k] != b.armour[i].bonus[k])
				d.say(true, tr("%1: %2 → %3").arg(k * 2).arg(a.armour[i].bonus[k]).arg(b.armour[i].bonus[k]));
		add(tr("Armour"), called(ExeTables::armourName(i), b.armour[i].shape), d);
	}
	for (int i = 0; i < std::min(a.monsters.size(), b.monsters.size()); i++)
	{
		const MonsterStats &p = a.monsters[i], &q = b.monsters[i];
		add(tr("Monsters"), called("", q.shape), Differences()("shape", p.shape, q.shape)("least hit points", p.minHp, q.minHp)
			("most hit points", p.maxHp, q.maxHp)("least dexterity", p.minDex, q.minDex)("most dexterity", p.maxDex, q.maxDex)
			("least damage", p.minDamage, q.minDamage)("most damage", p.maxDamage, q.maxDamage)("armour class", p.armourClass, q.armourClass)
			.bits("alignment", p.alignment, q.alignment).bits("damage type", p.damageType, q.damageType)
			.bits("defence type", p.defenseType, q.defenseType)("byte 8", p.unknown8, q.unknown8));
	}
}

static void characters(const World &before, const World &now, QVector<Change> *out)
{
	const QMap<int, Person> a = people(before), b = people(now);
	for (int n = 0; n < NpcDataFile::Count; n++)
	{
		Differences d;
		Change c;
		c.group = tr("Characters");
		const bool had = a.contains(n), has = b.contains(n);
		if (had && has)
		{
			const MapItem &p = before.map(a[n].map).items[a[n].item], &q = now.map(b[n].map).items[b[n].item];
			d("map", a[n].map, b[n].map)("shape", p.shape, q.shape)("frame", p.frame, q.frame);
			d.say(p.x != q.x || p.y != q.y || p.z != q.z, tr("moved from %1, %2, %3 to %4, %5, %6").arg(p.x).arg(p.y).arg(p.z).arg(q.x).arg(q.y).arg(q.z));
			d.say(lasting(p.flags) != lasting(q.flags), tr("flags %1 → %2").arg(flagNames(uint16_t(lasting(p.flags))), flagNames(uint16_t(lasting(q.flags)))));
		}
		else if (had || has)
			c.kind = has ? Change::Added : Change::Removed;
		if (before.hasNpcData() && now.hasNpcData())
		{
			const NpcStats p = before.npcStats(n), q = now.npcStats(n);
			d("strength", p.str, q.str)("dexterity", p.dex, q.dex)("intelligence", p.intelligence, q.intelligence)("hit points", p.hp, q.hp)
				("mana", p.mana, q.mana).bits("alignment", p.alignment, q.alignment).bits("flags at 27", p.flags1, q.flags1)
				.bits("flags at 47", p.flags2, q.flags2);
		}
		if (d.none() && had == has)
			continue;
		if (has)
		{
			c.map = b[n].map > 0 ? b[n].map : -1;
			c.item = c.map > 0 ? b[n].item : -1;
		}
		c.table = true;
		c.what = tr("%1 %2").arg(n).arg(now.usecode().className(NpcClassBase + n));
		c.text = d.text();
		out->append(c);
	}
}

static void flags(const World &before, const World &now, QVector<Change> *out)
{
	const QByteArray &a = before.flagBytes(), &b = now.flagBytes();
	if (a == b)
		return;
	QMap<QPair<int, int>, bool> known;
	for (const FlagUse &u : now.usecode().flagUses())
		known[{u.bit, u.width}] = true;
	QSet<int> told;
	auto add = [&](int bit, int width) {
		const int was = World::flagIn(a, bit, width), is = World::flagIn(b, bit, width);
		if (was == is)
			return;
		Change c;
		c.group = tr("Global flags");
		const GameNames::Flag named = now.gameNames()->flags.value({bit, width});
		c.what = named.name.isEmpty() ? tr("flag %1").arg(bit) : tr("flag %1 (%2)").arg(bit).arg(named.name);
		c.text = Differences()("value", was, is).text();
		c.flag = bit;
		out->append(c);
		for (int i = 0; i < width; i++)
			told.insert(bit + i);
	};
	for (auto k = known.cbegin(); k != known.cend(); ++k)
		add(k.key().first, k.key().second);
	for (int bit = 0; bit < World::FlagFileSize * 8; bit++)
		if (!told.contains(bit) && ((a[bit / 8] ^ b[bit / 8]) >> (bit % 8) & 1))
			add(bit, 1);
}

static void names(const World &before, const World &now, QVector<Change> *out)
{
	auto add = [&](const QString &what, const QString &text) {
		Change c;
		c.group = tr("Names and comments");
		c.what = what;
		c.text = text;
		out->append(c);
	};
	const GameNames &a = *before.gameNames(), &b = *now.gameNames();
	if (a != b)
		add(tr("names"), tr("%1 of maps, %2 of shapes, %3 of flags").arg(b.maps.size()).arg(b.shapes.size()).arg(b.flags.size()));
	if (before.ucNotes() != now.ucNotes())
		add(tr("usecode"), tr("names and comments in the usecode; %1 scenes").arg(now.ucNotes().scenes().size()));
}

static void voices(const World &before, const World &now, QVector<Change> *out)
{
	QStringList names = before.voiceFiles() + now.voiceFiles();
	names.removeDuplicates();
	names.sort();
	auto long_ = [](const QByteArray &sound) {
		return tr("%1 seconds").arg(double(Voices::samplesIn(sound)) / Voices::Rate, 0, 'f', 1);
	};
	for (const QString &name : names)
	{
		QVector<Voices::Phrase> a, b;
		if (before.voiceFile(name) == now.voiceFile(name))
			continue;
		if (!before.voiceFile(name).isNull())
			Voices::read(before.voiceFile(name), &a, nullptr);
		if (!now.voiceFile(name).isNull())
			Voices::read(now.voiceFile(name), &b, nullptr);
		auto add = [&](Change::Kind kind, const QByteArray &text, const QString &how) {
			const int shape = Voices::shapeOf(name);
			Change c;
			c.kind = kind;
			c.group = tr("Recordings");
			c.what = QStringLiteral("%1 (%2): %3").arg(name, shape == Voices::NoSpeaker ? tr("the Guardian") : now.usecode().className(shape),
				Language::fromCp437(text).trimmed());
			c.text = how;
			c.voice = name;
			c.said = text;
			out->append(c);
		};
		for (const Voices::Phrase &p : b)
		{
			const int at = Voices::indexOf(a, p.text);
			const QByteArray was = at < 0 ? QByteArray() : a[at].sound;
			if (was != p.sound && p.recorded())
				add(was.size() > 32 ? Change::Changed : Change::Added, p.text, was.size() > 32
					? tr("%1 → %2").arg(long_(was), long_(p.sound)) : long_(p.sound));
		}
		for (const Voices::Phrase &p : a)
			if (const int at = Voices::indexOf(b, p.text); p.recorded() && (at < 0 || !b[at].recorded()))
				add(Change::Removed, p.text, long_(p.sound));
	}
}

// Tunes, sound effects and films.
static void media(const World &before, const World &now, QVector<Change> *out)
{
	for (const QString &path : World::mediaPaths())
	{
		const QByteArray was = before.media(path), is = now.media(path);
		if (was == is)
			continue;
		auto add = [&](const QString &what, const QString &how) {
			Change c;
			c.kind = Change::Changed;
			c.group = path.endsWith(QLatin1String(".SKF")) ? tr("Films") : path.startsWith(QLatin1String("SOUND")) ? tr("Tunes and sounds")
				: path.endsWith(QLatin1String("ANIM.DAT")) || path.endsWith(QLatin1String("WPNOVLAY.DAT")) ? tr("Animations") : tr("Interface, letters and colours");
			c.what = what;
			c.text = how;
			out->append(c);
		};
		if (path.endsWith(QLatin1String("ANIM.DAT")))
		{
			Anims::All a, b;
			Anims::read(was, &a, nullptr);
			Anims::read(is, &b, nullptr);
			for (int k = 0; k < Anims::ShapeCount; k++)
				for (int n = 0; n < Anims::SetCount && a.value(k) != b.value(k); n++)
					if (const QByteArray x = a.value(k).value(n), y = b.value(k).value(n); x != y)
						add(Anims::name(n).isEmpty() ? tr("shape %1, animation %2").arg(k).arg(n) : tr("shape %1, animation %2 (%3)").arg(k).arg(n).arg(Anims::name(n)),
							x.isEmpty() ? tr("new") : y.isEmpty() ? tr("gone") : Anims::steps(x) != Anims::steps(y)
								? tr("steps %1 → %2").arg(Anims::steps(x)).arg(Anims::steps(y)) : tr("another"));
			continue;
		}
		static const QHash<QString, QString> wholes = {{"STATIC/GUMPAGE.DAT", tr("where the interface's pictures show things")},
			{"STATIC/U8MOUSE.SHP", tr("the mouse pointer")}, {"STATIC/U8PAL.PAL", tr("the game's colours")}, {"STATIC/XFORMPAL.DAT", tr("the see-through colours")},
			{"STATIC/ECREDITS.DAT", tr("the credits")}, {"STATIC/QUOTES.DAT", tr("the quotes")}};
		if (wholes.contains(path))
		{
			int bytes = 0;
			for (qsizetype i = 0; i < std::min(was.size(), is.size()); i++)
				bytes += was[i] != is[i];
			if (path.endsWith(QLatin1String(".PAL")))
				bytes = 0;
			for (int i = 0; path.endsWith(QLatin1String(".PAL")) && i < 256; i++)
				bytes += was.mid(4 + i * 3, 3) != is.mid(4 + i * 3, 3);
			add(wholes[path], path.endsWith(QLatin1String(".PAL")) ? (bytes == 1 ? tr("one colour") : tr("%1 colours").arg(bytes)) : tr("another"));
			continue;
		}
		Flex a, b;
		QString error;
		if (path.endsWith(QLatin1String(".SKF")) || !a.setData(was, path, &error) || !b.setData(is, path, &error))
		{
			add(path, path.endsWith(QLatin1String(".SKF")) ? tr("another film") : tr("another file"));
			continue;
		}
		static const QHash<QString, QString> parts = {{"STATIC/U8GUMPS.FLX", tr("the interface's picture %1")}, {"STATIC/U8FONTS.FLX", tr("font %1")},
			{"STATIC/WPNOVLAY.DAT", tr("where the Avatar holds weapons in animation %1")}};
		if (parts.contains(path))
		{
			for (int n = 0; n < std::max(a.count(), b.count()); n++)
				if ((n < a.count() ? a.record(n) : QByteArray()) != (n < b.count() ? b.record(n) : QByteArray()))
					add(parts[path].arg(n), tr("another"));
			continue;
		}
		const bool tunes = path.endsWith(QLatin1String("MUSIC.FLX"));
		const QStringList names = tunes ? Tunes::names(b.record(0)) : Effects::names(b.record(0));
		for (int n = 0; n < std::max(a.count(), b.count()); n++)
			if ((n < a.count() ? a.record(n) : QByteArray()) != (n < b.count() ? b.record(n) : QByteArray()))
			{
				const int number = tunes && n >= Tunes::AdLib && n < 2 * Tunes::AdLib ? n - Tunes::AdLib : n;
				add(tunes ? tr("tune %1 %2").arg(number).arg(names.value(number)) : tr("sound %1 %2").arg(number).arg(names.value(number)),
					number != n ? tr("another, for AdLib and Sound Blaster") : tunes ? tr("another, for the MT-32") : tr("another"));
			}
	}
}

// AVATAR.DAT. Its other bytes are the game's own.
static void avatar(const World &before, const World &now, QVector<Change> *out)
{
	const QByteArray &a = before.avatarData(), &b = now.avatarData();
	if (a == b)
		return;
	Change c;
	c.group = tr("Characters");
	c.what = tr("the Avatar's own data");
	QStringList how;
	auto name = [](const QByteArray &d) { return QString::fromLatin1(d.mid(World::AvatarName, World::AvatarNameBytes).split('\0').first()); };
	if (name(a) != name(b))
		how << tr("name %1 → %2").arg(name(a), name(b));
	const char *points[] = {QT_TRANSLATE_NOOP("Changes", "points of strength"), QT_TRANSLATE_NOOP("Changes", "points of intelligence"), QT_TRANSLATE_NOOP("Changes", "points of dexterity")};
	for (int i = 0; i < 3; i++)
		if (a.size() > i * 2 + 1 && b.size() > i * 2 + 1 && read16(a.constData() + i * 2) != read16(b.constData() + i * 2))
			how << tr("%1 %2 → %3").arg(tr(points[i])).arg(read16(a.constData() + i * 2)).arg(read16(b.constData() + i * 2));
	c.text = how.isEmpty() ? tr("another") : how.join(QStringLiteral(", "));
	out->append(c);
}

QVector<Change> between(const World &before, const World &now)
{
	QVector<Change> out;
	for (int m = 0; m < 256; m++)
		items(before, now, m, &out);
	characters(before, now, &out);
	for (int g = 0; g < std::max(before.globCount(), now.globCount()); g++)
	{
		const QByteArray a = before.globRecord(g), b = now.globRecord(g);
		if (a == b)
			continue;
		auto count = [](const QByteArray &r) { return r.size() < 2 ? 0 : int(read16(r.constData())); };
		Change c;
		c.kind = !count(a) ? Change::Added : !count(b) ? Change::Removed : Change::Changed;
		c.group = tr("Globs");
		c.what = tr("glob %1").arg(g);
		c.text = c.kind == Change::Changed && count(a) != count(b) ? tr("items %1 → %2").arg(count(a)).arg(count(b))
			: tr("%1 items").arg(std::max(count(a), count(b)) == count(b) ? count(b) : count(a));
		c.glob = g;
		out.append(c);
	}
	usecode(before, now, &out);
	shapes(before, now, &out);
	tables(before, now, &out);
	flags(before, now, &out);
	voices(before, now, &out);
	media(before, now, &out);
	avatar(before, now, &out);
	names(before, now, &out);
	return out;
}

bool find(const World &now, QVector<Change> *out, QString *error)
{
	World before;
	World::Recovered files;
	files.files = World::originals(now.dataDir(), now.saveSource());
	if (!before.load(now.dataDir(), now.saveSource(), error, files))
		return false;
	*out = between(before, now);
	return true;
}

}
