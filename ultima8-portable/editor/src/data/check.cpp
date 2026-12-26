#include "data/check.h"

#include <QCoreApplication>
#include <QHash>

#include <algorithm>

#include "data/language.h"
#include "data/scene.h"
#include "data/voices.h"
#include "data/world.h"

namespace Check
{

static QString tr(const char *text)
{
	return QCoreApplication::translate("Check", text);
}

QString severityName(Problem::Severity s)
{
	return s == Problem::Error ? tr("Error") : s == Problem::Warning ? tr("Warning") : tr("Note");
}

QVector<Problem> find(const World &w)
{
	enum
	{
		WorldSize = 0x8000,	// 64 regions of 512 (ItemCache)
		Chances = 8,		// MonsterEgg::hatch's table
	};
	QVector<Problem> out;
	const Shapes &shapes = w.shapes();
	auto add = [&](Problem::Severity s, int map, int item, const QString &text) -> Problem & {
		Problem p;
		p.severity = s;
		p.map = map;
		p.item = item;
		p.text = text;
		p.key = QStringLiteral("%1/%2").arg(map).arg(text);
		if (item >= 0)
		{
			const MapItem &it = w.map(map).items[item];
			p.key += QStringLiteral("/%1/%2/%3/%4/%5").arg(it.shape).arg(it.x).arg(it.y).arg(it.z).arg(it.quality);
		}
		out << p;
		return out.last();
	};
	auto missingPicture = [&](const MapItem &it) {
		return it.shape >= shapes.count() || shapes.frameCount(it.shape) == 0
			? tr("shape %1 has no picture").arg(it.shape)
			: it.frame >= shapes.frameCount(it.shape) ? tr("shape %1 has no frame %2 (it has %3)").arg(it.shape).arg(it.frame)
				.arg(shapes.frameCount(it.shape)) : QString();
	};

	QSet<int> keys;		// the doors' numbers there is a key for, anywhere
	for (int m : w.mapNumbers())
		for (const MapItem &it : w.map(m).items)
			if (!it.deleted && DoorInfo::isKey(it.shape))
				keys.insert(it.quality & 0xff);

	for (int m : w.mapNumbers())
	{
		const MapData &d = w.map(m);
		const int count = w.savedItemCount(m), limit = World::mapItemLimit();
		if (count > limit)
			add(Problem::Error, m, -1, tr("%1 items: the game cannot load more than about %2 on a map").arg(count).arg(limit));
		else if (count > limit * 9 / 10)
			add(Problem::Warning, m, -1, tr("%1 items, close to the %2 or so the game can load on a map").arg(count).arg(limit));

		QHash<int, int> receivers;
		bool people = false, land = false;
		for (size_t n = 0; n < d.items.size(); n++)
		{
			const MapItem &it = d.items[n];
			const int i = int(n);
			if (it.deleted)
				continue;
			people |= it.source == MapItem::Npc && it.parent < 0;
			land |= it.source != MapItem::Npc;
			if (it.source == MapItem::Glob)
				continue;	// looked at once, as part of the glob
			const TypeInfo &type = shapes.type(it.shape);
			// A character's frame has more bits, elsewhere.
			if (it.source != MapItem::Npc || it.parent >= 0)
				if (const QString what = missingPicture(it); !what.isEmpty())
					add(Problem::Warning, m, i, what);
			// What ItemCache::loadMapLevel leaves out.
			if (it.onMap() && (it.x >= WorldSize || it.y >= WorldSize))
				add(Problem::Error, m, i, tr("off the map (x and y go to %1): the game leaves it out, and it is gone once saved")
					.arg(WorldSize - 1));
			if (it.npcNum == 0xff && it.source != MapItem::Npc)
				add(Problem::Error, m, i, type.isEgg() ? tr("its range is 15 by 15, which the game takes for a bad item: it leaves "
					"it out, and it is gone once saved") : tr("its npcNum is 255, which the game takes for a bad item: it leaves it "
					"out, and it is gone once saved"));
			if (it.onMap() && type.family == FamilyUsecodeEgg)
			{
				const int c = UsecodeEggClassBase + it.quality;
				if (!w.usecode().hasClass(c))
					add(Problem::Warning, m, i, tr("this egg runs nothing: there is no usecode class %1").arg(c)).classId = c;
				// Many of the game's have no hatch routine: they start when their region is loaded, or are called.
				else if (!w.usecode().events(c))
					add(Problem::Warning, m, i, tr("this egg starts nothing by itself: its class %1 (%2) has no event").arg(c)
						.arg(w.usecode().className(c))).classId = c;
			}
			if (it.onMap() && type.family == FamilyTeleportEgg && it.frame == 1)
			{
				const int id = EggInfo::teleportId(it);
				if (receivers.contains(id))
					add(Problem::Warning, m, i, tr("a second arrival egg with number %1 on this map: only one of them is used").arg(id));
				receivers.insert(id, i);
			}
			if (it.onMap() && type.family == FamilyMonsterEgg)
			{
				const int shape = EggInfo::monsterShape(it);
				if (EggInfo::monsterProb(it) >= Chances)
					add(Problem::Error, m, i, tr("its chance is %1: the game has %2, from 0").arg(EggInfo::monsterProb(it)).arg(int(Chances)));
				if (EggInfo::monsterCount(it) == 0)
					add(Problem::Warning, m, i, tr("this monster egg makes no monsters: its count is 0"));
				else if (shape >= shapes.count() || shapes.frameCount(shape) == 0)
					add(Problem::Warning, m, i, tr("it makes monsters of shape %1, which has no picture").arg(shape));
			}
			if (it.onMap() && type.family == FamilyGlobEgg && it.quality >= w.globCount())
				add(Problem::Error, m, i, tr("there is no glob %1").arg(it.quality)).glob = it.quality;
			else if (it.onMap() && type.family == FamilyGlobEgg && w.globRecord(it.quality).size() < 8)
				add(Problem::Warning, m, i, tr("glob %1 is empty: the egg puts nothing down").arg(it.quality)).glob = it.quality;
			if (DoorInfo::isDoor(it.shape) && DoorInfo::locked(it) && !keys.contains(DoorInfo::keyOf(it)))
				add(Problem::Note, m, i, tr("locked, and no key in the game has its number, %1").arg(DoorInfo::keyOf(it)));
			if (type.family == FamilyContainer && it.source != MapItem::Npc)
			{
				int held = 0;
				for (int c : it.contents)
					if (!d.items[c].deleted)
						held += w.volume(m, c);
				if (held > w.capacity(m, i))
					add(Problem::Note, m, i, tr("holds more than fits in it: %1 of %2").arg(held).arg(w.capacity(m, i)));
			}
		}
		if (m > 0 && people && !land)	// 0: characters not in play
			add(Problem::Warning, m, -1, tr("somebody is on this map, and there is nothing to stand on"));
	}

	// The globs some egg puts down.
	int eggShape = w.globEggShape();
	const QHash<int, int> uses = w.globUses();
	QVector<int> globs = uses.keys().toVector();
	std::sort(globs.begin(), globs.end());
	for (int g : globs)
	{
		MapItem egg;
		egg.shape = uint16_t(std::max(eggShape, 0));
		egg.quality = uint16_t(g);
		QSet<QString> said;
		for (const MapItem &it : w.globItems(g, egg))
			if (const QString what = missingPicture(it); !what.isEmpty() && !said.contains(what))
			{
				said.insert(what);
				add(Problem::Warning, -1, -1, tr("glob %1: %2").arg(g).arg(what)).glob = g;
			}
	}

	for (const Transition &t : w.transitions())
	{
		if (t.toItem >= 0 || t.kind == Transition::UsecodeNpcTeleport)
			continue;
		const QString where = tr("arrival egg %1 on map %2").arg(t.toEgg).arg(t.toMap);
		if (t.kind == Transition::TeleportEgg)
			add(Problem::Warning, t.fromMap, t.fromItem, tr("leads nowhere: there is no %1").arg(where));
		else
		{
			Problem &p = add(Problem::Warning, t.fromMap, t.fromItem, tr("usecode class %1 (%2) sends the Avatar to a place that "
				"is not there: %3").arg(t.classId).arg(w.usecode().className(t.classId), where));
			p.classId = t.classId;
			// It is the class's fault wherever its items are.
			p.key = p.text;
		}
	}

	const auto &scenes = w.ucNotes().scenes();
	for (auto s = scenes.cbegin(); s != scenes.cend(); ++s)
	{
		const Scene scene = Scene::fromJson(s.key(), s.value());
		for (const QString &what : Scenes::warnings(w, scene))
		{
			Problem &p = add(Problem::Warning, -1, -1, tr("scene %1: %2").arg(scene.name, what));
			p.classId = s.key();
			p.scene = true;
		}
	}

	if (!w.voiceFiles().isEmpty())
	{
		const QVector<Voices::Line> lines = Voices::lines(w);
		for (const QString &name : w.voiceFiles())
		{
			auto tell = [&](Problem::Severity s, const QByteArray &said, const QString &text) {
				Problem &p = add(s, -1, -1, tr("recordings %1: %2").arg(name, text));
				p.voice = name;
				p.said = said;
			};
			auto shown = [](const QByteArray &text) { return Language::fromCp437(text).trimmed(); };
			QVector<Voices::Phrase> phrases;
			QString why;
			if (!Voices::read(w.voiceFile(name), &phrases, &why))
			{
				tell(Problem::Error, QByteArray(), why);
				continue;
			}
			// The usecode open is the English one.
			const bool english = name.startsWith(QLatin1Char('E'));
			QSet<int> used;
			for (const Voices::Line &l : lines)
			{
				const bool own = l.shape == Voices::shapeOf(name);
				if (!english || (!own && l.shape >= 0))
					continue;
				const Voices::Heard h = Voices::hear(phrases, l.text);
				for (int i : h.phrases)
					used.insert(i);
				if (own && l.whole && !h.lost.isEmpty())
					tell(Problem::Warning, l.text, tr("only the beginning of \"%1\" is recorded: \"%2\" is neither heard nor shown")
						.arg(shown(l.text), shown(h.lost)));
			}
			for (const Voices::Line &l : lines)
				if (english && l.shape == Voices::shapeOf(name) && !l.whole && !Voices::hear(phrases, l.text).phrases.isEmpty())
					tell(Problem::Warning, l.text, tr("\"%1…\" goes on with something made while the game runs, which is lost once its beginning is heard")
						.arg(shown(l.text)));
			for (int i = 0; i < phrases.size(); i++)
			{
				const Voices::Phrase &p = phrases[i];
				if (const QString bad = Voices::whyNot(p.text); !bad.isEmpty())
					tell(Problem::Error, p.text, QStringLiteral("\"%1\": %2").arg(shown(p.text), bad));
				int first = 0;
				while (first < i && !p.text.startsWith(phrases[first].said()))
					first++;
				if (first < i)
					tell(Problem::Warning, p.text, tr("\"%1\" is never played: \"%2\" comes before it, and it begins with that")
						.arg(shown(p.text), shown(phrases[first].text)));
				else if (english && p.recorded() && !used.contains(i))
					tell(Problem::Note, p.text, tr("nothing in the usecode says \"%1\", as far as the editor can tell").arg(shown(p.text)));
			}
		}
	}
	std::stable_sort(out.begin(), out.end(), [](const Problem &a, const Problem &b) { return a.severity < b.severity; });
	return out;
}

bool original(const QString &dataDir, const QString &save, QSet<QString> *keys, QString *error)
{
	World w;
	World::Recovered files;
	files.files = World::originals(dataDir, save);
	if (!w.load(dataDir, save, error, files))
		return false;
	keys->clear();
	for (const Problem &p : find(w))
		keys->insert(p.key);
	return true;
}

}
