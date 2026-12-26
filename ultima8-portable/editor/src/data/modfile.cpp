#include "data/anims.h"
#include "data/modfile.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QSet>

#include <algorithm>
#include <functional>

#include "data/gamefiles.h"
#include "data/gametables.h"
#include "data/itemcache.h"
#include "data/language.h"
#include "data/uclink.h"
#include "data/ucpatch.h"
#include "data/voices.h"
#include "data/world.h"

namespace Mod
{

static QString tr(const char *text)
{
	return QCoreApplication::translate("Mod", text);
}

enum { ItemBytes = 16, Version = 2, ItemHash = 8 };

// What a file is made of, which says how two changes of it can be put together.
enum class Kind
{
	Items,		// a flex file of a map's items a record: item by item
	Records,	// a flex file: a record is one mod's or the other's
	Usecode,	// the same, and its calls must still lead to the same routines
	Bytes,		// bytes that keep their places
	Program,	// the same, but only in the one file they are known for
	Anims,		// ANIM.DAT: a shape's animations are one mod's or the other's
	Film,		// one mod's or the other's: its records are one after the other
	Types,		// TYPEFLAG.DAT: a flag or a number at a time
	Cache,		// ITEMCACH.DAT: made again from the maps, or one mod's
	Save,		// a saved game, of files
	Notes, Names	// the editor's own
};	// and the voices: SOUND/E80.FLX, a phrase at a time

struct Place
{
	const char *path;
	Kind kind;
};

// Every file a mod can have. A mod naming any other is refused: it could write anywhere.
static const Place places[] = {
	{"STATIC/FIXED.DAT", Kind::Items}, {"STATIC/GLOB.FLX", Kind::Records}, {"STATIC/TYPEFLAG.DAT", Kind::Types},
	{"STATIC/U8SHAPES.FLX", Kind::Records}, {"USECODE/EUSECODE.FLX", Kind::Usecode}, {"USECODE/FUSECODE.FLX", Kind::Usecode},
	{"SOUND/MUSIC.FLX", Kind::Records}, {"SOUND/SOUND.FLX", Kind::Records}, {"STATIC/EINTRO.SKF", Kind::Film}, {"STATIC/ENDGAME.SKF", Kind::Film},
	{"STATIC/ANIM.DAT", Kind::Anims}, {"STATIC/U8GUMPS.FLX", Kind::Records}, {"STATIC/GUMPAGE.DAT", Kind::Bytes}, {"STATIC/U8MOUSE.SHP", Kind::Film},
	{"STATIC/U8FONTS.FLX", Kind::Records}, {"STATIC/U8PAL.PAL", Kind::Bytes}, {"STATIC/XFORMPAL.DAT", Kind::Bytes}, {"STATIC/WPNOVLAY.DAT", Kind::Records},
	{"STATIC/ECREDITS.DAT", Kind::Film}, {"STATIC/QUOTES.DAT", Kind::Film},
	{"USECODE/GUSECODE.FLX", Kind::Usecode}, {"U8.EXE", Kind::Program},
	{"SAVEGAME/U8SAVE.000", Kind::Save}, {"USECODE/EUSECODE.notes.json", Kind::Notes}, {"u8edit-names.json", Kind::Names},
};
static const Place savePlaces[] = {
	{"NONFIXED.DAT", Kind::Items}, {"NPCDATA.DAT", Kind::Bytes}, {"ITEMCACH.DAT", Kind::Cache}, {"AVATAR.DAT", Kind::Bytes},
	{"FLAG.DAT", Kind::Bytes},
};

template <size_t N> static const Place *placeOf(const Place (&all)[N], const QString &path)
{
	for (const Place &p : all)
		if (path == QLatin1String(p.path))
			return &p;
	return nullptr;
}

// A voice file has no fixed name: one can be made for any shape.
static bool voicePlace(const QString &path)
{
	const QString name = Voices::nameOf(path);
	return !name.isEmpty() && name.size() <= 5 && path == Voices::fileName(name);
}

static bool flexKind(Kind k)
{
	return k == Kind::Items || k == Kind::Records || k == Kind::Usecode;
}

static QString hex(const QByteArray &bytes)
{
	return QString::fromLatin1(GameFiles::hash(bytes).toHex());
}

// ---- Differences ----

QByteArray edited(const QByteArray &from, const QVector<Edit> &edits, bool *ok)
{
	QByteArray out;
	qint64 at = 0;
	*ok = false;
	for (const Edit &e : edits)
	{
		if (e.at < at || e.take < 0 || qint64(e.at) + e.take > from.size())
			return QByteArray();
		out += from.mid(int(at), int(e.at - at));
		out += e.put;
		at = qint64(e.at) + e.take;
	}
	out += from.mid(int(at));
	*ok = true;
	return out;
}

// Of two files as long as each other: the bytes that are not the same, each run on its own.
static QVector<Edit> inPlace(const QByteArray &from, const QByteArray &to)
{
	QVector<Edit> out;
	for (int i = 0; i < from.size();)
	{
		int n = i;
		while (n < from.size() && from[n] != to[n])
			n++;
		if (n > i)
			out.append({i, n - i, to.mid(i, n - i)});
		i = n + 1;
	}
	return out;
}

QVector<Edit> difference(const QByteArray &from, const QByteArray &to)
{
	enum { Window = 8, Candidates = 32 };
	QVector<Edit> out;
	const char *a = from.constData(), *b = to.constData();
	// Where each eight bytes of from are.
	std::vector<std::pair<quint64, int>> places;
	auto window = [](const char *p) {
		return quint64(read32(p)) | quint64(read32(p + 4)) << 32;
	};
	for (int i = 0; i + Window <= from.size(); i++)
		places.push_back({window(a + i), i});
	std::sort(places.begin(), places.end());

	struct Part
	{
		int a0, a1, b0, b1;
	};
	std::vector<Part> parts = {{0, int(from.size()), 0, int(to.size())}};
	qint64 budget = 200000000;	// past it what is left goes in whole: right, only longer
	while (!parts.empty())
	{
		Part p = parts.back();
		parts.pop_back();
		while (p.a0 < p.a1 && p.b0 < p.b1 && a[p.a0] == b[p.b0])
			p.a0++, p.b0++;
		while (p.a0 < p.a1 && p.b0 < p.b1 && a[p.a1 - 1] == b[p.b1 - 1])
			p.a1--, p.b1--;
		if (p.a0 == p.a1 && p.b0 == p.b1)
			continue;
		// The longest stretch both have; then what is before it and after it.
		int bestA = 0, bestB = 0, best = 0;
		for (int j = p.b0; j + Window <= p.b1 && p.a1 - p.a0 >= Window && budget > 0;)
		{
			auto c = std::lower_bound(places.begin(), places.end(), std::make_pair(window(b + j), p.a0));
			int longest = 0;
			for (int n = 0; n < Candidates && c != places.end() && c->first == window(b + j) && c->second + Window <= p.a1; n++, ++c)
			{
				int len = Window;
				while (c->second + len < p.a1 && j + len < p.b1 && a[c->second + len] == b[j + len])
					len++;
				budget -= len;
				longest = std::max(longest, len);
				if (len > best)
				{
					best = len;
					bestA = c->second;
					bestB = j;
				}
			}
			budget--;
			j += 1 + longest / 2;
		}
		if (!best)
		{
			out.append({p.a0, p.a1 - p.a0, to.mid(p.b0, p.b1 - p.b0)});
			continue;
		}
		while (bestA > p.a0 && bestB > p.b0 && a[bestA - 1] == b[bestB - 1])
			bestA--, bestB--, best++;
		parts.push_back({p.a0, bestA, p.b0, bestB});
		parts.push_back({bestA + best, p.a1, bestB + best, p.b1});
	}
	std::sort(out.begin(), out.end(), [](const Edit &x, const Edit &y) { return x.at < y.at; });
	return out;
}

// Of a map's items: whole items, by the longest run of items both have in the same order.
static QVector<Edit> itemDifference(const QByteArray &from, const QByteArray &to)
{
	if (from.size() % ItemBytes || to.size() % ItemBytes)
		return difference(from, to);
	auto same = [&](int i, int j) {
		return memcmp(from.constData() + i * ItemBytes, to.constData() + j * ItemBytes, ItemBytes) == 0;
	};
	int a0 = 0, b0 = 0, a1 = int(from.size() / ItemBytes), b1 = int(to.size() / ItemBytes);
	while (a0 < a1 && b0 < b1 && same(a0, b0))
		a0++, b0++;
	while (a0 < a1 && b0 < b1 && same(a1 - 1, b1 - 1))
		a1--, b1--;
	QVector<Edit> out;
	auto put = [&](int i, int n, int j, int m) {
		if (n == m)		// changed where they are: an edit each, so that another mod can change the next one
			for (int k = 0; k < n; k++)
				out.append({(i + k) * ItemBytes, ItemBytes, to.mid((j + k) * ItemBytes, ItemBytes)});
		else
			out.append({i * ItemBytes, n * ItemBytes, to.mid(j * ItemBytes, m * ItemBytes)});
	};
	const int n = a1 - a0, m = b1 - b0;
	if (qint64(n) * m > 60000000)
	{
		put(a0, n, b0, m);
		return out;
	}
	// length[i][j]: the most of from's items from i on that to has from j on.
	std::vector<uint16_t> length(size_t(n + 1) * size_t(m + 1), 0);
	auto at = [&](int i, int j) -> uint16_t & { return length[size_t(i) * size_t(m + 1) + size_t(j)]; };
	for (int i = n - 1; i >= 0; i--)
		for (int j = m - 1; j >= 0; j--)
			at(i, j) = same(a0 + i, b0 + j) ? uint16_t(at(i + 1, j + 1) + 1) : std::max(at(i + 1, j), at(i, j + 1));
	int i = 0, j = 0;
	while (i < n || j < m)
	{
		const int i0 = i, j0 = j;
		while ((i < n || j < m) && !(i < n && j < m && same(a0 + i, b0 + j)))
			if (j == m || (i < n && at(i + 1, j) >= at(i, j + 1)))
				i++;
			else
				j++;
		if (i > i0 || j > j0)
			put(a0 + i0, i - i0, b0 + j0, j - j0);
		while (i < n && j < m && same(a0 + i, b0 + j))
			i++, j++;
	}
	return out;
}

// ---- Two changes in one ----

// Items on the map, each with all it holds, one after another.
static QVector<QByteArray> standing(const QByteArray &items)
{
	QVector<QByteArray> out;
	for (int at = 0; at < items.size(); at += ItemBytes)
		if (out.isEmpty() || !(read16(items.constData() + at + 8) & FlagContained))
			out << items.mid(at, ItemBytes);
		else
			out.last() += items.mid(at, ItemBytes);
	return out;
}

QByteArray mergeItems(const QByteArray &base, const QByteArray &one, const QByteArray &other)
{
	if (base.size() % ItemBytes || one.size() % ItemBytes || other.size() % ItemBytes)
		return QByteArray();
	// What is in a container comes right after it, marked as contained: a change that begins or ends among
	// such items hangs on the ones before it.
	auto contained = [](const QByteArray &b, qint64 at) { return at < b.size() && (read16(b.constData() + at + 8) & FlagContained); };
	auto shape = [](const QByteArray &b, qint64 at) { return read16(b.constData() + at + 5); };
	auto keeps = [&](const Edit &e) {	// the same items, changed
		if (e.take != e.put.size())
			return false;
		for (int i = 0; i < e.take; i += ItemBytes)
			if (shape(base, e.at + i) != shape(e.put, i) || contained(base, e.at + i) != contained(e.put, i))
				return false;
		return true;
	};
	auto whole = [&](const Edit &e) {	// items on the map with all they hold
		return !contained(e.put, 0) && !contained(base, e.at) && !contained(base, qint64(e.at) + e.take);
	};
	QVector<Edit> all;
	const QVector<Edit> a = itemDifference(base, one), b = itemDifference(base, other);
	int i = 0, j = 0;
	while (i < a.size() || j < b.size())
	{
		if (i == a.size() || j == b.size())
		{
			all.append(i == a.size() ? b[j++] : a[i++]);
			continue;
		}
		const Edit &x = a[i], &y = b[j];
		if (x.at == y.at && x.take == y.take && x.put == y.put)
		{
			all.append(x);
			i++, j++;
			continue;
		}
		if (x.at == y.at && !x.take && !y.take)
		{
			// Both put items in at one place. What goes in the container before comes first.
			if (!whole(x) && !whole(y))
				return QByteArray();
			if (whole(x) && whole(y))
			{
				// What both put there is one thing: an older version of the same mod, or the mod itself, is on already.
				QVector<QByteArray> there = standing(x.put);
				QByteArray more;
				int shared = 0;
				for (const QByteArray &item : standing(y.put))
					if (there.removeOne(item))
						shared++;
					else
						more += item;
				// Two worlds of their own on a map that had nothing.
				if (base.isEmpty() && !shared)
					return QByteArray();
				all.append(Edit{x.at, 0, x.put + more});
			}
			else
				all.append(whole(x) ? Edit{x.at, 0, y.put + x.put} : Edit{x.at, 0, x.put + y.put});
			i++, j++;
			continue;
		}
		const bool xFirst = x.at < y.at || (x.at == y.at && !x.take);
		const Edit &first = xFirst ? x : y, &second = xFirst ? y : x;
		const int end = first.at + first.take;
		if (end > second.at)
			return QByteArray();
		if (end == second.at && !keeps(first) && !keeps(second) && !whole(second))
			return QByteArray();
		all.append(first);
		(xFirst ? i : j)++;
	}
	bool ok = false;
	const QByteArray out = edited(base, all, &ok);
	return !ok ? QByteArray() : out.isNull() ? QByteArray("") : out;
}

static QByteArray mergeBytes(const QByteArray &base, const QByteArray &one, const QByteArray &other)
{
	if (base.size() != one.size() || base.size() != other.size())
		return QByteArray();
	QByteArray out = one;
	for (int i = 0; i < base.size(); i++)
		if (other[i] != base[i])
		{
			if (one[i] != base[i] && one[i] != other[i])
				return QByteArray();
			out[i] = other[i];
		}
	return out;
}

// TYPEFLAG.DAT, 8 bytes a shape: 12 flags, 8 numbers of 4 bits, 4 flags, and two bytes (item/type.h).
static QByteArray mergeTypes(const QByteArray &base, const QByteArray &one, const QByteArray &other)
{
	if (base.size() != one.size() || base.size() != other.size())
		return QByteArray();
	static const uint8_t numbers[8] = {0, 0xf0, 0xff, 0xff, 0xff, 0x0f, 0xff, 0xff};	// the bits that are not flags
	QByteArray out = one;
	for (int i = 0; i < base.size(); i++)
	{
		const uint8_t b = uint8_t(base[i]), x = uint8_t(one[i]), y = uint8_t(other[i]);
		uint8_t mine = 0;	// the bits to take from other
		for (int bit = 0; bit < 8; bit++)
		{
			const uint8_t unit = !(numbers[i % 8] >> bit & 1) ? uint8_t(1 << bit) : i % 8 >= 6 ? 0xff : bit < 4 ? 0x0f : 0xf0;
			if (!((b ^ y) & unit))
				continue;
			if (((b ^ x) & unit) && ((x ^ y) & unit))
				return QByteArray();
			mine |= unit;
		}
		out[i] = char((x & ~mine) | (y & mine));
	}
	return out;
}

// ---- A change in the file ----

static QByteArray itemHashes(const QByteArray &items)
{
	QByteArray out;
	for (int i = 0; i + ItemBytes <= items.size(); i += ItemBytes)
		out += GameFiles::hash(items.mid(i, ItemBytes)).left(ItemHash);
	return out;
}

static QJsonObject changeToJson(const QByteArray &was, const QByteArray &is, Kind kind)
{
	const QVector<Edit> edits = kind == Kind::Items ? itemDifference(was, is) : was.size() == is.size() ? inPlace(was, is) : difference(was, is);
	QJsonArray list;
	for (const Edit &e : edits)
	{
		QJsonArray one{e.at, e.take, QString::fromLatin1(e.put.toBase64())};
		if (kind == Kind::Items && e.at % ItemBytes == 0 && e.take % ItemBytes == 0)
			one.append(QString::fromLatin1(itemHashes(was.mid(e.at, e.take)).toBase64()));
		else if ((kind == Kind::Bytes || kind == Kind::Types) && was.size() == is.size())
			one.append(QString::fromLatin1(was.mid(e.at, e.take).toBase64()));
		list.append(one);
	}
	return {{"was", hex(was)}, {"is", hex(is)}, {"edits", list}};
}

enum class Outcome { Done, There, Clash, OtherGame, Damaged };

// A change made where the original is not known, by what the mod says was there: each item taken out is
// looked for, wherever it is now, and bytes that keep their places must be as they were.
static Outcome byContent(const QJsonObject &o, const QByteArray &now, Kind kind, QByteArray *out)
{
	const QJsonArray edits = o["edits"].toArray();
	for (const QJsonValue &v : edits)
		if (v.toArray().size() < 4)
			return Outcome::OtherGame;
	*out = now;
	bool any = false;
	auto part = [](const QJsonValue &e, int n) { return QByteArray::fromBase64(e.toArray()[n].toString().toLatin1()); };
	if (kind == Kind::Bytes || kind == Kind::Types)
	{
		QByteArray base = now, made = now;
		for (const QJsonValue &v : edits)
		{
			const int at = v.toArray()[0].toInt(-1);
			const QByteArray put = part(v, 2), had = part(v, 3);
			if (at < 0 || put.size() != had.size() || qint64(at) + put.size() > now.size())
				return Outcome::OtherGame;
			if (now.mid(at, int(put.size())) == put)
				continue;
			base.replace(at, had.size(), had);
			made.replace(at, put.size(), put);
			any = true;
		}
		if (!any)
			return Outcome::There;
		*out = kind == Kind::Types ? mergeTypes(base, now, made) : mergeBytes(base, now, made);
		return out->isNull() ? Outcome::Clash : *out == now ? Outcome::There : Outcome::Done;
	}
	if (kind != Kind::Items || now.size() % ItemBytes)
		return Outcome::OtherGame;
	auto contained = [](const QByteArray &b, int at) { return at < b.size() && (read16(b.constData() + at + 8) & FlagContained); };
	for (const QJsonValue &v : edits)
	{
		const QByteArray put = part(v, 2), had = part(v, 3);
		if (put.size() % ItemBytes || had.size() % ItemHash)
			return Outcome::Damaged;
		QByteArray hashes = itemHashes(*out);
		auto find = [&](const QByteArray &hash) {
			for (int at = 0; at < hashes.size(); at += ItemHash)
				if (hashes.mid(at, ItemHash) == hash)
					return at / ItemHash * ItemBytes;
			return -1;
		};
		QVector<int> at;
		for (int i = 0; i < had.size(); i += ItemHash)
			at << find(had.mid(i, ItemHash));
		if (at.contains(-1) || had.isEmpty())
		{
			bool there = !put.isEmpty() || !had.isEmpty();
			const QByteArray wanted = itemHashes(put);
			for (int i = 0; i < wanted.size(); i += ItemHash)
				there = there && find(wanted.mid(i, ItemHash)) >= 0;
			if (there && std::all_of(at.begin(), at.end(), [](int a) { return a < 0; }))
				continue;
			if (!had.isEmpty())
				return Outcome::Clash;
		}
		any = true;
		if (had.isEmpty())
		{
			if (contained(put, 0))	// it went in a container, which one is not known
				return Outcome::OtherGame;
			*out += put;
			continue;
		}
		// Items that hold others, or are held, only where they stay in their places.
		if (put.size() / ItemBytes != at.size())
			for (int a : at)
				if (contained(*out, a) || contained(*out, a + ItemBytes))
					return Outcome::OtherGame;
		if (put.size() / ItemBytes > at.size() && contained(put, int(at.size()) * ItemBytes))
			return Outcome::OtherGame;
		QVector<int> gone;
		for (int i = 0; i < at.size(); i++)
			if ((i + 1) * ItemBytes <= put.size())
				out->replace(at[i], ItemBytes, put.mid(i * ItemBytes, ItemBytes));
			else
				gone << at[i];
		*out += put.mid(int(at.size()) * ItemBytes);
		std::sort(gone.begin(), gone.end(), std::greater<int>());
		for (int a : gone)
			out->remove(a, ItemBytes);
	}
	return any ? Outcome::Done : Outcome::There;
}

// The bytes there now with the change made. original: as the game was sold, when it is known.
static Outcome change(const QJsonObject &o, const QByteArray &now, const QByteArray &original, Kind kind, QByteArray *out)
{
	const QString is = o["is"].toString(), was = o["was"].toString();
	if (hex(now) == is)
		return Outcome::There;
	const bool straight = hex(now) == was;
	const QByteArray base = straight ? now : original;
	if (!straight && hex(original) != was)
		return byContent(o, now, kind, out);
	QVector<Edit> edits;
	for (const QJsonValue &v : o["edits"].toArray())
	{
		const QJsonArray e = v.toArray();
		edits.append({e[0].toInt(-1), e[1].toInt(-1), QByteArray::fromBase64(e[2].toString().toLatin1())});
	}
	bool ok = false;
	const QByteArray made = edited(base, edits, &ok);
	if (!ok || hex(made) != is)
		return Outcome::Damaged;
	if (straight)
		*out = made;
	else
	{
		*out = kind == Kind::Items ? mergeItems(base, now, made) : kind == Kind::Types ? mergeTypes(base, now, made)
			: kind == Kind::Bytes || kind == Kind::Program ? mergeBytes(base, now, made) : QByteArray();
		if (out->isNull())
			return Outcome::Clash;
	}
	return Outcome::Done;
}

// ---- Usecode ----

// The routines of other classes a class calls or starts.
static QMap<int, QSet<int>> calls(const QByteArray &record, int self)
{
	QMap<int, QSet<int>> out;
	for (const Uclink::Reference &r : Uclink::references(record))
		if (r.classId != self)
			out[r.classId].insert(r.offset);
	return out;
}

// ---- Flex files ----

static QVector<QByteArray> recordsOf(const QByteArray &file, bool *ok)
{
	QVector<QByteArray> out;
	Flex f;
	*ok = f.setData(file, QString(), nullptr);
	for (int i = 0; *ok && i < f.count(); i++)
		out << f.record(i);
	return out;
}

static QByteArray rebuilt(const QByteArray &file, const QVector<QByteArray> &records, Kind kind, QString *error)
{
	if (kind != Kind::Usecode)
		return buildFlex(file, records, file.size() >= 0x60 && read32(file.constData() + 0x5c) == uint32_t(file.size()));
	// Its first two records are not classes: they keep their places, at its end.
	QByteArray out = file;
	QHash<int, QByteArray> classes;
	for (int i = 0; i < records.size(); i++)
		if (i >= 2)
			classes.insert(i - 2, records[i]);
		else if (records[i].size() == int(read32(file.constData() + 0x80 + i * 8 + 4)))
			out.replace(int(read32(file.constData() + 0x80 + i * 8)), records[i].size(), records[i]);
		else
		{
			*error = tr("The table of usecode classes has another size.");
			return QByteArray();
		}
	return Language::replaceUsecodeClasses(out, classes, error);
}

// What a record is, for the user.
static QString recordName(const QString &path, int n, const World &w)
{
	if (path.endsWith(QLatin1String("FIXED.DAT")))
		return path.startsWith(QLatin1String("STATIC")) ? tr("map %1's fixed items").arg(n)
			: n ? tr("map %1's movable items").arg(n) : tr("the characters' places");
	if (path.endsWith(QLatin1String("GLOB.FLX")))
		return tr("glob %1").arg(n);
	if (path.endsWith(QLatin1String("U8SHAPES.FLX")))
		return tr("shape %1's pictures").arg(n);
	static const QHash<QString, QString> records = {{"SOUND/MUSIC.FLX", tr("tune %1")}, {"SOUND/SOUND.FLX", tr("sound %1")},
		{"STATIC/ANIM.DAT", tr("shape %1's animations")}, {"STATIC/U8GUMPS.FLX", tr("the interface's picture %1")},
		{"STATIC/U8FONTS.FLX", tr("font %1")}, {"STATIC/WPNOVLAY.DAT", tr("where the Avatar holds weapons in animation %1")}};
	if (records.contains(path))
		return records[path].arg(path == QLatin1String("SOUND/MUSIC.FLX") && n >= 128 && n < 256 ? n - 128 : n);
	if (n < 2)
		return tr("the list of usecode classes");
	const QString name = w.usecode().className(n - 2);
	return name.isEmpty() ? tr("usecode class %1").arg(n - 2) : tr("usecode class %1 (%2)").arg(n - 2).arg(name);
}

static QString fileName(const QString &path)
{
	static const QHash<QString, QString> names = {
		{"STATIC/TYPEFLAG.DAT", tr("shapes' sizes and flags")}, {"U8.EXE", tr("weapon, armour and monster statistics")},
		{"NPCDATA.DAT", tr("characters' statistics")}, {"ITEMCACH.DAT", tr("characters and what they carry")},
		{"STATIC/GUMPAGE.DAT", tr("where the interface's pictures show things")}, {"STATIC/U8MOUSE.SHP", tr("the mouse pointer")},
		{"STATIC/U8PAL.PAL", tr("the game's colours")}, {"STATIC/XFORMPAL.DAT", tr("the see-through colours")},
		{"STATIC/ECREDITS.DAT", tr("the credits")}, {"STATIC/QUOTES.DAT", tr("the quotes")},
		{"FLAG.DAT", tr("global flags")}, {"AVATAR.DAT", tr("the Avatar's own data")},
		{"USECODE/EUSECODE.notes.json", tr("names and comments given to the usecode, and scenes")},
		{"u8edit-names.json", tr("names of maps, shapes and flags")}};
	return names.value(path, path);
}

// ---- The open game ----

static QString whole(const QString &path)
{
	const QString real = QFileInfo(path).canonicalFilePath();
	return real.isEmpty() ? path : real;
}

static QByteArray onDisk(const QString &path)
{
	QFile f(path);
	return !path.isEmpty() && f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

struct Game
{
	const World &w;
	QHash<QString, QByteArray> unsaved, originals;

	explicit Game(const World &world) : w(world) {}
	bool look(bool strict, QString *error)
	{
		World::Prepared p;
		if (!w.prepare(&p, strict, error))
			return false;
		for (const auto &f : p.files)
			unsaved.insert(f.path, f.bytes);
		originals = World::originals(w.dataDir(), path(QStringLiteral("SAVEGAME/U8SAVE.000")));
		return true;
	}
	// As the world has it, so that World::load knows the file by it.
	QString path(const QString &of) const
	{
		const QString p = World::filePath(w.dataDir(), of);
		return !w.saveSource().isEmpty() && whole(p) == whole(w.saveSource()) ? w.saveSource() : p;
	}
	QByteArray now(const QString &p) const { return unsaved.contains(p) ? unsaved.value(p) : onDisk(p); }
	QByteArray original(const QString &p) const { return originals.contains(p) ? originals.value(p) : onDisk(p); }
};

static bool saveFiles(const QByteArray &bytes, QVector<QPair<QString, QByteArray>> *out)
{
	SaveFile s;
	GameFiles::Instead one{{QStringLiteral("save"), bytes}};
	GameFiles files(one);
	if (bytes.isNull() || !s.load(QStringLiteral("save"), nullptr))
		return false;
	*out = s.files();
	return true;
}

static QByteArray inSave(const QVector<QPair<QString, QByteArray>> &files, const QString &name)
{
	for (const auto &f : files)
		if (f.first.compare(name, Qt::CaseInsensitive) == 0)
			return f.second;
	// The game takes a FLAG.DAT that is not there for one of zeros.
	return name == QLatin1String("FLAG.DAT") ? QByteArray(World::FlagFileSize, '\0') : QByteArray();
}

// Whether the characters, and what they have, are in the same slots with the same in them. Then the caches
// differ only in the map that was loaded, which is made again from the maps' records.
static bool sameCharacters(const ItemCacheFile &a, const ItemCacheFile &b, const Shapes &shapes)
{
	const int passing = FlagInDisplayList | FlagInNpcList | FlagGumpOpen | FlagEthereal | FlagFastArea | FlagHasGump;
	QSet<int> seen;
	std::vector<int> look;
	for (int n = 1; n < ItemCacheFile::Npcs; n++)
		look.push_back(n);
	const int npcs = int(look.size());
	for (size_t k = 0; k < look.size(); k++)
	{
		const int r = look[k];
		if (seen.contains(r))
			continue;
		seen.insert(r);
		MapItem x = a.slot(r), y = b.slot(r);
		const int out = int(k) < npcs ? passing | FlagContained : passing;
		x.flags &= ~out;
		y.flags &= ~out;
		x.next = y.next = 0;
		if (int(k) < npcs && x.z >= ItemCacheFile::ZGone - 1 && y.z >= ItemCacheFile::ZGone - 1 && !a.slotFree(r) && !b.slotFree(r))
			x.z = y.z;	// what loading a map does to one that is nowhere
		if (a.slotFree(r) && b.slotFree(r))
			continue;
		const std::vector<int> held = a.contents(r, shapes);
		if (!x.sameRecord(y) || held != b.contents(r, shapes))
			return false;
		look.insert(look.end(), held.begin(), held.end());
	}
	return true;
}

// The items of the map a saved game was made on are in its item cache, which is what counts: until the
// editor writes that map, NONFIXED.DAT has them as they were earlier, and afterwards in another order.
struct Loaded
{
	int map = -1;
	QByteArray sold;	// its movable items as the cache of the original has them
	QByteArray stale;	// what the original's NONFIXED.DAT says
};

static Loaded loadedMap(const World &w, const QString &save, const QHash<QString, QByteArray> &originals,
	const QVector<QPair<QString, QByteArray>> &first)
{
	Loaded out;
	ItemCacheFile cache;
	Flex n;
	World o;
	World::Recovered files;
	files.files = originals;
	if (cache.parse(inSave(first, QStringLiteral("ITEMCACH.DAT"))) && cache.mapIn() > 0
		&& n.setData(inSave(first, QStringLiteral("NONFIXED.DAT")), QString(), nullptr) && o.load(w.dataDir(), save, nullptr, files))
	{
		out.map = cache.mapIn();
		out.sold = o.mapRecord(out.map, MapItem::NonFixed);
		out.stale = n.record(out.map);
	}
	return out;
}

// The items of now with those base has too in base's order, and a changed one in the place it had there.
static QByteArray inOrderOf(const QByteArray &base, const QByteArray &now)
{
	const int passing = FlagInDisplayList | FlagInNpcList | FlagGumpOpen | FlagEthereal | FlagFastArea | FlagHasGump;
	auto trees = [](const QByteArray &records) {	// each item on the map with what it holds
		QVector<QByteArray> out;
		for (int i = 0; i + ItemBytes <= records.size(); i += ItemBytes)
		{
			if (out.isEmpty() || !(read16(records.constData() + i + 8) & FlagContained))
				out << QByteArray();
			out.last() += records.mid(i, ItemBytes);
		}
		return out;
	};
	auto plain = [&](QByteArray tree) {
		for (int i = 0; i < tree.size(); i += ItemBytes)
		{
			const int flags = read16(tree.constData() + i + 8) & ~passing;
			tree[i + 8] = char(flags & 0xff);
			tree[i + 9] = char(flags >> 8);
			tree[i + 14] = tree[i + 15] = 0;
		}
		return tree;
	};
	const QVector<QByteArray> want = trees(base);
	QHash<QByteArray, int> had;
	for (const QByteArray &t : want)
		had[plain(t)]++;
	QVector<QByteArray> fresh;	// what base has not
	QHash<QByteArray, int> same;
	for (const QByteArray &t : trees(now))
	{
		int &n = had[plain(t)];
		if (n > 0)
		{
			n--;
			same[plain(t)]++;
		}
		else
			fresh << t;
	}
	QByteArray out("");
	for (const QByteArray &t : want)
	{
		int &n = same[plain(t)];
		if (n > 0)
		{
			n--;
			out += t;
			continue;
		}
		int best = -1, least = 0;
		for (int i = 0; i < fresh.size(); i++)
		{
			const char *a = t.constData(), *b = fresh[i].constData();
			if (read16(a + 5) != read16(b + 5))
				continue;
			const int far = std::abs(read16(a) - read16(b)) + std::abs(read16(a + 2) - read16(b + 2)) + std::abs(uint8_t(a[4]) - uint8_t(b[4]));
			if (far <= 2048 && (best < 0 || far < least))
			{
				best = i;
				least = far;
			}
		}
		if (best >= 0)
			out += fresh.takeAt(best);
	}
	for (const QByteArray &t : fresh)
		out += t;
	return out;
}

static QByteArray inOrder(const Loaded &l, const QByteArray &record)
{
	return record == l.stale ? l.sold : inOrderOf(l.sold, record);
}

// ---- Making ----

// The file's changes, or an empty object when there are none.
static QJsonObject fileChanges(const QString &path, Kind kind, const QByteArray &was, const QByteArray &is, QString *error,
	const std::function<Loaded()> &loaded = nullptr)
{
	QJsonObject o{{"path", path}};
	if (was == is)
		return {};
	if (kind == Kind::Anims)
	{
		const QByteArray a = Anims::asFlex(was, error), b = Anims::asFlex(is, error);
		return a.isEmpty() || b.isEmpty() ? QJsonObject() : fileChanges(path, Kind::Records, a, b, error);
	}
	if (!flexKind(kind))
	{
		o["change"] = changeToJson(was, is, kind);
		return o;
	}
	bool ok = false, ok2 = false;
	QVector<QByteArray> a = recordsOf(was, &ok), b = recordsOf(is, &ok2);
	if (ok && ok2 && loaded)
		if (const Loaded l = loaded(); l.map > 0 && l.map < a.size() && l.map < b.size() && a[l.map] != b[l.map])
		{
			b[l.map] = inOrder(l, b[l.map]);
			a[l.map] = l.sold;
		}
	if (!ok || !ok2 || b.size() < a.size())
	{
		*error = tr("%1 cannot be compared with its original.").arg(path);
		return {};
	}
	QJsonArray records;
	if (kind == Kind::Usecode)
	{
		// The classes the game had: what changed in their routines. That one's calls moved is no change.
		QJsonObject classes;
		const QVector<QByteArray> was = a;
		for (int n = 2; n < a.size(); n++)
		{
			if (a[n] == b[n] || a[n].isEmpty() || b[n].isEmpty())
				continue;
			const QJsonObject patch = Ucpatch::make(n - 2, was, b);
			if (patch.isEmpty())
				continue;
			if (!patch["patches"].toArray().isEmpty() || patch.contains("added"))
				classes[QString::number(n - 2)] = patch;
			a[1].replace((n - 2) * 13, 13, Ucpatch::row(patch, a[1].mid((n - 2) * 13, 13)));
			a[n] = b[n];
		}
		if (!classes.isEmpty())
			o["classes"] = classes;
	}
	for (int n = 0; n < b.size(); n++)
	{
		if (a.value(n) == b[n])
			continue;
		QJsonObject r = changeToJson(a.value(n), b[n], kind);
		r["n"] = n;
		if (kind == Kind::Usecode && n >= 2)
		{
			QJsonObject to;
			const auto made = calls(b[n], n - 2);
			for (auto c = made.cbegin(); c != made.cend(); ++c)
			{
				const QVector<int> starts = Uclink::routines(b.value(c.key() + 2));
				QJsonObject at;
				for (int offset : c.value())
					at[QString::number(offset)] = int(starts.indexOf(offset));
				to[QString::number(c.key())] = at;
			}
			if (!to.isEmpty())
				r["calls"] = to;
		}
		records.append(r);
	}
	if (records.isEmpty() && !o.contains("classes"))
		return {};
	if (!records.isEmpty())
		o["records"] = records;
	o["count"] = int(b.size());
	return o;
}

// The changes of another language's usecode that are not the English one's too.
static QJsonObject without(QJsonObject o, const QJsonObject &english)
{
	// The texts around a change are not part of it.
	auto plain = [](QJsonObject patch) {
		QJsonArray routines;
		for (const QJsonValue &v : patch["patches"].toArray())
		{
			QJsonObject r = v.toObject();
			r.remove("texts");
			r.remove("code");
			routines.append(r);
		}
		patch["patches"] = routines;
		return patch;
	};
	QJsonObject classes = o["classes"].toObject();
	const QJsonObject other = english["classes"].toObject();
	for (const QString &c : classes.keys())
	{
		if (!other.contains(c))
			continue;
		QJsonObject patch = classes[c].toObject();
		const QJsonArray theirs = plain(other[c].toObject())["patches"].toArray();
		if (patch["added"] == other[c].toObject()["added"])
			patch.remove("added");
		QJsonArray routines;
		for (const QJsonValue &v : patch["patches"].toArray())
			if (!theirs.contains(plain({{"patches", QJsonArray{v}}})["patches"].toArray()[0]))
				routines.append(v);
		patch["patches"] = routines;
		if (routines.isEmpty() && !patch.contains("added"))
			classes.remove(c);
		else
			classes[c] = patch;
	}
	o.remove("classes");
	if (!classes.isEmpty())
		o["classes"] = classes;
	QJsonArray records;
	for (const QJsonValue &r : o["records"].toArray())
		if (!english["records"].toArray().contains(r))
			records.append(r);
	o.remove("records");
	if (!records.isEmpty())
		o["records"] = records;
	return classes.isEmpty() && records.isEmpty() ? QJsonObject() : o;
}

// ---- Voices ----

static QHash<QByteArray, QByteArray> recordings(const QVector<Voices::Phrase> &phrases)
{
	QHash<QByteArray, QByteArray> out;
	for (const Voices::Phrase &p : phrases)
		if (p.recorded() && !out.contains(p.said()))
			out.insert(p.said(), p.sound);
	return out;
}

// What was said with each recording that is not the same: by its text, so that it does not matter which
// others a copy has, or in what order.
static QJsonObject voiceChanges(const QString &path, const QByteArray &was, const QByteArray &is, QString *error)
{
	QVector<Voices::Phrase> before, after;
	if (was == is)
		return {};
	if ((!was.isNull() && !Voices::read(was, &before, error)) || !Voices::read(is, &after, error))
		return {};
	const QHash<QByteArray, QByteArray> a = recordings(before), b = recordings(after);
	QJsonArray list;
	auto add = [&](const QByteArray &text, const QByteArray &said) {
		QJsonObject o{{"text", QString::fromLatin1(text)}};
		if (a.contains(said))
			o["was"] = hex(a[said]);
		if (b.contains(said))
			o["sound"] = QString::fromLatin1(b[said].toBase64());
		list.append(o);
	};
	QSet<QByteArray> told;
	for (const Voices::Phrase &p : after)
		if (p.recorded() && !told.contains(p.said()) && a.value(p.said()) != p.sound)
		{
			told.insert(p.said());
			add(p.text, p.said());
		}
	for (const Voices::Phrase &p : before)
		if (p.recorded() && !told.contains(p.said()) && !b.contains(p.said()))
		{
			told.insert(p.said());
			add(p.text, p.said());
		}
	return list.isEmpty() ? QJsonObject() : QJsonObject{{"path", path}, {"voices", list}};
}

// Ultima VIII 2.13, English, as it is sold: what tells a file apart that something else than this editor changed.
static const QHash<QString, QByteArray> &sold()
{
	static const QHash<QString, QByteArray> table = {
		{"STATIC/FIXED.DAT", "2ef821057eab275042818f984ff83e0d5e7680b5c035fd88bb837ead13f22705"},
		{"STATIC/GLOB.FLX", "5b627dad8863519fb9a1c1b45a8ee116b3b85d3642d5794a09fbd063b5370cfc"},
		{"STATIC/TYPEFLAG.DAT", "2b07f4a6acc5504d9d07c47d3686f74107cac7b594ccb18251e01249fadebc62"},
		{"STATIC/U8SHAPES.FLX", "9f2a2dc9076c5d06d1a7023822466273ed6291ef0243a4283a5b5f551e36dbda"},
		{"USECODE/EUSECODE.FLX", "5eceb14286f06f6bb07c35d0c83c0670d500474cd9a7390ad533c0f0f93f4e38"},
		{"U8.EXE", "1b1f470832e699a1eb4521f485acba8f1e62b641492a61de5c8d2561b01f3f6f"},
		{"SAVEGAME/U8SAVE.000", "2475bc036a09729098fd57b0a787b2591a4e91069c6891b3c7befee44a7e8507"}};
	return table;
}

QStringList withoutOriginal(const World &w)
{
	Game g(w);
	QStringList other;
	int as = 0;	// how many are as sold: with none, it is another edition of the game
	if (!g.look(false, nullptr))
		return other;
	for (auto s = sold().cbegin(); s != sold().cend(); ++s)
	{
		const QByteArray was = g.original(g.path(s.key()));
		if (QCryptographicHash::hash(was, QCryptographicHash::Sha256).toHex() == s.value())
			as++;
		else if (!was.isNull() && !QFile::exists(g.path(s.key()) + QStringLiteral(".orig")))
			other << s.key();
	}
	std::sort(other.begin(), other.end());
	return as > other.size() ? other : QStringList();
}

QByteArray make(const World &w, const Info &info, QString *error)
{
	QString why;
	if (!error)
		error = &why;
	error->clear();
	Game g(w);
	if (!g.look(true, error))
		return QByteArray();
	QJsonArray files;
	QJsonObject english;
	for (const Place &p : places)
	{
		const QString name = QString::fromLatin1(p.path), path = g.path(name);
		const QByteArray is = g.now(path);
		if (is.isNull())
			continue;
		QJsonObject o;
		if (p.kind == Kind::Notes || p.kind == Kind::Names)
		{
			const QJsonObject all = QJsonDocument::fromJson(is).object();
			if (!all.isEmpty())
				o = {{"path", name}, {"whole", all}};
		}
		else if (p.kind == Kind::Save)
		{
			QVector<QPair<QString, QByteArray>> before, after;
			const QByteArray was = g.original(path);
			if (was == is)
				continue;
			if (!saveFiles(was, &before) || !saveFiles(is, &after))
			{
				*error = tr("%1 cannot be compared with its original.").arg(name);
				return QByteArray();
			}
			QJsonArray inside;
			for (const Place &s : savePlaces)
			{
				const QString part = QString::fromLatin1(s.path);
				const QByteArray x = inSave(before, part), y = inSave(after, part);
				if (s.kind == Kind::Cache)
				{
					ItemCacheFile a, b;
					if (a.parse(x) && b.parse(y) && a.mapIn() == b.mapIn() && sameCharacters(a, b, w.shapes()))
						continue;
				}
				const QJsonObject c = fileChanges(part, s.kind, x, y, error, s.kind != Kind::Items ? std::function<Loaded()>()
					: [&] { return loadedMap(w, path, g.originals, before); });
				if (!error->isEmpty())
					return QByteArray();
				if (!c.isEmpty())
					inside.append(c);
			}
			if (!inside.isEmpty())
				o = {{"path", name}, {"files", inside}};
		}
		else
			o = fileChanges(name, p.kind, g.original(path), p.kind == Kind::Program ? ExeTables::withTablesOf(g.original(path), is) : is, error);
		if (name == QLatin1String("USECODE/EUSECODE.FLX"))
			english = o;
		else if (p.kind == Kind::Usecode && !o.isEmpty())
			o = without(o, english);
		if (!error->isEmpty())
			return QByteArray();
		if (!o.isEmpty())
			files.append(o);
	}
	for (const QString &voice : w.voiceFiles())
	{
		const QString name = Voices::fileName(voice), path = g.path(name);
		const QByteArray is = g.now(path);
		if (is.isNull() || !voicePlace(name))
			continue;
		const QJsonObject o = voiceChanges(name, g.original(path), is, error);
		if (!error->isEmpty())
			return QByteArray();
		if (!o.isEmpty())
			files.append(o);
	}
	if (files.isEmpty())
	{
		*error = tr("Nothing is changed from the original game, so there is no mod to make.");
		return QByteArray();
	}
	return QJsonDocument(QJsonObject{{"u8mod", Version}, {"name", info.name}, {"author", info.author}, {"about", info.about},
		{"files", files}}).toJson(QJsonDocument::Compact);
}

// ---- Putting on ----

static bool parse(const QByteArray &mod, QJsonObject *out, QString *error)
{
	QJsonParseError e;
	*out = QJsonDocument::fromJson(mod, &e).object();
	const int version = (*out)["u8mod"].toInt();
	if (version >= 1 && version <= Version)
		return true;
	if (error)
		*error = version > Version ? tr("This mod was made by a newer editor.")
			: e.error != QJsonParseError::NoError ? tr("This is not a mod: %1.").arg(e.errorString()) : tr("This is not a mod.");
	return false;
}

bool read(const QByteArray &mod, Info *info, QString *error)
{
	QJsonObject all;
	if (!parse(mod, &all, error))
		return false;
	*info = {all["name"].toString(), all["author"].toString(), all["about"].toString()};
	return true;
}

// Puts one file's changes on now. Null when nothing changed or something is in the way (told in out).
// translated: now is another language's usecode than the one the changes were made in.
static QByteArray changed(const QJsonObject &o, Kind kind, const QByteArray &now, const QByteArray &original, const World &w,
	Applied *out, QSet<int> *touched = nullptr, const Loaded &loaded = Loaded(), bool translated = false)
{
	const QString path = o["path"].toString();
	auto tell = [&](Outcome r, const QString &what) {
		switch (r)
		{
		case Outcome::Done: out->done << what; break;
		case Outcome::There: out->there << what; break;
		case Outcome::Clash: out->clashes << tr("%1: changed in this copy too, in the same place").arg(what); break;
		case Outcome::OtherGame: out->clashes << tr("%1: not as in the game the mod was made for, and there is no original here to go by").arg(what); break;
		case Outcome::Damaged: out->clashes << tr("%1: the mod is damaged").arg(what); break;
		}
		return r == Outcome::Done;
	};
	if (now.isNull())
	{
		out->clashes << tr("%1: this copy has no %2").arg(fileName(path), path);
		return QByteArray();
	}
	if (kind == Kind::Anims)
	{
		QString why;
		const QByteArray a = Anims::asFlex(now, &why);
		if (a.isEmpty())
		{
			out->clashes << QStringLiteral("%1: %2").arg(path, why);
			return QByteArray();
		}
		const QByteArray b = changed(o, Kind::Records, a, original.isNull() ? original : Anims::asFlex(original, nullptr), w, out, touched);
		return b.isNull() ? b : Anims::fromFlex(b, nullptr);
	}
	QByteArray made;
	if (kind == Kind::Program)
	{
		const Outcome r = change(o["change"].toObject(), now, original, kind, &made);
		if (r == Outcome::Done && !ExeTables::sameOutside(now, made))
		{
			out->clashes << tr("%1: the mod changes the program itself, not only the statistics in it; that is not put on").arg(path);
			return QByteArray();
		}
		return tell(r, fileName(path)) ? made : QByteArray();
	}
	if (!flexKind(kind))
		return tell(change(o["change"].toObject(), now, original, kind, &made), fileName(path)) ? made : QByteArray();

	bool ok = false, known = false;
	QVector<QByteArray> records = recordsOf(now, &ok);
	const QVector<QByteArray> before = records, first = recordsOf(original, &known);
	const int count = o["count"].toInt();
	if (!ok || count < 0 || count > 65536)
	{
		out->clashes << tr("%1: it cannot be read").arg(path);
		return QByteArray();
	}
	bool any = false;
	QHash<int, QJsonObject> of;
	for (const QJsonValue &v : o["records"].toArray())
	{
		const QJsonObject r = v.toObject();
		const int n = r["n"].toInt(-1);
		if (n < 0 || n >= std::max(count, int(records.size())))
		{
			tell(Outcome::Damaged, path);
			return QByteArray();
		}
		while (n >= records.size())
			records << QByteArray();
		// The list of usecode classes keeps its places; everything else in a record moves with its size.
		const Kind how = kind == Kind::Usecode && n < 2 ? Kind::Bytes : kind;
		if (translated && n >= 2 && !records[n].isEmpty() && hex(records[n]) != r["is"].toString())
		{
			out->left << tr("%1 in %2: the mod has it whole, in English").arg(recordName(path, n, w), path);
			continue;
		}
		of.insert(n, r);
		const bool in = n == loaded.map;
		if (tell(change(r, in ? inOrder(loaded, records[n]) : records[n], in ? loaded.sold : first.value(n), how, &made), recordName(path, n, w)))
		{
			records[n] = made;
			any = true;
			if (touched)
				touched->insert(n);
		}
	}
	const QJsonObject classes = o["classes"].toObject();
	if (!any && classes.isEmpty())
		return QByteArray();
	QString error;
	auto fail = [&] {
		out->clashes << QStringLiteral("%1: %2").arg(path, error);
		return QByteArray();
	};
	if (kind != Kind::Usecode)
	{
		const QByteArray file = rebuilt(now, records, kind, &error);
		return file.isEmpty() ? fail() : file;
	}

	QHash<int, QJsonObject> patches;
	for (auto c = classes.begin(); c != classes.end(); ++c)
	{
		bool number = false;
		const int id = c.key().toInt(&number);
		if (!number || id < 0 || id + 2 >= records.size() || of.contains(id + 2))
		{
			tell(Outcome::Damaged, path);
			return QByteArray();
		}
		patches.insert(id, c.value().toObject());
	}
	// A call goes to a routine's offset. Those of a class the mod has whole are to where it had the
	// routines: they are pointed at the same ones here, as another mod may have moved them.
	QHash<int, QVector<int>> now2, then;
	auto starts = [&](QHash<int, QVector<int>> &known, const QVector<QByteArray> &in, int c) {
		if (!known.contains(c))
			known.insert(c, Uclink::routines(in.value(c + 2)));
		return known.value(c);
	};
	struct Later		// a call of a routine that a patch below adds
	{
		int n, at, cls, which;
	};
	QVector<Later> later;
	QMap<QPair<int, int>, bool> bad;
	for (int n = 2; n < records.size(); n++)
	{
		const bool ours = of.contains(n);
		const QJsonObject want = of.value(n)["calls"].toObject();
		QByteArray record = records[n];
		for (const Uclink::Reference &r : ours && records[n] == before[n] ? QVector<Uclink::Reference>() : Uclink::references(record))
		{
			if (r.classId == n - 2)
				continue;
			const QVector<int> here = starts(now2, records, r.classId);
			const int which = ours ? want[QString::number(r.classId)].toObject()[QString::number(r.offset)].toInt(-1)
				: int(starts(then, before, r.classId).indexOf(r.offset));
			const int had = patches.contains(r.classId) ? patches[r.classId]["routines"].toInt() : int(here.size());
			int to = r.offset;
			if (ours && which >= had && patches.contains(r.classId))
			{
				later.append({n, r.at, r.classId, which - had});
				to = 0x80;
			}
			else if (ours && which >= 0 && which < here.size())
				to = here[which];
			else if (which != here.indexOf(r.offset))
				bad[{n, r.classId}] = true;
			record[r.at + 2] = char(to & 0xff);
			record[r.at + 3] = char(to >> 8);
		}
		if (ours)
			records[n] = record;
	}
	for (auto b = bad.cbegin(); b != bad.cend(); ++b)
		out->clashes << tr("%1 calls %2, whose routines are at other places in the two").arg(recordName(path, b.key().first, w),
			recordName(path, b.key().second + 2, w));
	QByteArray file = any ? rebuilt(now, records, kind, &error) : now;
	if (file.isEmpty())
		return fail();
	if (patches.isEmpty())
		return file;

	QHash<int, Ucpatch::Outcome> outcomes;
	const QByteArray with = Ucpatch::apply(file, patches, first, &outcomes, &error);
	if (!error.isEmpty())
		return fail();
	QList<int> ids = outcomes.keys();
	std::sort(ids.begin(), ids.end());
	for (int id : ids)
	{
		const Ucpatch::Outcome &r = outcomes[id];
		const QString what = path == QLatin1String("USECODE/EUSECODE.FLX") ? recordName(path, id + 2, w)
			: tr("%1 in %2").arg(recordName(path, id + 2, w), path);
		if (r.left)
			out->left << tr("%1: another text here, left as it is").arg(what);
		if (r.result == Ucpatch::Result::Clash)
			out->clashes << tr("%1: %2").arg(what, r.why);
		else if (r.result != Ucpatch::Result::Left)
			tell(r.result == Ucpatch::Result::Done ? Outcome::Done : r.result == Ucpatch::Result::There ? Outcome::There : Outcome::Damaged, what);
		if (r.result == Ucpatch::Result::Done && touched)
			touched->insert(id + 2);
	}
	if (!with.isEmpty())
		file = with;
	else if (!any)
		return QByteArray();
	if (!later.isEmpty())
	{
		QVector<QByteArray> made = recordsOf(file, &ok);
		QHash<int, QByteArray> fixed;
		for (const Later &l : later)
		{
			const int at = Uclink::routines(made.value(l.cls + 2)).value(outcomes[l.cls].added.value(l.which, -1), -1);
			if (at < 0)
			{
				tell(Outcome::Damaged, recordName(path, l.n, w));
				return QByteArray();
			}
			made[l.n][l.at + 2] = char(at & 0xff);
			made[l.n][l.at + 3] = char(at >> 8);
			fixed.insert(l.n - 2, made[l.n]);
		}
		file = Language::replaceUsecodeClasses(file, fixed, &error);
		if (file.isEmpty())
			return fail();
	}
	return file;
}

// The mod's names, and this copy's where both have one.
static QJsonObject joined(const QJsonObject &mod, const QJsonObject &here)
{
	QJsonObject out = mod;
	for (auto i = here.begin(); i != here.end(); ++i)
		out[i.key()] = i.value().isObject() && out[i.key()].isObject() ? QJsonValue(joined(out[i.key()].toObject(), i.value().toObject())) : QJsonValue(i.value());
	return out;
}

// Notes go with the code: of a class the mod changed they are the mod's, of another this copy's.
static QJsonObject joinedNotes(const QJsonObject &mod, const QJsonObject &here, const QSet<int> &changed)
{
	QJsonObject out = mod;
	for (const char *part : {"classes", "scenes"})
	{
		QJsonObject all = mod[QLatin1String(part)].toObject();
		const QJsonObject mine = here[QLatin1String(part)].toObject();
		for (auto c = mine.begin(); c != mine.end(); ++c)
			if (!all.contains(c.key()) || !changed.contains(c.key().toInt()))
				all[c.key()] = c.value();
		if (!all.isEmpty())
			out[QLatin1String(part)] = all;
	}
	return out;
}

// The voice file with the mod's recordings, or null when nothing changed or something is in the way.
static QByteArray withVoices(const QJsonObject &o, const QByteArray &now, Applied *out)
{
	const QString path = o["path"].toString();
	QVector<Voices::Phrase> phrases;
	if (QString why; !now.isNull() && !Voices::read(now, &phrases, &why))
	{
		out->clashes << QStringLiteral("%1: %2").arg(path, why);
		return QByteArray();
	}
	bool any = false;
	for (const QJsonValue &v : o["voices"].toArray())
	{
		const QByteArray text = v.toObject()["text"].toString().toLatin1();
		const QByteArray sound = QByteArray::fromBase64(v.toObject()["sound"].toString().toLatin1());
		const QString was = v.toObject()["was"].toString();
		const QString what = tr("%1: the recording of \"%2\"").arg(path, Language::fromCp437(text).trimmed());
		QByteArray samples;
		// The game stops at a damaged one.
		if (!Voices::whyNot(text).isEmpty() || (!sound.isEmpty() && !Voices::decode(sound, &samples, nullptr, nullptr)))
		{
			out->clashes << tr("%1: the mod is damaged").arg(what);
			continue;
		}
		const int at = Voices::indexOf(phrases, text);
		const QByteArray here = at >= 0 && phrases[at].recorded() ? phrases[at].sound : QByteArray();
		if (here == sound)
			out->there << what;
		else if (!here.isEmpty() && hex(here) != was)
			out->clashes << tr("%1: changed in this copy too, in the same place").arg(what);
		else
		{
			if (sound.isEmpty())
				phrases.remove(at);
			else
				Voices::put(&phrases, {text, sound});
			out->done << what;
			any = true;
		}
	}
	return any ? Voices::build(phrases) : QByteArray();
}

bool apply(const World &w, const QByteArray &mod, Applied *out, QString *error)
{
	*out = Applied();
	QJsonObject all;
	Game g(w);
	if (!parse(mod, &all, error) || !g.look(false, error))
		return false;
	QHash<QString, QJsonObject> files;
	for (const QJsonValue &v : all["files"].toArray())
	{
		const QString path = v.toObject()["path"].toString();
		if ((!placeOf(places, path) && !voicePlace(path)) || files.contains(path))
		{
			if (error)
				*error = tr("This mod has a file the editor does not know: %1.").arg(path);
			return false;
		}
		files.insert(path, v.toObject());
	}

	QSet<int> maps, classes, globs;
	QByteArray fixed = g.now(g.path(QStringLiteral("STATIC/FIXED.DAT")));
	for (const Place &p : places)		// in this order: the save's cache is made from FIXED.DAT
	{
		const QString name = QString::fromLatin1(p.path), path = g.path(name);
		const QJsonObject o = files.value(name);
		// What the English usecode gets the other languages' beside it get too.
		const QJsonObject english = p.kind == Kind::Usecode && name != QLatin1String("USECODE/EUSECODE.FLX")
			? files.value(QStringLiteral("USECODE/EUSECODE.FLX")) : QJsonObject();
		if (o.isEmpty() && english.isEmpty() && (p.kind != Kind::Save || (maps.isEmpty() && globs.isEmpty())))
			continue;
		const QByteArray now = g.now(path), original = g.original(path);
		QByteArray made;
		if (p.kind == Kind::Usecode && name != QLatin1String("USECODE/EUSECODE.FLX"))
		{
			if (now.isNull())
			{
				if (!o.isEmpty())
					out->left << tr("%1: this copy has no such language").arg(name);
				continue;
			}
			QJsonObject first = english;
			first["path"] = name;
			if (!english.isEmpty())
				made = changed(first, p.kind, now, original, w, out, nullptr, Loaded(), true);
			if (!o.isEmpty())
				if (const QByteArray more = changed(o, p.kind, made.isNull() ? now : made, original, w, out); !more.isNull())
					made = more;
			if (!made.isNull() && made != now)
				out->files.insert(path, made);
			continue;
		}
		if (p.kind == Kind::Notes || p.kind == Kind::Names)
		{
			const QJsonObject whole = o["whole"].toObject(), here = QJsonDocument::fromJson(now).object();
			if (!now.isEmpty() && here.isEmpty())
			{
				out->clashes << tr("%1: this copy's %2 cannot be read").arg(fileName(name), name);
				continue;
			}
			const QJsonObject both = p.kind == Kind::Names ? joined(whole, here) : joinedNotes(whole, here, classes);
			if (both == here)
				out->there << fileName(name);
			else
			{
				out->done << fileName(name);
				made = QJsonDocument(both).toJson();
			}
		}
		else if (p.kind == Kind::Save)
		{
			QVector<QPair<QString, QByteArray>> parts, first;
			if (!saveFiles(now, &parts))
			{
				if (!o.isEmpty())
					out->clashes << tr("What new games start from: this copy has no %1").arg(name);
				continue;
			}
			saveFiles(original, &first);
			bool any = false;
			auto put = [&](const QString &part, const QByteArray &bytes) {
				any = true;
				for (auto &f : parts)
					if (f.first.compare(part, Qt::CaseInsensitive) == 0)
					{
						f.second = bytes;
						return;
					}
				parts.append({part, bytes});
			};
			QHash<QString, QJsonObject> inside;
			for (const QJsonValue &v : o["files"].toArray())
			{
				const QString part = v.toObject()["path"].toString();
				if (!placeOf(savePlaces, part))
				{
					if (error)
						*error = tr("This mod has a file the editor does not know: %1.").arg(part);
					return false;
				}
				inside.insert(part, v.toObject());
			}
			for (const Place &s : savePlaces)
			{
				const QString part = QString::fromLatin1(s.path);
				if (!inside.contains(part))
					continue;
				QByteArray now = inSave(parts, part);
				if (s.kind == Kind::Cache)
				{
					// When only the loaded map is not as it was, the change can be made on the original, and
					// the map put in it again (below).
					ItemCacheFile here, sold, with;
					QByteArray made;
					const QByteArray original = inSave(first, part);
					if (here.parse(now) && change(inside[part]["change"].toObject(), original, original, s.kind, &made) == Outcome::Done
						&& with.parse(made) && sameCharacters(here, with, w.shapes()))
					{
						out->there << fileName(part);
						continue;
					}
					if (here.parse(now) && sold.parse(inSave(first, part)) && here.bytes() != sold.bytes() && here.mapIn() == sold.mapIn()
						&& hex(now) != inside[part]["change"].toObject()["is"].toString() && sameCharacters(here, sold, w.shapes()))
					{
						now = sold.bytes();
						maps.insert(sold.mapIn());
					}
				}
				const QByteArray bytes = changed(inside[part], s.kind, now, inSave(first, part), w, out,
					s.kind == Kind::Items ? &maps : nullptr, s.kind == Kind::Items ? loadedMap(w, path, g.originals, first) : Loaded());
				if (!bytes.isNull())
					put(part, bytes);
			}
			// The game does not read again the map it was saved on: that one is in the cache too.
			ItemCacheFile cache;
			Flex f, n;
			// So are the items its eggs put down from globs that are others now.
			if (!globs.isEmpty() && cache.parse(inSave(parts, QStringLiteral("ITEMCACH.DAT"))) && cache.mapIn() > 0)
				for (const MapItem &i : w.map(cache.mapIn()).items)
					if (!i.deleted && i.source != MapItem::Glob && i.onMap() && globs.contains(i.quality)
						&& w.shapes().type(i.shape).family == FamilyGlobEgg)
						maps.insert(cache.mapIn());
			if (cache.parse(inSave(parts, QStringLiteral("ITEMCACH.DAT"))) && cache.mapIn() > 0 && maps.contains(cache.mapIn())
				&& f.setData(fixed, QString(), nullptr) && n.setData(inSave(parts, QStringLiteral("NONFIXED.DAT")), QString(), nullptr)
				&& cache.mapIn() < f.count() && cache.mapIn() < n.count())
			{
				cache.reloadMap(cache.mapIn(), f.record(cache.mapIn()), n.record(cache.mapIn()), w.shapes());
				put(QStringLiteral("ITEMCACH.DAT"), cache.bytes());
			}
			// Two mods may each stay under what the game can load, and not together.
			if (f.setData(fixed, QString(), nullptr) && n.setData(inSave(parts, QStringLiteral("NONFIXED.DAT")), QString(), nullptr))
				for (int m : maps)
					if (const int count = (f.size(m) + n.size(m)) / ItemBytes; m > 0 && count > World::mapItemLimit())
						out->clashes << tr("map %1 would have %2 items; the game cannot load more than about %3").arg(m).arg(count)
							.arg(World::mapItemLimit());
			if (any)
				made = SaveFile::build(parts);
		}
		else
		{
			made = changed(o, p.kind, now, original, w, out, p.kind == Kind::Items ? &maps : p.kind == Kind::Usecode ? &classes
				: name == QLatin1String("STATIC/GLOB.FLX") ? &globs : nullptr);
			if (p.kind == Kind::Items && !made.isNull())
				fixed = made;
			if (p.kind == Kind::Usecode)
			{
				QSet<int> numbers;
				for (int n : classes)
					numbers.insert(n - 2);
				classes = numbers;
			}
		}
		if (!made.isNull() && made != now)
			out->files.insert(path, made);
	}
	QStringList voices;
	for (auto f = files.cbegin(); f != files.cend(); ++f)
		if (voicePlace(f.key()))
			voices << f.key();
	voices.sort();
	for (const QString &name : voices)
	{
		if (!w.canHaveVoices())
		{
			out->clashes << tr("%1: this copy has no SOUND folder").arg(name);
			continue;
		}
		const QString path = g.path(name);
		if (const QByteArray made = withVoices(files[name], g.now(path), out); !made.isNull())
			out->files.insert(path, made);
	}
	if (!out->clashes.isEmpty())
		out->files.clear();
	return true;
}

}
