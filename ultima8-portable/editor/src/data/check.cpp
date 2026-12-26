#include "data/check.h"

#include "data/adventure.h"

#include <QCoreApplication>
#include <QHash>

#include <algorithm>

#include "data/anims.h"
#include "data/language.h"
#include "data/rolls.h"
#include "data/sprites.h"
#include "data/scene.h"
#include "data/uclink.h"
#include "data/ucstack.h"
#include "data/film.h"
#include "data/tunes.h"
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
		ManyInGlob = 500,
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

	if (w.startsNewGames() && Adventure::startEgg(w) < 0)
		add(Problem::Error, w.openMap() > 0 ? w.openMap() : int(Adventure::StartMap), -1, tr("the egg that begins the game is not here (a usecode "
			"egg with quality %1): a new game starts with no opening, and the player has no control").arg(int(Adventure::StartEgg)));
	if (const Adventure::Start at = Adventure::start(w); at.valid() && std::none_of(w.map(at.map).items.begin(), w.map(at.map).items.end(),
		[](const MapItem &i) { return !i.deleted && i.source != MapItem::Npc; }))
		add(Problem::Error, at.map, -1, tr("the game begins on this map, and there is nothing on it to stand on"));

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
		const QVector<MapItem> inIt = w.globItems(g, egg);
		if (inIt.size() > World::MaxGlobItems)
			add(Problem::Error, -1, -1, tr("glob %1 has %2 items; the game can read %3").arg(g).arg(inIt.size()).arg(int(World::MaxGlobItems))).glob = g;
		else if (inIt.size() > ManyInGlob)
			add(Problem::Warning, -1, -1, tr("glob %1 has %2 items: each egg that puts it down brings the map nearer to its limit").arg(g).arg(inIt.size())).glob = g;
		const QByteArray raw = w.globRecord(g);
		if (raw.size() >= 2 && (raw.size() - 2) / 6 < (uint8_t(raw[0]) | uint8_t(raw[1]) << 8))
			add(Problem::Error, -1, -1, tr("glob %1 is damaged: it says it has %2 items, and has %3").arg(g)
				.arg(uint8_t(raw[0]) | uint8_t(raw[1]) << 8).arg((raw.size() - 2) / 6)).glob = g;
		for (int i = 2; i + 6 <= raw.size(); i += 6)	// globItems leaves these out
			if (const int shape = uint8_t(raw[i + 3]) | uint8_t(raw[i + 4]) << 8; shape >= 2048)
			{
				add(Problem::Error, -1, -1, tr("glob %1 has shape %2; the game knows shapes below 2048").arg(g).arg(shape)).glob = g;
				break;
			}
		for (const MapItem &it : inIt)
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

	for (int k = 0; k < shapes.count(); k++)
	{
		const TypeInfo &t = shapes.type(k);
		if ((t.family == FamilyQuantity || t.family == FamilyReagent) && (!t.weight || !t.volume))
			add(Problem::Error, -1, -1, tr("shape %1 has no weight or no volume: the game divides by it when some are picked up, and stops").arg(k));
	}

	const Usecode &u = w.usecode();
	for (int k = 0; k < u.classCount(); k++)
	{
		if (!u.hasClass(k))
			continue;
		QSet<int> said;
		for (const Uclink::Reference &r : Uclink::references(u.record(k)))
			if (!u.hasClass(r.classId) && !said.contains(r.classId))
			{
				said.insert(r.classId);
				add(Problem::Error, -1, -1, tr("usecode class %1 (%2) calls class %3, which is not there").arg(k).arg(u.className(k)).arg(r.classId)).classId = k;
			}
	}
	for (const Ucstack::File::Process &p : Ucstack::File(u).over())
		add(Problem::Error, -1, -1, tr("%1 takes %2 bytes of the game's stack, and there are %3").arg(p.name).arg(p.bytes).arg(int(Ucstack::Size)))
			.classId = p.path.isEmpty() ? -1 : p.path.first().first;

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

	// The game stops at a tune or a sound it cannot read, at an instrument it has not, and at a film without a list.
	for (const QString &path : World::mediaPaths())
	{
		const QByteArray bytes = w.media(path);
		if (bytes.isNull())
			continue;
		auto tell = [&](const QString &text) { add(Problem::Error, -1, -1, tr("%1: %2").arg(path, text)); };
		QString why;
		if (path.endsWith(QLatin1String(".SKF")))
		{
			if (Film film; !film.load(bytes, &why))
				tell(why);
			continue;
		}
		if (path.endsWith(QLatin1String("ANIM.DAT")))
		{
			Anims::All all;
			if (!Anims::read(bytes, &all, &why))
			{
				tell(why);
				continue;
			}
			// A picture a step shows and the shape has not is drawn from whatever follows.
			for (auto s = all.cbegin(); s != all.cend(); ++s)
				for (auto a = s->cbegin(); a != s->cend(); ++a)
					if (const int last = Anims::lastFrame(a.value()), has = w.shapes().frameCount(s.key()); has && last >= has)
						add(Problem::Error, -1, -1, tr("%1: animation %2 of shape %3 shows frame %4, and the shape has %5").arg(path).arg(a.key())
							.arg(s.key()).arg(last).arg(has));
			continue;
		}
		if (path.endsWith(QLatin1String("ECREDITS.DAT")) || path.endsWith(QLatin1String("QUOTES.DAT")))
		{
			if (why = Rolls::problem(bytes); !why.isEmpty())
				tell(why);
			continue;
		}
		if (path.endsWith(QLatin1String("U8PAL.PAL")) || path.endsWith(QLatin1String("GUMPAGE.DAT")))
		{
			// U8PAL.PAL can also have 16-bit numbers; the editor writes the other kind.
			if (const int size = path.endsWith(QLatin1String(".PAL")) ? 0x304 : 416; bytes.size() != size && !(size == 0x304 && bytes.size() == 0x600))
				tell(tr("it has %1 bytes, and the game reads %2").arg(bytes.size()).arg(size));
			continue;
		}
		if (path.endsWith(QLatin1String("U8MOUSE.SHP")))
		{
			// The pointers the game asks for by number.
			if (const int n = int(Sprites::framesOf(bytes, w.shapes().palette()).size()); n < 42)
				tell(tr("it has %1 pictures, and the game uses 42").arg(n));
			continue;
		}
		Flex flex;
		if (!flex.setData(bytes, path, &why))
		{
			tell(why);
			continue;
		}
		if (path.startsWith(QLatin1String("STATIC")))
		{
			for (int n = 0; n < flex.count() && !path.endsWith(QLatin1String("XFORMPAL.DAT")) && !path.endsWith(QLatin1String("WPNOVLAY.DAT")); n++)
				if (flex.size(n))
					for (const Frame &f : Sprites::framesOf(flex.record(n), w.shapes().palette()))
						if (f.width <= 0)
						{
							tell(tr("picture %1 is damaged").arg(n));
							break;
						}
			continue;
		}
		const bool tunes = path.endsWith(QLatin1String("MUSIC.FLX"));
		const QStringList names = tunes ? Tunes::names(flex.record(0)) : QStringList();
		for (int n = 1; n < flex.count(); n++)
		{
			const int tune = n % Tunes::AdLib;
			if (!flex.size(n) || (tunes && (n >= 2 * Tunes::AdLib || names.value(tune).isEmpty())))
				continue;
			QVector<Tunes::Event> events;
			QByteArray samples;
			if (tunes ? !Tunes::readXmi(flex.record(n), &events, &why) : !Voices::decode(flex.record(n), &samples, nullptr, &why))
				tell(tr("%1: %2").arg(n).arg(why));
			else if (tunes && n >= Tunes::AdLib && !Tunes::missing(events, flex.record(Tunes::Instruments)).isEmpty())
				tell(tr("tune %1 has an instrument the AdLib's list has not").arg(tune));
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
			if (Voices::textBytes(phrases) > Voices::MaxTexts)
				tell(Problem::Error, QByteArray(), tr("the recorded lines have %1 letters together, and the game stops for good past %2")
					.arg(Voices::textBytes(phrases)).arg(int(Voices::MaxTexts)));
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
