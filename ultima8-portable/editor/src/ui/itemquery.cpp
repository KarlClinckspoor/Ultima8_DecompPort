#include "ui/itemquery.h"

#include <QHash>
#include <QObject>
#include <QRegularExpression>

#include "data/world.h"
#include "ui/names.h"

namespace
{

using Term = ItemQueryTerm;

// Splits the query into terms; "quoted words" stay together.
QVector<Term> parse(const QString &query, QString *error)
{
	QVector<Term> terms;
	static const QRegularExpression token(QStringLiteral("\"([^\"]*)\"|(\\S+)"));
	auto it = token.globalMatch(query);
	while (it.hasNext())
	{
		const QRegularExpressionMatch m = it.next();
		Term t;
		if (m.capturedStart(1) >= 0)
		{
			t.text = m.captured(1).toLower();
			if (!t.text.isEmpty())
				terms << t;
			continue;
		}
		const QString word = m.captured(2);
		const int colon = word.indexOf(QLatin1Char(':'));
		bool isNumber = false;
		const int number = word.toInt(&isNumber, 0);
		if (colon < 0)
		{
			if (isNumber)
			{
				t.kind = Term::Shape;
				t.value = number;
			}
			else
				t.text = word.toLower();
			terms << t;
			continue;
		}
		const QString key = word.left(colon).toLower(), value = word.mid(colon + 1);
		bool ok = false;
		t.value = value.toInt(&ok, 0);
		t.text = value.toLower();
		static const QHash<QString, Term::Kind> numeric{
			{"shape", Term::Shape}, {"s", Term::Shape}, {"frame", Term::Frame}, {"f", Term::Frame},
			{"quality", Term::Quality}, {"q", Term::Quality}, {"npc", Term::Npc}, {"npcnum", Term::Npc},
			{"mapnum", Term::MapNum}, {"id", Term::Id}, {"key", Term::Key}};
		static const QHash<QString, Term::Kind> textual{{"family", Term::Family}, {"class", Term::Class}, {"is", Term::Is}};
		if (numeric.contains(key))
		{
			if (!ok)
			{
				if (error)
					*error = QObject::tr("%1: wants a number").arg(word);
				return {};
			}
			t.kind = numeric.value(key);
		}
		else if (textual.contains(key))
			t.kind = textual.value(key);
		else
		{
			if (error)
				*error = QObject::tr("%1: unknown term (shape, frame, q, npc, mapnum, id, key, family, class, is)").arg(word);
			return {};
		}
		terms << t;
	}
	return terms;
}

bool matchTerm(const World &world, int map, const MapItem &it, const Term &t)
{
	const TypeInfo &type = world.shapes().type(it.shape);
	switch (t.kind)
	{
	case Term::Shape: return it.shape == t.value;
	case Term::Frame: return it.frame == t.value;
	case Term::Quality: return it.quality == t.value;
	case Term::Npc: return it.npcNum == t.value;
	case Term::MapNum: return it.mapNum == t.value;
	case Term::Id:
		if (type.family == FamilyTeleportEgg)
			return EggInfo::teleportId(it) == t.value;
		if (type.family == FamilyUsecodeEgg)
			return it.mapNum == t.value;
		if (type.family == FamilyMonsterEgg)
			return EggInfo::monsterId(it) == t.value;
		return false;
	case Term::Key:
		return (DoorInfo::isKey(it.shape) && it.quality == t.value) ||
			(DoorInfo::isDoor(it.shape) && DoorInfo::keyOf(it) == t.value);
	case Term::Family: return familyName(type.family).contains(t.text, Qt::CaseInsensitive);
	case Term::Class:
		return world.usecode().className(world.classOf(it)).contains(t.text, Qt::CaseInsensitive) ||
			world.usecode().className(it.shape).contains(t.text, Qt::CaseInsensitive);
	case Term::Is:
		if (t.text == QLatin1String("door"))
			return DoorInfo::isDoor(it.shape);
		if (t.text == QLatin1String("key"))
			return DoorInfo::isKey(it.shape);
		if (t.text == QLatin1String("locked"))
			return DoorInfo::isDoor(it.shape) && DoorInfo::locked(it);
		if (t.text == QLatin1String("egg"))
			return type.family == FamilyTeleportEgg || type.family == FamilyMonsterEgg ||
				type.family == FamilyUsecodeEgg || type.family == FamilyGlobEgg;
		if (t.text == QLatin1String("npc"))
			return it.source == MapItem::Npc && !it.contained();
		if (t.text == QLatin1String("invisible"))
			return it.flags & FlagInvisible;
		if (t.text == QLatin1String("contained"))
			return it.contained();
		if (t.text == QLatin1String("fixed"))
			return it.source == MapItem::Fixed;
		if (t.text == QLatin1String("movable"))
			return it.source == MapItem::NonFixed;
		return false;
	case Term::Text:
	{
		// What costs nothing first; the names run the item's usecode the first time.
		if (Names::shapeName(it.shape).contains(t.text, Qt::CaseInsensitive))
			return true;
		if (world.usecode().className(world.classOf(it)).contains(t.text, Qt::CaseInsensitive))
			return true;
		if (familyName(type.family).contains(t.text, Qt::CaseInsensitive))
			return true;
		if (Names::itemName(world, map, it).contains(t.text, Qt::CaseInsensitive))
			return true;
		return world.itemName(map, it, false).contains(t.text, Qt::CaseInsensitive);
	}
	}
	return false;
}

}

int ItemQuery::kindOf(const MapItem &it)
{
	switch (it.source)
	{
	case MapItem::Fixed: return ItemQuery::Fixed;
	case MapItem::Glob: return ItemQuery::Globs;
	case MapItem::NonFixed: return ItemQuery::Movable;
	case MapItem::Npc: return ItemQuery::Npcs;
	}
	return ItemQuery::Fixed;
}

ItemQuery ItemQuery::parse(const QString &text, QString *error)
{
	ItemQuery q;
	QString why;
	q.terms_ = ::parse(text, &why);
	q.valid_ = why.isEmpty();
	if (error)
		*error = why;
	return q;
}

bool ItemQuery::matches(const World &world, int map, const MapItem &item) const
{
	for (const Term &t : terms_)
		if (!matchTerm(world, map, item, t))
			return false;
	return true;
}
