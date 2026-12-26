#include "data/clip.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <functional>

QVector<int> Clip::roots() const
{
	QVector<int> out;
	for (int i = 0; i < items.size(); i++)
		if (items[i].parent < 0)
			out << i;
	return out;
}

bool Clip::hasGlobEgg(const Shapes &shapes) const
{
	for (const MapItem &i : items)
		if (i.parent < 0 && shapes.type(i.shape).family == FamilyGlobEgg)
			return true;
	return false;
}

Clip Clip::of(const World &w, int map, const QVector<int> &items, QString *left)
{
	Clip out;
	out.game = w.dataDir();
	const MapData &d = w.map(map);
	const QSet<int> chosen(items.begin(), items.end());
	int globs = 0, people = 0;
	std::function<void(int, int)> take = [&](int i, int parent) {
		MapItem it = d.items[i];
		it.contents.clear();
		it.parent = parent;
		it.record = -1;
		it.slot = 0;
		it.next = 0;
		// What the game was doing with it.
		it.flags &= ~(FlagInDisplayList | FlagInNpcList | FlagGumpOpen | FlagEthereal | FlagFastArea | FlagHasGump);
		if (parent < 0 && it.contained())
		{
			it.flags &= ~(FlagContained | FlagEquipped);
			it.x = it.y = 0;
			it.z = 0;
		}
		const int at = int(out.items.size());
		out.items << it;
		if (parent < 0 && w.shapes().type(it.shape).family == FamilyGlobEgg)
			out.globs.insert(it.quality, w.globRecord(it.quality));
		for (int c : d.items[i].contents)
			if (!d.items[c].deleted)
			{
				out.items[at].quality = 0;	// a full container's says which is its first item
				take(c, at);
			}
	};
	for (int i : items)
	{
		if (i < 0 || i >= int(d.items.size()) || d.items[i].deleted)
			continue;
		const MapItem &it = d.items[i];
		bool with = false;	// goes with what holds it, or with its egg
		for (int p = it.parent; p >= 0 && !with; p = d.items[p].parent)
			with = chosen.contains(p) && !(d.items[p].source == MapItem::Npc && d.items[p].parent < 0);
		if (with)
			continue;
		if (it.source == MapItem::Glob)
			globs++;
		else if (it.source == MapItem::Npc && it.parent < 0)
			people++;
		else
			take(i, -1);
	}
	if (left)
	{
		QStringList why;
		if (globs)
			why << QCoreApplication::translate("Clip", "%n item(s) of a glob (copy the glob egg, or break it apart first)", nullptr, globs);
		if (people)
			why << QCoreApplication::translate("Clip", "%n character(s): each is in the game once", nullptr, people);
		*left = why.join(QStringLiteral("; "));
	}
	return out;
}

QByteArray Clip::toJson() const
{
	QJsonArray all;
	for (const MapItem &i : items)
		all.append(QJsonArray{i.parent, i.x, i.y, i.z, i.shape, i.frame, i.flags, i.quality, i.npcNum, i.mapNum});
	QJsonObject records;
	for (auto g = globs.cbegin(); g != globs.cend(); ++g)
		records[QString::number(g.key())] = QString::fromLatin1(g.value().toBase64());
	return QJsonDocument(QJsonObject{{"u8items", 1}, {"game", game}, {"items", all}, {"globs", records}}).toJson(QJsonDocument::Compact);
}

bool Clip::fromJson(const QByteArray &bytes)
{
	*this = Clip();
	const QJsonObject o = QJsonDocument::fromJson(bytes).object();
	if (o["u8items"].toInt() != 1)
		return false;
	Clip made;
	made.game = o["game"].toString();
	const QJsonArray all = o["items"].toArray();
	for (const QJsonValue &v : all)
	{
		const QJsonArray a = v.toArray();
		static const int most[] = {0, 0xffff, 0xffff, 0xff, 2047, 0xff, 0xffff, 0xffff, 0xff, 0xff};
		if (a.size() != 10 || a[0].toInt(-2) < -1 || a[0].toInt() >= made.items.size())
			return false;
		for (int k = 1; k < 10; k++)
			if (a[k].toInt(-1) < (k == 4) || a[k].toInt() > most[k])
				return false;
		MapItem i;
		i.parent = a[0].toInt();
		i.x = uint16_t(a[1].toInt());
		i.y = uint16_t(a[2].toInt());
		i.z = uint8_t(a[3].toInt());
		i.shape = uint16_t(a[4].toInt());
		i.frame = uint8_t(a[5].toInt());
		i.flags = uint16_t(a[6].toInt());
		i.quality = uint16_t(a[7].toInt());
		i.npcNum = uint8_t(a[8].toInt());
		i.mapNum = uint8_t(a[9].toInt());
		made.items << i;
	}
	const QJsonObject records = o["globs"].toObject();
	for (auto g = records.begin(); g != records.end(); ++g)
		made.globs.insert(g.key().toInt(), QByteArray::fromBase64(g.value().toString().toLatin1()));
	*this = made;
	return !items.isEmpty();
}
