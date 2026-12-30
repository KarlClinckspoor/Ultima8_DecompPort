#include "data/world.h"

#include "data/gamefiles.h"
#include "data/voices.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>

#include <algorithm>
#include <functional>

enum
{
	MaxMaps = 256,
	MaxItems = 9216,	// ItemData's arrays (item/itemdata.h)
	MaxNpcs = 256,
	ZGone = 0xfb,		// an item out of play (item/itemcach.cpp)
	ZFree = 0xfe,		// a free item slot
	RecordBytes = 16,
	// ItemCache::loadMapLevel reads a map's items while the slots hold the NPCs and what they
	// carry, and globs near the camera expand into slots too; past this many a map may not load.
	MapItemLimit = 7000,
};

QString flagNames(uint16_t flags)
{
	static const struct { uint16_t bit; const char *name; } names[] = {
		{FlagInDisplayList, "in display list"}, {FlagDisposable, "disposable"}, {FlagOwned, "owned"},
		{FlagContained, "contained"}, {FlagInvisible, "invisible"}, {FlagFlipped, "flipped"},
		{FlagInNpcList, "in NPC list"}, {FlagFastOnly, "fast only"}, {FlagGumpOpen, "gump open"},
		{FlagEquipped, "equipped"}, {FlagEthereal, "ethereal"}, {FlagFastArea, "fast area"},
		{FlagHasGump, "has gump"},
	};
	QStringList out;
	uint16_t known = 0;
	for (const auto &n : names)
	{
		known |= n.bit;
		if (flags & n.bit)
			out << QString::fromLatin1(n.name);
	}
	if (flags & ~known)
		out << QStringLiteral("0x%1").arg(flags & ~known, 4, 16, QLatin1Char('0'));
	return out.isEmpty() ? QStringLiteral("none") : out.join(QStringLiteral(", "));
}

bool MapItem::sameRecord(const MapItem &o) const
{
	return x == o.x && y == o.y && z == o.z && shape == o.shape && frame == o.frame && flags == o.flags &&
		quality == o.quality && npcNum == o.npcNum && mapNum == o.mapNum && next == o.next;
}

void MapItem::copyRecord(const MapItem &o)
{
	x = o.x;
	y = o.y;
	z = o.z;
	shape = o.shape;
	frame = o.frame;
	flags = o.flags;
	quality = o.quality;
	npcNum = o.npcNum;
	mapNum = o.mapNum;
	next = o.next;
}

bool MapData::empty() const
{
	for (const MapItem &it : items)
		if (!it.deleted)
			return false;
	return true;
}

int MapData::receivingEgg(const Shapes &shapes, int id) const
{
	for (size_t i = 0; i < items.size(); i++)
	{
		const MapItem &it = items[i];
		if (it.onMap() && shapes.type(it.shape).family == FamilyTeleportEgg && it.frame == 1 &&
			EggInfo::teleportId(it) == id)
			return int(i);
	}
	return -1;
}

int MapData::root(int item) const
{
	while (item >= 0 && item < int(items.size()) && items[item].contained() && items[item].parent >= 0)
		item = items[item].parent;
	return item;
}

void MapData::recount()
{
	fixedCount = nonFixedCount = globCount = npcCount = 0;
	for (const MapItem &it : items)
	{
		if (it.deleted)
			continue;
		switch (it.source)
		{
		case MapItem::Fixed: fixedCount++; break;
		case MapItem::NonFixed: nonFixedCount++; break;
		case MapItem::Glob: globCount++; break;
		case MapItem::Npc: if (it.parent < 0) npcCount++; break;
		}
	}
}

// DOS names are case blind; on disk they may have either case.
static QString findEntry(const QString &dir, const QString &name)
{
	QDir d(dir);
	if (d.exists(name))
		return d.filePath(name);
	for (const QString &entry : d.entryList(QDir::AllEntries | QDir::NoDotAndDotDot))
		if (entry.compare(name, Qt::CaseInsensitive) == 0)
			return d.filePath(entry);
	return GameFiles::exists(d.filePath(name)) ? d.filePath(name) : QString();
}

QString World::filePath(const QString &dataDir, const QString &name)
{
	const QStringList parts = name.split(QLatin1Char('/'));
	QString at = dataDir;
	for (int i = 0; i < parts.size(); i++)
	{
		const QString found = findEntry(at, parts[i]);
		at = found.isEmpty() ? QDir(at).filePath(parts[i]) : found;
	}
	return at;
}

static QByteArray readAll(const QString &path)
{
	QByteArray out;
	if (!path.isEmpty())
		GameFiles::read(path, &out, nullptr);
	return out;
}

static MapItem readRecord(const char *p)
{
	MapItem it;
	it.x = read16(p);
	it.y = read16(p + 2);
	it.z = uint8_t(p[4]);
	it.shape = read16(p + 5);
	it.frame = uint8_t(p[7]);
	it.flags = read16(p + 8);
	it.quality = read16(p + 10);
	it.npcNum = uint8_t(p[12]);
	it.mapNum = uint8_t(p[13]);
	it.next = read16(p + 14);
	return it;
}

static void writeRecord(QByteArray &out, const MapItem &it)
{
	auto w16 = [&](uint16_t v) {
		out.append(char(v & 0xff));
		out.append(char(v >> 8));
	};
	w16(it.x);
	w16(it.y);
	out.append(char(it.z));
	w16(it.shape);
	out.append(char(it.frame));
	w16(it.flags);
	w16(it.quality);
	out.append(char(it.npcNum));
	out.append(char(it.mapNum));
	w16(it.next);
}

const MapData &World::map(int n) const
{
	static const MapData none;
	if (n < 0 || n >= int(maps_.size()))
		return none;
	return maps_[n];
}

QVector<int> World::mapNumbers() const
{
	QVector<int> out;
	for (const MapData &m : maps_)
		if (!m.empty() || started_.contains(m.number))
			out << m.number;
	return out;
}

QVector<int> World::freeMaps() const
{
	QSet<int> led;
	for (const Transition &t : transitions())
		led.insert(t.toMap);
	QVector<int> out;
	for (const MapData &m : maps_)
		if (m.number > 0 && m.empty() && !started_.contains(m.number) && !led.contains(m.number))
			out << m.number;
	return out;
}

bool World::startMap(int m)
{
	if (m <= 0 || m >= int(maps_.size()))
		return false;
	started_.insert(m);
	return true;
}

// AnimFile::getAnimHeader: a 32-bit offset a shape, to 64 offsets of animations, 0 for none.
QSet<int> World::animations(int shape) const
{
	QSet<int> out;
	const QByteArray animFile_ = media_.value(QStringLiteral("STATIC/ANIM.DAT"));
	auto at = [&](qint64 o) { return o >= 0 && o + 4 <= animFile_.size() ? read32(animFile_.constData() + o) : 0; };
	if (const uint32_t header = at(qint64(shape) * 4))
		for (int a = 0; a < 64; a++)
			if (at(qint64(header) + a * 4))
				out.insert(a);
	return out;
}

bool World::load(const QString &dataDir, const QString &savePath, QString *error, const Recovered &recovered)
{
	recovered_ = recovered.files;
	GameFiles files(recovered.files);
	const bool ok = loadFiles(dataDir, savePath, error);
	onDisk_ = files.hashes();
	// What was recovered was made from the files as they were then.
	for (auto h = recovered.madeFrom.cbegin(); h != recovered.madeFrom.cend(); ++h)
		onDisk_.insert(h.key(), h.value());
	return ok;
}

QHash<QString, QByteArray> World::originals(const QString &dataDir, const QString &savePath)
{
	QStringList paths = {findEntry(dataDir, "U8.EXE")};
	const QString statics = findEntry(dataDir, "STATIC"), usecode = findEntry(dataDir, "USECODE");
	for (const char *name : {"FIXED.DAT", "GLOB.FLX", "TYPEFLAG.DAT", "U8SHAPES.FLX"})
		paths << findEntry(statics, QString::fromLatin1(name));
	for (const char *name : {"EUSECODE.FLX", "FUSECODE.FLX", "GUSECODE.FLX"})
		paths << findEntry(usecode, QString::fromLatin1(name));
	for (const QString &path : mediaPaths())
		paths << filePath(dataDir, path);
	QHash<QString, QByteArray> out;
	if (!savePath.isEmpty() && QFileInfo(savePath).isDir())
	{
		for (const char *name : {"NONFIXED.DAT", "ITEMCACH.DAT", "NPCDATA.DAT", "FLAG.DAT", "AVATAR.DAT"})
			paths << findEntry(savePath, QString::fromLatin1(name));
	}
	else
		paths << savePath;
	for (const QString &path : paths)
	{
		QFile f(path + QStringLiteral(".orig"));
		if (!path.isEmpty() && f.open(QIODevice::ReadOnly))
			out.insert(path, f.readAll());
	}
	// The voices. An empty .orig: the game had no such file.
	if (const QString folder = findEntry(dataDir, "SOUND"); !folder.isEmpty())
		for (const QString &name : QDir(folder).entryList({QStringLiteral("*.orig")}, QDir::Files))
		{
			const QString path = QDir(folder).filePath(name.chopped(5));
			QFile f(path + QStringLiteral(".orig"));
			if (!Voices::nameOf(path).isEmpty() && f.open(QIODevice::ReadOnly))
				out.insert(path, f.size() ? f.readAll() : QByteArray());
		}
	// The editor's own files: the game came with none.
	out.insert(QDir(usecode).filePath(QStringLiteral("EUSECODE.notes.json")), QByteArray());
	out.insert(QDir(dataDir).filePath(QStringLiteral("u8edit-names.json")), QByteArray());
	return out;
}

bool World::loadFiles(const QString &dataDir, const QString &savePath, QString *error)
{
	names_.reset();
	fullNames_.reset();
	dataDir_ = dataDir;
	staticDir_ = findEntry(dataDir, "STATIC");
	QString usecodeDir = findEntry(dataDir, "USECODE");
	if (staticDir_.isEmpty() || usecodeDir.isEmpty())
	{
		if (error)
			*error = QStringLiteral("%1 has no STATIC and USECODE folders. Choose the folder Ultima 8 is installed in.")
				.arg(QDir::toNativeSeparators(dataDir));
		return false;
	}
	if (!shapes_.load(staticDir_, error))
		return false;
	usecodePath_ = findEntry(usecodeDir, "EUSECODE.FLX");
	if (!usecode_.load(usecodePath_, error))
		return false;
	usecodeSaved_ = usecode_.file();
	notesPath_ = QDir(QFileInfo(usecodePath_).path()).filePath(QStringLiteral("EUSECODE.notes.json"));
	if (GameFiles::exists(notesPath_))
	{
		QString why;
		if (!ucNotes_.fromJson(readAll(notesPath_), usecode_, &why))
		{
			notesUnread_ = true;
			notes_ += QStringLiteral("The names and comments in %1 could not be read: %2. Saving new ones will put it aside as .unread.\n")
				.arg(notesPath_, why);
		}
		else if (ucNotes_.lost())
			notes_ += QStringLiteral("The names and comments of %1 routines are not shown: EUSECODE.FLX is not the one they were "
				"written for. They are kept in %2.\n").arg(ucNotes_.lost()).arg(QFileInfo(notesPath_).fileName());
	}
	ucNotesSaved_ = ucNotes_;
	*gameNames_ = GameNames();
	gameNamesUnread_ = false;
	if (QString why; hasNamesFile() && !gameNames_->fromJson(readAll(namesPath()), &why))
	{
		gameNamesUnread_ = true;
		notes_ += QStringLiteral("The names in %1 could not be read: %2. Saving new ones will put it aside as .unread.\n")
			.arg(namesPath(), why);
	}
	gameNamesSaved_ = *gameNames_;
	if (!globs_.load(findEntry(staticDir_, "GLOB.FLX"), error))
		return false;
	soundDir_ = findEntry(dataDir, "SOUND");
	voices_.clear();
	if (!soundDir_.isEmpty())
	{
		QStringList paths;
		for (const QString &name : QDir(soundDir_).entryList(QDir::Files))
			paths << QDir(soundDir_).filePath(name);
		for (auto f = recovered_.cbegin(); f != recovered_.cend(); ++f)
			if (QFileInfo(f.key()).path() == soundDir_ && !paths.contains(f.key()))
				paths << f.key();
		for (const QString &path : paths)
			if (const QString name = Voices::nameOf(path); !name.isEmpty())
				if (const QByteArray bytes = readAll(path); !bytes.isEmpty())
					voices_.insert(name, bytes);
	}
	voicesSaved_ = voices_;
	media_.clear();
	for (const QString &path : mediaPaths())
		if (const QByteArray bytes = readAll(filePath(dataDir, path)); !bytes.isEmpty())
			media_.insert(path, bytes);
	mediaSaved_ = media_;
	Flex fixed;
	fixedFile_ = readAll(findEntry(staticDir_, "FIXED.DAT"));
	if (!fixed.setData(fixedFile_, "FIXED.DAT", error))
		return false;

	// The movable items: the saved game asked for, else the one every new game starts from.
	QString source = savePath;
	if (source.isEmpty())
	{
		QString saves = findEntry(dataDir, "SAVEGAME");
		source = saves.isEmpty() ? QString() : findEntry(saves, "U8SAVE.000");
	}
	QByteArray itemCache, npcData;
	if (!source.isEmpty() && QFileInfo(source).isDir())
	{
		saveIsDir_ = true;
		nonFixedFile_ = readAll(findEntry(source, "NONFIXED.DAT"));
		itemCache = readAll(findEntry(source, "ITEMCACH.DAT"));
		npcData = readAll(findEntry(source, "NPCDATA.DAT"));
		flags_ = readAll(findEntry(source, "FLAG.DAT"));
		avatar_ = readAll(findEntry(source, "AVATAR.DAT"));
	}
	else if (!source.isEmpty())
	{
		SaveFile save;
		if (!save.load(source, error))
			return false;
		saveFiles_ = save.files();
		nonFixedFile_ = save.file("NONFIXED.DAT");
		itemCache = save.file("ITEMCACH.DAT");
		npcData = save.file("NPCDATA.DAT");
		flags_ = save.file("FLAG.DAT");
		avatar_ = save.file("AVATAR.DAT");
	}
	flagsInSave_ = !flags_.isEmpty();
	flags_ = flags_.leftJustified(FlagFileSize, '\0', true);	// GlobalFlag::load clears the rest
	flagsDirty_ = false;
	avatarSaved_ = avatar_;
	Flex nonFixed;
	if (!nonFixedFile_.isEmpty())
	{
		if (!nonFixed.setData(nonFixedFile_, "NONFIXED.DAT", error))
			return false;
		saveSource_ = source;
	}
	else
		notes_ += QStringLiteral("No saved game was found, so only the fixed items are shown and can be changed.\n");
	cache_.parse(itemCache);
	npcData_.parse(npcData);

	QString exeError;
	const QString exe = findEntry(dataDir, "U8.EXE");
	if (exe.isEmpty())
		notes_ += QStringLiteral("There is no U8.EXE in the game folder, so weapon, armour and monster statistics cannot be changed.\n");
	else if (!exe_.load(exe, &exeError))
		notes_ += exeError + QLatin1Char('\n');

	const int cachedMap = cache_.valid() ? cache_.mapIn() : -1;
	maps_.resize(MaxMaps);
	for (int m = 0; m < MaxMaps; m++)
	{
		MapData &map = maps_[m];
		map.number = m;
		if (m == 0)
			continue;	// map 0 of NONFIXED.DAT holds the NPCs (ItemCache::saveNpcs)
		loadRecords(map, fixed, m, MapItem::Fixed);
		if (m == cachedMap)
			loadFromCache(map);
		else
			loadRecords(map, nonFixed, m, MapItem::NonFixed);
		const size_t original = map.items.size();
		for (size_t e = 0; e < original; e++)
			if (shapes_.type(map.items[e].shape).family == FamilyGlobEgg)
				expandGlob(map, int(e));
		if (m == cachedMap)
			matchSlots(map);
	}
	loadNpcs(nonFixed);
	for (MapData &m : maps_)
	{
		m.recount();
		if (!m.empty())
			started_.insert(m.number);	// it stays when everything on it is deleted
	}
	if (cachedMap > 0)
		notes_ += QStringLiteral("The game was saved on map %1, so its movable items come from the saved "
			"game's item cache, as the game would load them.\n").arg(cachedMap);
	transitionsStale_ = true;
	return true;
}

// Items in file order; a contained item follows its container, its x the depth it is at
// (ItemCache::loadMapLevel).
void World::loadRecords(MapData &map, const Flex &file, int record, MapItem::Source source)
{
	const char *p = file.data(record);
	const int count = file.size(record) / RecordBytes;
	int container = -1, depth = 0, last = -1;
	for (int i = 0; i < count; i++, p += RecordBytes)
	{
		MapItem it = readRecord(p);
		if (it.shape == 0)
			continue;
		if (int16_t(it.x) < 0 || int16_t(it.y) < 0 || it.z >= ZGone || it.shape >= 2048 ||
			(it.npcNum == 0xff && record != 0))
		{
			map.badCount++;
			continue;
		}
		it.source = source;
		it.record = i;
		if (it.contained())
		{
			if (it.x > depth && last >= 0)
			{
				container = last;
				depth = it.x;
			}
			while (it.x < depth && container >= 0)
			{
				container = map.items[container].parent;
				depth--;
			}
			it.parent = container;
		}
		else
		{
			depth = 0;
			container = -1;
		}
		map.items.push_back(it);
		last = int(map.items.size()) - 1;
		if (it.parent >= 0)
			map.items[it.parent].contents.push_back(last);
	}
}

// The movable items of the map the game was saved on, in the order the game would write them to
// NONFIXED.DAT when it leaves the map (ItemCache::dumpMapLevel): region by region, each region's
// list in order, every item followed by what it holds. NPCs, fixed shapes and disposable items
// (glob items) are not among them.
void World::loadFromCache(MapData &map)
{
	map.fromCache = true;
	std::function<void(int, int)> addTree = [&](int slot, int parent) {
		MapItem it = cache_.slot(slot);
		it.source = MapItem::NonFixed;
		it.record = slot;
		it.slot = slot;
		it.parent = parent;
		map.items.push_back(it);
		const int at = int(map.items.size()) - 1;
		if (parent >= 0)
			map.items[parent].contents.push_back(at);
		for (int c : cache_.contents(slot, shapes_))
			addTree(c, at);
	};
	for (int ry = 0; ry < ItemCacheFile::Regions; ry++)
		for (int rx = 0; rx < ItemCacheFile::Regions; rx++)
			for (int r : cache_.chain(rx, ry))
			{
				const MapItem it = cache_.slot(r);
				if (r < MaxNpcs || it.shape >= 2048 || shapes_.type(it.shape).fixed || (it.flags & FlagDisposable))
					continue;
				addTree(r, -1);
			}
}

// An item as it is on the ground or in what holds it, whatever the running game keeps in its status.
static bool sameThere(const MapItem &a, const MapItem &b, bool holder)
{
	const uint16_t own = FlagInDisplayList | FlagContained | FlagInNpcList | FlagGumpOpen | FlagEthereal | FlagFastArea | FlagHasGump;
	return (a.contained() || b.contained() || a.x == b.x) && a.y == b.y && a.z == b.z && a.shape == b.shape && a.frame == b.frame
		&& ((a.flags ^ b.flags) & ~own) == 0 && (holder || a.quality == b.quality) && a.npcNum == b.npcNum && a.mapNum == b.mapNum;
}

void World::matchSlots(MapData &map)
{
	QMultiHash<quint64, int> there;		// by place and shape
	auto key = [](const MapItem &i) { return quint64(i.x) << 40 | quint64(i.y) << 24 | quint64(i.z) << 16 | i.shape; };
	for (int ry = 0; ry < ItemCacheFile::Regions; ry++)
		for (int rx = 0; rx < ItemCacheFile::Regions; rx++)
			for (int r : cache_.chain(rx, ry))
				if (const MapItem it = cache_.slot(r); r >= MaxNpcs && !(it.flags & FlagDisposable))
					there.insert(key(it), r);
	std::function<void(int)> inside = [&](int i) {
		std::vector<int> held = cache_.contents(map.items[i].slot, shapes_);
		for (int c : map.items[i].contents)
			for (size_t k = 0; k < held.size(); k++)
				if (const MapItem it = cache_.slot(held[k]); it.shape == map.items[c].shape && it.y == map.items[c].y)
				{
					map.items[c].slot = held[k];
					held.erase(held.begin() + long(k));
					inside(c);
					break;
				}
	};
	// First the ones that are just as in the file, then the ones the game has changed since (a door open).
	for (const bool exact : {true, false})
		for (size_t i = 0; i < map.items.size(); i++)
		{
			MapItem &it = map.items[i];
			if (it.source != MapItem::Fixed || it.parent >= 0 || it.slot)
				continue;
			for (auto r = there.find(key(it)); r != there.end() && r.key() == key(it); ++r)
				if (!exact || sameThere(cache_.slot(*r), it, holds(it)))
				{
					it.slot = *r;
					there.erase(r);
					inside(int(i));
					break;
				}
		}
}

QByteArray World::inSaveFile(const char *name) const
{
	if (saveIsDir_)
		return readAll(findEntry(saveSource_, QString::fromLatin1(name)));
	for (const auto &f : saveFiles_)
		if (f.first.compare(QLatin1String(name), Qt::CaseInsensitive) == 0)
			return f.second;
	return {};
}

bool World::gameInProgress() const
{
	return !inSaveFile("KERNEL.DAT").isEmpty() || !inSaveFile("GUMPS.DAT").isEmpty();
}

bool World::changeInPlace(int m, Prepared *out, QString *error) const
{
	const MapData &d = maps_[m];
	ItemCacheFile &cache = out->cache;
	// KERNEL.DAT's record 4 has a bit for each item a process is about (Kernel::quickRefProcessArray).
	Flex kernel;
	kernel.setData(inSaveFile("KERNEL.DAT"), "KERNEL.DAT", nullptr);
	const QByteArray refs = kernel.count() > 4 ? kernel.record(4) : QByteArray();
	auto busy = [&](int r) {
		return (r / 8 < refs.size() && (uint8_t(refs[r / 8]) >> (r & 7) & 1)) || (cache.slot(r).flags & (FlagGumpOpen | FlagHasGump));
	};
	auto refuse = [&](const QString &why) {
		if (error)
			*error = why;
		return false;
	};
	Flex file;
	file.setData(fixedFile_, "FIXED.DAT", nullptr);
	const QByteArray before = file.record(m);
	auto slotOf = [&](int i) { return out->cacheSlots.value(i, d.items[i].slot); };
	auto isEgg = [&](const MapItem &i) { return !i.contained() && shapes_.type(i.shape).family == FamilyGlobEgg; };
	QVector<MapItem> gone, come;		// glob eggs

	// What was deleted, what it held first.
	QVector<int> dead;
	for (size_t i = 0; i < d.items.size(); i++)
		if (const MapItem &it = d.items[i]; it.deleted && it.slot > 0 && (it.source == MapItem::Fixed || it.source == MapItem::NonFixed))
			dead << int(i);
	for (int i : dead)
	{
		const int r = d.items[i].slot;
		if (busy(r))
			return refuse(QStringLiteral("%1 was deleted from map %2, and the open saved game has a script running on it or its window open, "
				"so the game would go on with an item that is gone. Undo that, or make the change in another saved game.")
				.arg(itemName(m, d.items[i])).arg(m));
		if (isEgg(cache.slot(r)))
			gone << cache.slot(r);
	}
	for (int i : dead)
	{
		const int r = d.items[i].slot;
		// What the game put in it since is not in the editor's list when the container is a fixed one.
		for (int c : cache.contents(r, shapes_))
			if (std::none_of(dead.cbegin(), dead.cend(), [&](int k) { return d.items[k].slot == c; }))
			{
				cache.detach(c);
				cache.releaseSlot(c);
			}
	}
	for (int i : dead)
		cache.detach(d.items[i].slot);
	for (int i : dead)
	{
		cache.releaseSlot(d.items[i].slot);
		out->cacheSlots.insert(i, 0);
	}

	bool room = true;
	std::function<void(int, int)> put = [&](int i, int holder) {
		MapItem it = d.items[i];
		int r = slotOf(i);
		const int family = shapes_.type(it.shape).family;
		if ((family == FamilyQuantity || family == FamilyReagent) && it.quality == 0)
			it.quality = 1;
		it.flags = holder ? it.flags | FlagContained : it.flags & ~FlagContained;
		bool changed = true;
		if (it.source == MapItem::Fixed && it.record >= 0 && (it.record + 1) * RecordBytes <= before.size())
		{
			MapItem was = readRecord(before.constData() + it.record * RecordBytes);
			if ((family == FamilyQuantity || family == FamilyReagent) && was.quality == 0)
				was.quality = 1;
			changed = !sameThere(was, it, holds(it)) || was.contained() != it.contained();
			// One the game took away itself stays away.
			if (!changed && !r)
				return;
		}
		else if (r)
			changed = !sameThere(cache.slot(r), it, holds(it));
		const bool fresh = !r;
		if (fresh && !(r = cache.takeSlot()))
		{
			room = false;
			return;
		}
		if (fresh)
			out->cacheSlots.insert(i, r);
		const MapItem old = cache.slot(r);
		const bool elsewhere = fresh || old.contained() != (holder > 0) || (holder ? old.x != holder : changed && (old.x >> 9 != it.x >> 9 || old.y >> 9 != it.y >> 9));
		if (!fresh && changed && isEgg(old))
			gone << old;
		if (elsewhere && !fresh)
			cache.detach(r);
		if (changed || fresh)
			cache.setSlot(r, it, holds(it));
		if (elsewhere)
		{
			if (holder)
				cache.attachTo(r, holder);
			else
				cache.attach(r);
		}
		if (changed && isEgg(it))
			come << it;
		for (int c : it.contents)
			if (!d.items[c].deleted)
				put(c, r);
	};
	for (size_t i = 0; i < d.items.size() && room; i++)
		if (const MapItem &it = d.items[i]; !it.deleted && it.parent < 0 && (it.source == MapItem::Fixed || it.source == MapItem::NonFixed))
			put(int(i), 0);

	// The globs of eggs in the regions the game had loaded are on the ground already.
	for (const MapItem &egg : gone)
		for (const MapItem &g : globItems(egg.quality, egg))
			for (int r : cache.chain(g.x >> 9, g.y >> 9))
				if (const MapItem is = cache.slot(r); r >= MaxNpcs && (is.flags & FlagDisposable) && is.x == g.x && is.y == g.y && is.z == g.z
					&& is.shape == g.shape && !busy(r))
				{
					cache.detach(r);
					cache.releaseSlot(r);
					break;
				}
	for (const MapItem &egg : come)
		if (cache.regionLoaded(egg.x >> 9, egg.y >> 9))
			for (const MapItem &g : globItems(egg.quality, egg))
			{
				const int r = cache.takeSlot();
				if (!r)
				{
					room = false;
					break;
				}
				cache.setSlot(r, g, false);
				cache.attach(r);
			}
	if (!room)
		return refuse(QStringLiteral("The saved game has no room for more items on map %1, which it was saved on.").arg(m));

	// The characters: in the list of the region they stand in, or in their own when they are on another map.
	for (int n = 1; n < MaxNpcs; n++)
	{
		if (cache.slotFree(n))
			continue;
		const MapItem is = cache.slot(n), was = cache_.slot(n);
		const bool here = is.mapNum == m && !is.contained() && is.z < ZGone;
		const bool listed = cache_.regionOf(n) >= 0;
		if (here == listed && (!here || (is.x >> 9 == was.x >> 9 && is.y >> 9 == was.y >> 9)))
			continue;
		if (listed)
		{
			// It is still in the list of where it stood.
			cache.setSlot(n, was, true);
			cache.detach(n);
			cache.setSlot(n, is, true);
		}
		if (here)
			cache.attach(n);
		else
			cache.toNpcList(n);
	}
	return true;
}

// A glob egg stands for a glob: a group of items placed relative to the 512 unit region the egg
// is in, x and y in 2 unit steps and z over the egg's (GlobExpander::expand, item/glob.cpp).
// A glob record is a 16-bit count, then x, y, z, a 16-bit shape and a frame for each item.
// The glob's items are made again from the egg as it is now; the old ones are dropped.
QVector<MapItem> World::globItems(int glob, const MapItem &egg) const
{
	QVector<MapItem> out;
	// ItemCache::loadRegion takes glob 0 for none.
	if (glob <= 0 || glob >= globs_.count())
		return out;
	const char *g = globs_.data(glob);
	const int size = globs_.size(glob);
	if (!g || size < 2)
		return out;
	const int count = read16(g);
	const uint16_t x0 = (egg.x & ~0x1ff) + 1;
	const uint16_t y0 = (egg.y & ~0x1ff) + 1;
	for (int i = 0; i < count && 2 + (i + 1) * 6 <= size; i++)
	{
		const char *r = g + 2 + i * 6;
		MapItem it;
		it.x = uint16_t(uint8_t(r[0]) * 2 + x0);
		it.y = uint16_t(uint8_t(r[1]) * 2 + y0);
		it.z = uint8_t(uint8_t(r[2]) + egg.z);
		it.shape = read16(r + 3);
		it.frame = uint8_t(r[5]);
		it.flags = FlagDisposable | FlagFastOnly;
		it.source = MapItem::Glob;
		it.record = i;
		if (it.shape < 2048)
			out << it;
	}
	return out;
}

int World::freeGlob(int but) const
{
	const QSet<int> used = globsInUse();
	for (int g = 1; g < globs_.count(); g++)
		if (g != but && !used.contains(g) && globs_.size(g) <= 2)
			return g;
	return -1;
}

QHash<int, int> World::globUses() const
{
	QHash<int, int> uses;
	for (const MapData &m : maps_)
		for (const MapItem &it : m.items)
			if (it.source != MapItem::Glob && it.onMap() && shapes_.type(it.shape).family == FamilyGlobEgg)
				uses[it.quality]++;
	return uses;
}

void World::expandGlob(MapData &map, int e)
{
	// What it had put down goes; the places are used again, so that editing does not pile them up.
	std::vector<size_t> places;
	for (size_t i = 0; i < map.items.size(); i++)
		if (map.items[i].source == MapItem::Glob && map.items[i].parent == e)
		{
			map.items[i].deleted = true;
			places.push_back(i);
		}
	const MapItem egg = map.items[e];
	if (!egg.onMap() || egg.source == MapItem::Glob || shapes_.type(egg.shape).family != FamilyGlobEgg)
		return;
	const QVector<MapItem> items = globItems(egg.quality, egg);
	size_t next = 0;
	for (MapItem it : items)
	{
		it.parent = e;
		if (next < places.size())
			map.items[places[next++]] = it;
		else
			map.items.push_back(it);
	}
}

// NPCs live in item slots 1-255, their map in mapNum. A saved game's ITEMCACH.DAT holds the slot
// arrays (ItemCache::save); without it, map 0 of NONFIXED.DAT has them as records, each
// non-contained one an NPC numbered by its npcNum (ItemCache::loadMapLevel).
void World::loadNpcs(const Flex &nonFixed)
{
	if (cache_.valid())
	{
		std::function<void(MapData &, int, int)> addTree = [&](MapData &to, int slot, int parent) {
			MapItem it = cache_.slot(slot);
			it.source = MapItem::Npc;
			it.record = slot;
			it.parent = parent;
			to.items.push_back(it);
			const int at = int(to.items.size()) - 1;
			if (parent >= 0)
				to.items[parent].contents.push_back(at);
			for (int c : cache_.contents(slot, shapes_))
				addTree(to, c, at);
		};
		for (int r = 1; r < MaxNpcs; r++)
		{
			if (cache_.slotFree(r))
				continue;
			const MapItem it = cache_.slot(r);
			if (it.contained() || it.z >= ZGone || it.shape >= 2048)
				continue;
			addTree(maps_[it.mapNum], r, -1);
		}
		return;
	}

	std::function<void(MapData &, const MapData &, int, int)> copyTree;
	copyTree = [&](MapData &to, const MapData &from, int index, int parent) {
		MapItem it = from.items[index];
		std::vector<int> kids = it.contents;
		it.contents.clear();
		it.parent = parent;
		it.record = -1;
		to.items.push_back(it);
		const int at = int(to.items.size()) - 1;
		if (parent >= 0)
			to.items[parent].contents.push_back(at);
		for (int k : kids)
			copyTree(to, from, k, at);
	};
	MapData npcs;
	loadRecords(npcs, nonFixed, 0, MapItem::Npc);
	for (size_t i = 0; i < npcs.items.size(); i++)
	{
		if (npcs.items[i].parent >= 0)
			continue;
		MapItem &it = npcs.items[i];
		copyTree(maps_[it.mapNum], npcs, int(i), -1);
		maps_[it.mapNum].items.back().record = -1;
	}
}

int World::classOf(const MapItem &item) const
{
	if (item.source == MapItem::Npc && !item.contained() && item.record > 0 && item.record < MaxNpcs &&
		!(item.flags & FlagFastOnly))
		return NpcClassBase + item.record;
	if (shapes_.type(item.shape).family == FamilyUsecodeEgg)
		return UsecodeEggClassBase + item.quality;
	return item.shape;
}

QString World::describe(const MapItem &item) const
{
	QString name = usecode_.className(classOf(item));
	if (name.isEmpty())
		name = usecode_.className(item.shape);
	if (name.isEmpty())
		name = familyName(shapes_.type(item.shape).family);
	return QStringLiteral("%1 (shape %2:%3)").arg(name).arg(item.shape).arg(item.frame);
}

QString World::itemName(int map, const MapItem &item, bool full) const
{
	std::unique_ptr<ItemNames> &names = full ? fullNames_ : names_;
	if (!names)
		names = std::make_unique<ItemNames>(*this, full);
	return names->name(map, item);
}

const QVector<Transition> &World::transitions() const
{
	if (transitionsStale_)
		findTransitions();
	return transitions_;
}

void World::findTransitions() const
{
	transitionsStale_ = false;
	transitions_.clear();
	for (const MapData &m : maps_)
	{
		for (size_t i = 0; i < m.items.size(); i++)
		{
			const MapItem &it = m.items[i];
			if (!it.onMap() || shapes_.type(it.shape).family != FamilyTeleportEgg || !EggInfo::sends(it))
				continue;
			Transition t;
			t.kind = Transition::TeleportEgg;
			t.fromMap = m.number;
			t.fromItem = int(i);
			t.toMap = EggInfo::destMap(it);
			t.toEgg = EggInfo::teleportId(it);
			t.toItem = map(t.toMap).receivingEgg(shapes_, t.toEgg);
			if (t.toItem >= 0)
			{
				const MapItem &d = map(t.toMap).items[t.toItem];
				t.x = d.x;
				t.y = d.y;
				t.z = d.z;
			}
			transitions_ << t;
		}
	}

	// Usecode: the class's items say which maps the call can come from; one item a map is
	// enough.
	QSet<int> classes;
	for (const UsecodeTeleport &u : usecode_.teleports())
		classes.insert(u.classId);
	QHash<int, QVector<QPair<int, int>>> placed;	// class: (map, item) for each map
	for (const MapData &m : maps_)
	{
		QSet<int> here;
		for (size_t i = 0; i < m.items.size(); i++)
		{
			if (m.items[i].deleted)
				continue;
			const int c = classOf(m.items[i]);
			if (classes.contains(c) && !here.contains(c))
			{
				here.insert(c);
				placed[c] << qMakePair(m.number, int(i));
			}
		}
	}
	QSet<QString> seen;
	for (const UsecodeTeleport &u : usecode_.teleports())
	{
		Transition t;
		t.kind = u.kind == UsecodeTeleport::ToEgg ? Transition::UsecodeToEgg : Transition::UsecodeNpcTeleport;
		t.classId = u.classId;
		t.toMap = u.map;
		if (u.kind == UsecodeTeleport::ToEgg)
		{
			t.toEgg = u.egg;
			t.toItem = map(t.toMap).receivingEgg(shapes_, t.toEgg);
			if (t.toItem >= 0)
			{
				const MapItem &d = map(t.toMap).items[t.toItem];
				t.x = d.x;
				t.y = d.y;
				t.z = d.z;
			}
		}
		else
		{
			t.x = u.x;
			t.y = u.y;
			t.z = u.z;
		}
		QVector<QPair<int, int>> from = placed.value(u.classId);
		if (from.isEmpty())
			from << qMakePair(-1, -1);
		for (const auto &f : from)
		{
			Transition here = t;
			here.fromMap = f.first;
			here.fromItem = f.second;
			const QString key = QStringLiteral("%1/%2/%3/%4/%5/%6/%7").arg(here.kind).arg(here.fromMap)
				.arg(here.classId).arg(here.toMap).arg(here.toEgg).arg(here.x).arg(here.y);
			if (!seen.contains(key))
			{
				seen.insert(key);
				transitions_ << here;
			}
		}
	}
}

// ---- Changing it ----

QString World::cannotBe(int m, const MapItem &item) const
{
	if (m <= 0)
		return QStringLiteral("Map 0 is where the saved game keeps the characters: nothing else can stand there.");
	if (item.npcNum == 0xff)
		return QStringLiteral("The game throws away an item whose npcNum is 255 (for an egg: X range and Y range both 15).");
	return QString();
}

void World::showRunning(const ItemCacheFile &memory, const QByteArray &flags)
{
	const int m = memory.mapIn();
	if (!memory.valid() || m < 0 || m >= int(maps_.size()))
		return;
	running_ = true;
	if (flags.size() == FlagFileSize && flags != flags_)
	{
		flags_ = flags;
		names_.reset();
		fullNames_.reset();
	}
	MapData &map = maps_[m];
	MapItem none;
	none.deleted = true;
	map.items.assign(ItemCacheFile::Slots, none);
	std::function<void(int, int, bool)> add = [&](int slot, int parent, bool npc) {
		if (!map.items[slot].deleted)
			return;		// in two lists: the game is in the middle of something
		MapItem it = memory.slot(slot);
		const TypeInfo &t = shapes_.type(it.shape);
		it.source = npc ? MapItem::Npc : (it.flags & FlagFastOnly) && (it.flags & FlagDisposable) ? MapItem::Glob
			: t.fixed ? MapItem::Fixed : MapItem::NonFixed;
		it.record = it.slot = slot;
		it.parent = parent;
		map.items[slot] = it;
		for (int c : memory.contents(slot, shapes_))
			if (map.items[c].deleted)
			{
				map.items[slot].contents.push_back(c);
				add(c, slot, npc);
			}
	};
	for (int rx = 0; rx < ItemCacheFile::Regions; rx++)
		for (int ry = 0; ry < ItemCacheFile::Regions; ry++)
			for (int r : memory.chain(rx, ry))
				if (memory.slot(r).shape < 2048)
					add(r, -1, r < MaxNpcs);
	map.recount();
	transitions_.clear();
	transitionsStale_ = false;
}

bool World::showPeople(const QVector<MapItem> &people, int map)
{
	bool changed = false;
	if (!running_ || map < 0 || map >= int(maps_.size()))
		return false;
	auto &items = maps_[map].items;
	for (const MapItem &p : people)
	{
		if (p.slot >= int(items.size()) || items[p.slot].deleted)
			continue;
		MapItem &it = items[p.slot];
		const uint16_t flags = uint16_t((it.flags & ~(FlagInvisible | FlagFlipped)) | (p.flags & (FlagInvisible | FlagFlipped)));
		if (it.x == p.x && it.y == p.y && it.z == p.z && it.shape == p.shape && it.frame == p.frame && it.flags == flags)
			continue;
		it.x = p.x;
		it.y = p.y;
		it.z = p.z;
		it.shape = p.shape;
		it.frame = p.frame;
		it.flags = flags;
		changed = true;
	}
	return changed;
}

QString World::readOnlyReason(int m, int item) const
{
	if (running_)
		return QStringLiteral("This is the running game: things in it can be moved, copied, put in others and taken away. "
			"To change their fields, or what new games have, choose Edited Save above the map.");
	const MapData &d = map(m);
	if (item < 0 || item >= int(d.items.size()))
		return QStringLiteral("No item.");
	const MapItem &it = d.items[item];
	if (it.source == MapItem::Glob)
		return QStringLiteral("This item is part of glob %1, which its glob egg places. Edit the Glob changes "
			"it everywhere it is used; or change or move the egg, or break it apart (Map > Break Apart the Glob Egg) to edit its items one by one.")
			.arg(it.parent >= 0 ? d.items[it.parent].quality : -1);
	if (it.source == MapItem::Npc && !cache_.valid())
		return QStringLiteral("NPCs can only be changed in a saved game that has ITEMCACH.DAT.");
	if (it.source == MapItem::Npc && it.parent >= 0 && !npcData_.valid())
		return QStringLiteral("What NPCs carry can only be changed in a saved game that has NPCDATA.DAT.");
	if (it.source == MapItem::NonFixed && saveSource_.isEmpty())
		return QStringLiteral("There is no saved game to write movable items to.");
	return QString();
}

// Edits to the map the game was saved on also mean taking it out of the item cache, so the
// game loads it from the files again; that is done when saving.
void World::markDirty(int m, int item)
{
	MapData &d = maps_[m];
	const MapItem &top = d.items[d.root(item)];
	switch (top.source)
	{
	case MapItem::Fixed:
		fixedDirty_.insert(m);
		break;
	case MapItem::NonFixed:
		nonFixedDirty_.insert(m);
		break;
	case MapItem::Npc:
		cacheDirty_ = true;
		npcsDirty_.insert(top.record);
		break;
	case MapItem::Glob:
		break;
	}
	// A character has a slot of their own in the cache, which is written there; only one who stands
	// in another region has to be listed anew (setItem).
	if (d.fromCache && top.source != MapItem::Npc)
		nonFixedDirty_.insert(m);
	transitionsStale_ = true;
}

void World::setItem(int m, int item, const MapItem &fields)
{
	MapData &d = maps_[m];
	MapItem &it = d.items[item];
	const bool wasGlobEgg = shapes_.type(it.shape).family == FamilyGlobEgg;
	markDirty(m, item);
	if (d.fromCache && it.source == MapItem::Npc && it.parent < 0 && (it.x >> 9 != fields.x >> 9 || it.y >> 9 != fields.y >> 9))
		nonFixedDirty_.insert(m);
	it.copyRecord(fields);
	// A top-level item whose shape stops or starts being fixed moves to the other file.
	if (it.parent < 0 && (it.source == MapItem::Fixed || it.source == MapItem::NonFixed))
	{
		const MapItem::Source want = shapes_.type(it.shape).fixed ? MapItem::Fixed : MapItem::NonFixed;
		if (want != it.source)
		{
			std::function<void(int)> move = [&](int i) {
				d.items[i].source = want;
				d.items[i].record = -1;
				for (int c : d.items[i].contents)
					move(c);
			};
			move(item);
			markDirty(m, item);
		}
	}
	if (wasGlobEgg || shapes_.type(it.shape).family == FamilyGlobEgg)
		expandGlob(d, item);
	d.recount();
}

int World::moveNpc(int from, int item, int to, QHash<int, int> *there, QHash<int, int> *back)
{
	MapData &a = maps_[from], &b = maps_[to];
	std::vector<int> tree{item};
	for (size_t k = 0; k < tree.size(); k++)
		tree.insert(tree.end(), a.items[tree[k]].contents.begin(), a.items[tree[k]].contents.end());
	for (int i : tree)
		if (!there->contains(i))
		{
			there->insert(i, int(b.items.size()));
			back->insert(int(b.items.size()), i);
			b.items.push_back(MapItem());
		}
	const int record = a.items[item].record;
	for (int i : tree)
	{
		MapItem &old = a.items[i];
		MapItem it = old;
		it.parent = i == item ? -1 : there->value(old.parent);
		it.deletedWith = old.deletedWith < 0 ? -1 : there->value(old.deletedWith, -1);
		for (int &c : it.contents)
			c = there->value(c);
		if (i == item)
			it.mapNum = uint8_t(to);
		b.items[there->value(i)] = it;
		// What stays behind is no slot of the cache any more.
		old.deleted = true;
		old.slot = 0;
		old.deletedWith = -1;
		old.record = 0;
	}
	cacheDirty_ = true;
	npcsDirty_.insert(record);
	for (const MapData *d : {&a, &b})
		if (d->fromCache)
			nonFixedDirty_.insert(d->number);
	transitionsStale_ = true;
	a.recount();
	b.recount();
	return there->value(item);
}

int World::addItem(int m, MapItem item, int parent)
{
	MapData &d = maps_[m];
	item.deleted = false;
	item.contents.clear();
	item.parent = parent;
	item.record = -1;
	item.slot = 0;
	if (parent >= 0)
	{
		item.source = d.items[parent].source;
		item.flags |= FlagContained;
		if (item.source == MapItem::Npc && shapes_.type(item.shape).family == FamilyContainer)
			item.quality = 0;	// the game keeps its first item there
	}
	else
	{
		item.source = shapes_.type(item.shape).fixed ? MapItem::Fixed : MapItem::NonFixed;
		item.flags &= ~FlagContained;
	}
	d.items.push_back(item);
	const int at = int(d.items.size()) - 1;
	if (parent >= 0)
		d.items[parent].contents.push_back(at);
	markDirty(m, at);
	expandGlob(d, at);
	d.recount();
	return at;
}

bool World::findNpc(int n, int *m, int *item) const
{
	for (const MapData &d : maps_)
		for (size_t i = 0; i < d.items.size(); i++)
			if (const MapItem &it = d.items[i]; !it.deleted && it.source == MapItem::Npc && it.parent < 0 && it.record == n)
			{
				*m = d.number;
				*item = int(i);
				return true;
			}
	return false;
}

int World::freeNpc() const
{
	int m, i;
	if (cache_.valid() && npcData_.valid())
		for (int n = FirstNpc; n <= LastNpc; n++)
			// One taken away here is free although the file still has them; but some are there and on no map.
			if (!findNpc(n, &m, &i) && (cache_.slotFree(n) || npcsDirty_.contains(n)))
				return n;
	return -1;
}

int World::freeNpcWithClass() const
{
	int m, i;
	if (cache_.valid() && npcData_.valid())
		for (int n = FirstNpc; n <= LastNpc; n++)
			if (!findNpc(n, &m, &i) && (cache_.slotFree(n) || npcsDirty_.contains(n)) && !usecode_.hasClass(NpcClassBase + n))
				return n;
	return -1;
}

int World::addNpc(int m, MapItem item, int n)
{
	MapData &d = maps_[m];
	item.deleted = false;
	item.contents.clear();
	item.parent = -1;
	item.source = MapItem::Npc;
	item.record = n;
	item.slot = 0;
	item.quality = 0;
	item.npcNum = uint8_t(n);
	item.mapNum = uint8_t(m);
	item.flags &= ~(FlagContained | FlagFastOnly | FlagDisposable);
	const int at = int(d.items.size());
	d.items.push_back(item);
	markDirty(m, at);
	if (d.fromCache)
		nonFixedDirty_.insert(m);
	d.recount();
	return at;
}

void World::setNpcGone(int m, int item, int n, bool gone)
{
	MapData &d = maps_[m];
	d.items[item].record = n;	// a save may have taken it from one who was gone
	setDeleted(m, item, gone);
	if (d.fromCache)
		nonFixedDirty_.insert(m);
}

QVector<int> World::clearMap(int m, int keep)
{
	MapData &d = maps_[m];
	QVector<int> gone;
	for (size_t i = 0; i < d.items.size(); i++)
	{
		MapItem &it = d.items[i];
		if (it.deleted || it.source == MapItem::Npc || (keep >= 0 && d.root(int(i)) == keep))
			continue;
		(it.source == MapItem::Fixed ? fixedDirty_ : nonFixedDirty_).insert(m);
		gone << int(i);
	}
	for (int i : gone)
		d.items[i].deleted = true;
	if (!gone.isEmpty() && d.fromCache)
		nonFixedDirty_.insert(m);
	transitionsStale_ = true;
	d.recount();
	return gone;
}

void World::unclearMap(int m, const QVector<int> &gone)
{
	MapData &d = maps_[m];
	for (int i : gone)
	{
		d.items[i].deleted = false;
		(d.items[i].source == MapItem::Fixed ? fixedDirty_ : nonFixedDirty_).insert(m);
	}
	if (d.fromCache)
		nonFixedDirty_.insert(m);
	transitionsStale_ = true;
	d.recount();
}

void World::setNpcRecord(int n, const QByteArray &record)
{
	npcData_.setRecord(n, record);
	npcDataDirty_ = true;
}

bool World::startsNewGames() const
{
	const QString first = filePath(dataDir_, QStringLiteral("SAVEGAME/U8SAVE.000"));
	return !saveIsDir_ && QFileInfo(first).absoluteFilePath() == QFileInfo(saveSource_).absoluteFilePath();
}

void World::setDeleted(int m, int item, bool deleted)
{
	MapData &d = maps_[m];
	std::function<void(int)> mark = [&](int i) {
		// Brought back, a container has what it had when it went: not what was taken out before.
		if (deleted ? d.items[i].deleted : d.items[i].deletedWith != item)
			return;
		d.items[i].deleted = deleted;
		d.items[i].deletedWith = deleted ? item : -1;
		for (int c : d.items[i].contents)
			mark(c);
	};
	mark(item);
	markDirty(m, item);
	expandGlob(d, item);
	d.recount();
}

int World::wearing(int m, int item, int place) const
{
	const MapData &d = map(m);
	for (int c : d.items[item].contents)
		if (!d.items[c].deleted && worn(d.items[c]) && d.items[c].z == place)
			return c;
	return -1;
}

int World::weight(int m, int item) const
{
	const MapData &d = map(m);
	const MapItem &it = d.items[item];
	const TypeInfo &t = shapes_.type(it.shape);
	const int count = it.quality ? it.quality : 1;
	int w = t.family == FamilyQuantity ? (t.weight * count + 9) / 10 : t.family == FamilyReagent ? t.weight * count : t.weight * 10;
	if (DoorInfo::isKey(it.shape) && it.parent >= 0 && d.items[it.parent].shape == DoorInfo::KeyringShape)
		w = 0;
	for (int c : it.contents)
		if (!d.items[c].deleted)
			w += weight(m, c);
	return w;
}

int World::volume(int m, int item) const
{
	const MapData &d = map(m);
	const MapItem &it = d.items[item];
	const TypeInfo &t = shapes_.type(it.shape);
	const int count = it.quality ? it.quality : 1;
	int own = t.family == FamilyQuantity ? (t.volume * count + 99) / 100 : t.family == FamilyReagent ? (t.volume * count + 9) / 10
		: t.family == FamilyContainer && !t.volume ? 1 : t.volume;
	if (it.flags & FlagInvisible)
		own = 0;
	int inside = 0;
	for (int c : it.contents)
		if (!d.items[c].deleted)
			inside += volume(m, c);
	return std::max(own, inside);
}

int World::capacity(int m, int item) const
{
	const MapItem &it = map(m).items[item];
	if (it.source == MapItem::Npc && it.parent < 0 && it.record > 0 && npcData_.valid())
		return npcData_.get(it.record).str * 40;
	const TypeInfo &t = shapes_.type(it.shape);
	return t.family == FamilyContainer ? (t.volume ? t.volume : 32) : 0;
}

bool World::writeInventory(int m, int npc, ItemCacheFile &cache, NpcDataFile &data, QHash<int, int> *taken, QString *error, bool fresh) const
{
	const MapData &d = map(m);
	// What was taken away first: its slots can be used again.
	std::function<void(int)> release = [&](int i) {
		for (int c : d.items[i].contents)
			release(c);
		if (d.items[i].deleted && d.items[i].record > 0 && !fresh)
		{
			cache.releaseSlot(d.items[i].record);
			taken->insert(i, 0);
		}
	};
	release(npc);
	bool room = true;
	std::function<int(int)> put = [&](int i) {
		const MapItem &it = d.items[i];
		int r = fresh && i != npc ? 0 : it.record;
		if (r <= 0)
		{
			r = cache.takeSlot();
			if (!r)
			{
				room = false;
				return 0;
			}
			taken->insert(i, r);
		}
		cache.setSlot(r, it, holds(it));
		std::vector<int> inside;
		for (int c : it.contents)
			if (!d.items[c].deleted)
				if (const int s = put(c))
					inside.push_back(s);
		if (holds(it))
			cache.setContents(r, inside);
		return r;
	};
	put(npc);
	if (!room)
	{
		if (error)
			*error = QStringLiteral("The saved game has no room for more items.");
		return false;
	}
	if (data.valid())
	{
		int places[NpcDataFile::Worn] = {};
		for (int c : d.items[npc].contents)
		{
			const MapItem &it = d.items[c];
			if (!it.deleted && worn(it) && it.z < NpcDataFile::Worn && !places[it.z])
				places[it.z] = taken->value(c, it.record);
		}
		for (int p = 0; p < NpcDataFile::Worn; p++)
			data.setWorn(d.items[npc].record, p, places[p]);
	}
	return true;
}

QByteArray World::rewriteInventoriesForTest(QByteArray *npcData)
{
	ItemCacheFile cache = cache_;
	NpcDataFile data = npcData_;
	for (const MapData &d : maps_)
		for (size_t i = 0; i < d.items.size(); i++)
			if (d.items[i].source == MapItem::Npc && d.items[i].parent < 0 && d.items[i].record > 0)
			{
				QHash<int, int> taken;
				writeInventory(d.number, int(i), cache, data, &taken, nullptr);
			}
	*npcData = data.bytes();
	return cache.bytes();
}

void World::setNpcStats(int npc, const NpcStats &s)
{
	npcData_.set(npc, s);
	npcDataDirty_ = true;
	if (names_)
		names_->clear();
	if (fullNames_)
		fullNames_->clear();
}

bool World::dirty() const
{
	return !recovered_.isEmpty() || !fixedDirty_.isEmpty() || !nonFixedDirty_.isEmpty() || cacheDirty_ || npcDataDirty_ || flagsDirty_ || avatar_ != avatarSaved_
		|| exe_.dirty() || typesDirty_ || shapesDirty_ || globsDirty_ || usecode_.file() != usecodeSaved_
		|| ucNotes_ != ucNotesSaved_ || *gameNames_ != gameNamesSaved_ || voices_ != voicesSaved_ || media_ != mediaSaved_;
}

int World::flag(int bit, int width) const
{
	return flagIn(flags_, bit, width);
}

int World::flagIn(const QByteArray &bytes, int bit, int width)
{
	if (bit < 0 || width < 1 || width > 16 || bit / 8 + 4 > bytes.size())
		return 0;
	const char *p = bytes.constData() + bit / 8;
	const uint32_t word = read32(p);
	const uint32_t mask = ((1u << width) - 1) << (bit & 7);
	return int(int16_t((word & mask) >> (bit & 7)));
}

void World::setFlag(int bit, int width, int value)
{
	if (bit < 0 || width < 1 || width > 16 || bit / 8 + 4 > flags_.size())
		return;
	char *p = flags_.data() + bit / 8;
	uint32_t word = read32(p);
	const uint32_t mask = ((1u << width) - 1) << (bit & 7);
	word = (word & ~mask) | ((uint32_t(value) << (bit & 7)) & mask);
	for (int i = 0; i < 4; i++)
		p[i] = char((word >> (8 * i)) & 0xff);
	flagsDirty_ = true;
	if (names_)
		names_->clear();
	if (fullNames_)
		fullNames_->clear();
}

void World::setGlobRecord(int glob, const QByteArray &bytes)
{
	if (glob <= 0 || glob >= globs_.count())
		return;
	QVector<QByteArray> records;
	for (int i = 0; i < globs_.count(); i++)
		records << (i == glob ? bytes : globs_.record(i));
	const QByteArray &old = globs_.bytes();
	const bool sizeField = old.size() >= 0x60 && read32(old.constData() + 0x5c) == uint32_t(old.size());
	globs_.setData(buildFlex(old, records, sizeField), QStringLiteral("GLOB.FLX"), nullptr);
	globsDirty_ = true;
	for (MapData &m : maps_)
	{
		bool changed = false;
		for (size_t i = 0; i < m.items.size(); i++)
		{
			const MapItem &it = m.items[i];
			if (!it.deleted && it.source != MapItem::Glob && it.quality == glob &&
				shapes_.type(it.shape).family == FamilyGlobEgg)
			{
				expandGlob(m, int(i));
				changed = true;
			}
		}
		if (!changed)
			continue;
		m.recount();
		// The saved game holds what the globs near the Avatar put down: it is loaded again.
		if (m.fromCache)
			nonFixedDirty_.insert(m.number);
	}
}

int World::findGlob(const QByteArray &bytes) const
{
	for (int i = 1; i < globs_.count(); i++)
		if (globs_.size(i) == bytes.size() && globs_.record(i) == bytes)
			return i;
	return -1;
}

QSet<int> World::globsInUse() const
{
	QSet<int> used;
	for (const MapData &m : maps_)
		for (const MapItem &it : m.items)
			if (it.source != MapItem::Glob && shapes_.type(it.shape).family == FamilyGlobEgg)
				used.insert(it.quality);
	return used;
}

QByteArray World::encodeGlob(const QVector<MapItem> &items, const MapItem &egg)
{
	QByteArray out;
	out.append(char(items.size() & 0xff));
	out.append(char((items.size() >> 8) & 0xff));
	const int x0 = (egg.x & ~0x1ff) + 1, y0 = (egg.y & ~0x1ff) + 1;
	for (const MapItem &it : items)
	{
		out.append(char(std::clamp((int(it.x) - x0) >> 1, 0, 255)));
		out.append(char(std::clamp((int(it.y) - y0) >> 1, 0, 255)));
		out.append(char(uint8_t(it.z - egg.z)));
		out.append(char(it.shape & 0xff));
		out.append(char(it.shape >> 8));
		out.append(char(it.frame));
	}
	return out;
}

int World::globEggShape() const
{
	for (int s = 0; s < shapes_.count(); s++)
		if (shapes_.type(s).family == FamilyGlobEgg)
			return s;
	return -1;
}

QHash<int, QVector<int>> World::globEggsBySquare(int m) const
{
	QHash<int, QVector<int>> out;
	const auto &items = map(m).items;
	for (size_t i = 0; i < items.size(); i++)
		if (items[i].source != MapItem::Glob && items[i].onMap() && shapes_.type(items[i].shape).family == FamilyGlobEgg)
			out[squareOf(items[i].x, items[i].y)] << int(i);
	return out;
}

int World::mapItemLimit()
{
	return MapItemLimit;
}

int World::savedItemCount(int m) const
{
	int count = 0;
	for (const MapItem &it : map(m).items)
		count += !it.deleted && it.source != MapItem::Glob;
	return count;
}

QString World::shapeUse(int shape) const
{
	// Items taken away count: undo brings them back.
	for (const MapData &m : maps_)
		for (const MapItem &it : m.items)
			if (it.shape == shape)
				return QObject::tr("map %1 has items of it").arg(m.number);
			else if (it.source != MapItem::Glob && it.parent < 0 && shapes_.type(it.shape).family == FamilyMonsterEgg && EggInfo::monsterShape(it) == shape)
				return QObject::tr("a monster egg on map %1 makes it").arg(m.number);
	for (int g = 0; g < globs_.count(); g++)
		for (int at = 2; at + 6 <= globs_.size(g); at += 6)
			if (read16(globs_.data(g) + at + 3) == shape)
				return QObject::tr("glob %1 has it").arg(g);
	if (shape < NpcClassBase && usecode_.hasClass(shape))
		return QObject::tr("it has a script");
	for (const MonsterStats &m : exe_.monsters)
		if (m.shape == shape)
			return QObject::tr("it is a monster's");
	return QString();
}

void World::setShapeType(int shape, const TypeInfo &type)
{
	shapes_.setType(shape, type);
	typesDirty_ = true;
}

bool World::setShapeFrames(int shape, const QVector<Frame> &frames, QString *error)
{
	if (!shapes_.setFrames(shape, frames, error))
		return false;
	shapesDirty_ = true;
	return true;
}

QStringList World::pendingFiles() const
{
	QStringList out;
	if (!fixedDirty_.isEmpty())
		out << QStringLiteral("STATIC/FIXED.DAT");
	if (!nonFixedDirty_.isEmpty() || cacheDirty_ || npcDataDirty_ || flagsDirty_ || avatar_ != avatarSaved_)
		out << QDir(dataDir_).relativeFilePath(saveSource_);
	if (exe_.dirty())
		out << QStringLiteral("U8.EXE");
	if (typesDirty_)
		out << QStringLiteral("STATIC/TYPEFLAG.DAT");
	if (shapesDirty_)
		out << QStringLiteral("STATIC/U8SHAPES.FLX");
	if (globsDirty_)
		out << QStringLiteral("STATIC/GLOB.FLX");
	for (const QString &name : changedVoices())
		out << Voices::fileName(name);
	for (const QString &path : media_.keys())
		if (media_[path] != mediaSaved_.value(path))
			out << path;
	if (usecode_.file() != usecodeSaved_)
		out << QStringLiteral("USECODE/EUSECODE.FLX");
	if (ucNotes_ != ucNotesSaved_)
		out << QStringLiteral("USECODE/EUSECODE.notes.json");
	if (*gameNames_ != gameNamesSaved_)
		out << QStringLiteral("u8edit-names.json");
	for (auto f = recovered_.cbegin(); f != recovered_.cend(); ++f)
	{
		QString name = QDir(dataDir_).relativeFilePath(f.key());
		if (saveIsDir_ && f.key().startsWith(saveSource_ + QLatin1Char('/')))
			name = QDir(dataDir_).relativeFilePath(saveSource_);
		if (!out.contains(name, Qt::CaseInsensitive))
			out << name;
	}
	return out;
}

// A map's items for one file: those on the map in their order, each followed by what it holds
// with x set to its depth, as dumpMapLevel writes them.
QByteArray World::serialize(const MapData &map, MapItem::Source source) const
{
	QByteArray out;
	std::function<void(int, int)> put = [&](int i, int depth) {
		MapItem it = map.items[i];
		bool holds = false;
		for (int c : it.contents)
			holds |= !map.items[c].deleted;
		const int family = shapes_.type(it.shape).family;
		if ((family == FamilyQuantity || family == FamilyReagent) && it.quality == 0)
			it.quality = 1;
		if (holds)
			it.quality = 0;
		it.flags &= ~(FlagGumpOpen | FlagHasGump);
		if (depth > 0)
		{
			it.x = uint16_t(depth);
			it.flags |= FlagContained;
		}
		else
			it.flags &= ~FlagContained;
		writeRecord(out, it);
		for (int c : map.items[i].contents)
			if (!map.items[c].deleted)
				put(c, depth + 1);
	};
	for (size_t i = 0; i < map.items.size(); i++)
	{
		const MapItem &it = map.items[i];
		if (!it.deleted && it.parent < 0 && it.source == source)
			put(int(i), 0);
	}
	return out;
}

// A flex file with new records, its header kept: the count, and (for FIXED.DAT) the size and the
// checksum FlexFile::getChecksum would give: the signed sum of the bytes from the end of the
// header to 0x80 before the end of the file.
QByteArray World::rebuildFlex(const QByteArray &original, const QVector<QByteArray> &records, bool fileSizeField)
{
	return buildFlex(original, records, fileSizeField);
}

bool World::backup(const QString &path, QString *error)
{
	const QString orig = path + QStringLiteral(".orig");
	if (QFile::exists(orig) && savedGame(path) && writtenSince(path))
	{
		// The game has saved here since: what is kept is of another game than this one.
		QString old = path + QStringLiteral(".orig.old");
		for (int n = 2; QFile::exists(old); n++)
			old = path + QStringLiteral(".orig.old%1").arg(n);
		if (!QFile::rename(orig, old))
		{
			if (error)
				*error = QStringLiteral("Cannot keep a copy of %1 as %2").arg(orig, old);
			return false;
		}
	}
	if (QFile::exists(orig) || (!QFile::exists(path) && Voices::nameOf(path).isEmpty()))
		return true;
	QFile none(orig);
	if (QFile::exists(path) ? !QFile::copy(path, orig) : !none.open(QIODevice::WriteOnly))
	{
		if (error)
			*error = QStringLiteral("Cannot keep a copy of %1 as %2").arg(path, orig);
		return false;
	}
	return true;
}

// A file the game writes itself. Beside its .orig a small .sum has the hash of what the editor wrote last.
bool World::savedGame(const QString &path)
{
	static const QRegularExpression name(QStringLiteral("^U8SAVE\\.\\d+$"), QRegularExpression::CaseInsensitiveOption);
	const QFileInfo f(path);
	return name.match(f.fileName()).hasMatch() || f.dir().dirName().compare(QLatin1String("GAMEDAT"), Qt::CaseInsensitive) == 0;
}

bool World::writtenSince(const QString &path)
{
	const QByteArray ours = readAll(path + QStringLiteral(".orig.sum")).trimmed(), now = GameFiles::hashOf(path).toHex();
	return !ours.isEmpty() && ours != now && now != GameFiles::hashOf(path + QStringLiteral(".orig")).toHex();
}

bool World::writeAll(const QVector<QPair<QString, QByteArray>> &wanted, QString *error)
{
	QVector<QPair<QString, QByteArray>> files = wanted;
	for (auto &f : files)
		if (QFileInfo(f.first).isSymLink() && QFile::exists(f.first))
			f.first = QFileInfo(f.first).canonicalFilePath();	// the file, not the link, is what changes
	auto temp = [](const QString &path) { return path + QStringLiteral(".u8edit-new"); };
	auto aside = [](const QString &path) { return path + QStringLiteral(".u8edit-old"); };
	auto fail = [&](const QString &why) {
		for (const auto &f : files)
			QFile::remove(temp(f.first));
		if (error)
			*error = why;
		return false;
	};
	for (const auto &[path, bytes] : files)
	{
		QFile::remove(temp(path));
		QFile f(temp(path));
		if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.flush())
			return fail(QStringLiteral("Cannot write %1: %2. Nothing was saved.").arg(path, f.errorString()));
		f.close();
		if (f.error() != QFileDevice::NoError || QFileInfo(temp(path)).size() != bytes.size())
			return fail(QStringLiteral("Cannot write %1: %2. Nothing was saved.").arg(path, f.errorString()));
	}
	// Now only names change. Should one fail, the ones before it get their old files back.
	for (int i = 0; i < files.size(); i++)
	{
		const QString &path = files[i].first;
		const bool was = QFile::exists(path);
		QFileDevice::Permissions mode = was ? QFile::permissions(path) : QFileDevice::Permissions();
		if (was)	// installed game files are often read-only
			QFile::setPermissions(path, mode |= QFileDevice::WriteOwner);
		QFile::remove(aside(path));
		bool ok = !was || QFile::rename(path, aside(path));
		if (ok && !QFile::rename(temp(path), path))
		{
			ok = false;
			if (was)
				QFile::rename(aside(path), path);
		}
		if (ok)
		{
			if (was)
				QFile::setPermissions(path, mode);
			continue;
		}
		QStringList left;
		for (int k = i - 1; k >= 0; k--)
		{
			const QString &back = files[k].first;
			const bool had = QFile::exists(aside(back));
			if (!QFile::remove(back) || (had && !QFile::rename(aside(back), back)))
				left << (had ? QStringLiteral("%1 (what it was is in %2)").arg(back, aside(back)) : back);
		}
		return fail(left.isEmpty() ? QStringLiteral("Cannot replace %1. Nothing was saved.").arg(path)
			: QStringLiteral("Cannot replace %1, and these could not be put back as they were: %2").arg(path, left.join(QStringLiteral(", "))));
	}
	for (const auto &f : files)
		QFile::remove(aside(f.first));
	return true;
}

// Everything a save writes, worked out before anything is written.
bool World::prepare(Prepared *out, bool strict, QString *error) const
{
	if (strict)
		for (int m : fixedDirty_ + nonFixedDirty_)
		{
			const int count = savedItemCount(m);
			if (count > MapItemLimit)
			{
				if (error)
					*error = QStringLiteral("Map %1 has %2 items; the game cannot load more than about %3 at once.")
						.arg(m).arg(count).arg(MapItemLimit);
				return false;
			}
		}
	auto put = [&](const QString &path, const QByteArray &bytes, bool gameFile = true) {
		out->files.append({path, bytes, gameFile});
	};

	// The map the saved game was made on is in its item cache, which is what the game loads: a
	// change to that map is made there too, by loading it again from the records written here.
	const int cached = cache_.valid() ? cache_.mapIn() : -1;
	const bool reload = cached > 0 && (fixedDirty_.contains(cached) || nonFixedDirty_.contains(cached));
	QSet<int> nonFixedDirty = nonFixedDirty_;
	if (reload)
		nonFixedDirty.insert(cached);

	const QString fixedPath = findEntry(staticDir_, "FIXED.DAT");
	out->fixed = fixedFile_;
	if (!fixedDirty_.isEmpty())
	{
		Flex fixed;
		fixed.setData(fixedFile_, "FIXED.DAT", nullptr);
		QVector<QByteArray> records;
		for (int m = 0; m < fixed.count(); m++)
			records << (fixedDirty_.contains(m) ? serialize(maps_[m], MapItem::Fixed) : fixed.record(m));
		out->fixed = rebuildFlex(fixedFile_, records, true);
		put(fixedPath, out->fixed);
	}

	out->nonFixed = nonFixedFile_;
	out->cache = cache_;
	out->npcs = npcData_;
	out->save = saveFiles_;
	if (!nonFixedDirty.isEmpty() || cacheDirty_ || npcDataDirty_ || flagsDirty_ || avatar_ != avatarSaved_)
	{
		Flex nonFixed;
		nonFixed.setData(nonFixedFile_, "NONFIXED.DAT", nullptr);
		QVector<QByteArray> records;
		for (int m = 0; m < nonFixed.count(); m++)
			records << (nonFixedDirty.contains(m) ? serialize(maps_[m], MapItem::NonFixed) : nonFixed.record(m));
		if (!nonFixedDirty.isEmpty())
			out->nonFixed = rebuildFlex(nonFixedFile_, records, false);
		// Who was taken away goes first: another may have the number now.
		if (out->cache.valid())
			for (const MapData &d : maps_)
				for (size_t i = 0; i < d.items.size(); i++)
					if (const MapItem &it = d.items[i]; it.deleted && it.source == MapItem::Npc && it.parent < 0 && it.record > 0 && npcsDirty_.contains(it.record))
					{
						out->cache.releaseNpc(it.record, shapes_);
						std::function<void(int)> gone = [&](int k) {
							out->given[d.number].insert(k, 0);
							for (int c : d.items[k].contents)
								gone(c);
						};
						gone(int(i));
					}
		if (out->cache.valid())
			for (const MapData &d : maps_)
				for (size_t i = 0; i < d.items.size(); i++)
				{
					const MapItem &it = d.items[i];
					if (it.source == MapItem::Npc && it.parent < 0 && !it.deleted && it.record > 0 && out->cache.slotFree(it.record))
					{
						if (!out->cache.takeNpc(it.record))
						{
							if (error)
								*error = QStringLiteral("The saved game has no place for character %1.").arg(it.record);
							return false;
						}
						// What they carried has no slots any more.
						if (!writeInventory(d.number, int(i), out->cache, out->npcs, &out->given[d.number], error, true))
							return false;
						out->cache.toNpcList(it.record);
						continue;
					}
					if (it.source == MapItem::Npc && it.parent < 0 && !it.deleted && it.record > 0 && npcsDirty_.contains(it.record)
						&& !writeInventory(d.number, int(i), out->cache, out->npcs, &out->given[d.number], error))
						return false;
				}
		const bool npcsChanged = npcDataDirty_ || out->npcs.bytes() != npcData_.bytes();
		if (reload)
		{
			Flex fixed;
			fixed.setData(out->fixed, "FIXED.DAT", nullptr);
			if (!gameInProgress())
				out->cache.reloadMap(cached, fixed.record(cached), records[cached], shapes_);
			else if (!changeInPlace(cached, out, error))
				return false;
			out->from.append(fixedPath);
		}
		const bool cacheChanged = reload || cacheDirty_;

		if (saveIsDir_)
		{
			if (!nonFixedDirty.isEmpty())
				put(findEntry(saveSource_, "NONFIXED.DAT"), out->nonFixed);
			if (cacheChanged)
				put(findEntry(saveSource_, "ITEMCACH.DAT"), out->cache.bytes());
			if (npcsChanged)
				put(findEntry(saveSource_, "NPCDATA.DAT"), out->npcs.bytes());
			if (flagsDirty_)
			{
				const QString path = findEntry(saveSource_, "FLAG.DAT");
				put(path.isEmpty() ? QDir(saveSource_).filePath("FLAG.DAT") : path, flags_);
			}
			if (avatar_ != avatarSaved_)
				put(findEntry(saveSource_, "AVATAR.DAT"), avatar_);
		}
		else
		{
			bool flagsIn = false;
			for (auto &f : out->save)
			{
				if (f.first.compare("NONFIXED.DAT", Qt::CaseInsensitive) == 0)
					f.second = out->nonFixed;
				else if (f.first.compare("ITEMCACH.DAT", Qt::CaseInsensitive) == 0 && cacheChanged)
					f.second = out->cache.bytes();
				else if (f.first.compare("NPCDATA.DAT", Qt::CaseInsensitive) == 0 && npcsChanged)
					f.second = out->npcs.bytes();
				else if (f.first.compare("FLAG.DAT", Qt::CaseInsensitive) == 0 && flagsDirty_)
				{
					f.second = flags_;
					flagsIn = true;
				}
				else if (f.first.compare("AVATAR.DAT", Qt::CaseInsensitive) == 0 && avatar_ != avatarSaved_)
					f.second = avatar_;
			}
			// A new game's saved game has no FLAG.DAT; the game reads one when it is there.
			if (flagsDirty_ && !flagsIn)
				out->save.append({QStringLiteral("FLAG.DAT"), flags_});
			put(saveSource_, SaveFile::build(out->save));
		}
	}

	if (exe_.dirty())
		put(exe_.path(), exe_.encode());
	if (typesDirty_)
		put(findEntry(staticDir_, "TYPEFLAG.DAT"), shapes_.typeFile());
	if (shapesDirty_)
		put(findEntry(staticDir_, "U8SHAPES.FLX"), shapes_.shapeFile());
	if (globsDirty_)
		put(findEntry(staticDir_, "GLOB.FLX"), globs_.bytes());
	for (const QString &name : changedVoices())
		put(filePath(dataDir_, Voices::fileName(name)), voices_.contains(name) ? voices_[name] : Voices::build({}));
	for (const QString &path : media_.keys())
		if (media_[path] != mediaSaved_.value(path))
			put(filePath(dataDir_, path), media_[path]);
	const bool code = usecode_.file() != usecodeSaved_;
	if (code)
		put(usecodePath_, usecode_.file());
	// The notes say what each routine does, so they are written with the code as well.
	if (ucNotes_ != ucNotesSaved_ || (code && !ucNotes_.empty()))
	{
		put(notesPath_, ucNotes_.toJson(usecode_), false);
		out->from.append(usecodePath_);
	}
	if (*gameNames_ != gameNamesSaved_ || (!gameNames_->empty() && !hasNamesFile()))
		put(namesPath(), gameNames_->toJson(), false);
	// What was recovered and is not made again above.
	for (auto f = recovered_.cbegin(); f != recovered_.cend(); ++f)
		if (std::none_of(out->files.cbegin(), out->files.cend(), [&](const Prepared::File &o) { return o.path == f.key(); }))
			put(f.key(), f.value(), f.key() != notesPath_ && f.key() != namesPath());
	return true;
}

bool World::unsavedWork(Recovered *out, QString *error) const
{
	Prepared p;
	if (!prepare(&p, false, error))
		return false;
	for (const Prepared::File &f : p.files)
		out->files.insert(f.path, f.bytes);
	out->madeFrom = onDisk_;
	return true;
}

QStringList World::changedOnDisk() const
{
	QStringList out;
	for (auto f = onDisk_.cbegin(); f != onDisk_.cend(); ++f)
		if (GameFiles::hashOf(f.key()) != f.value())
			out << f.key();
	out.sort();
	return out;
}

bool World::save(QString *error, bool overOthers)
{
	inTheWay_.clear();
	Prepared p;
	if (!prepare(&p, true, error))
		return false;

	// Another program's changes since the files were read would be lost. (from: files that what is
	// written was made from.)
	QSet<QString> others;
	for (const Prepared::File &f : p.files)
		if (GameFiles::hashOf(f.path) != onDisk_.value(f.path))
			others.insert(f.path);
	QSet<QString> all = others;
	for (const QString &path : p.from)
		if (GameFiles::hashOf(path) != onDisk_.value(path))
			all.insert(path);
	if (!all.isEmpty() && !overOthers)
	{
		inTheWay_ = all.values();
		inTheWay_.sort();
		if (error)
			*error = QStringLiteral("Changed by another program since it was read: %1").arg(inTheWay_.join(QStringLiteral(", ")));
		return false;
	}

	for (const Prepared::File &f : p.files)
	{
		if (others.contains(f.path) && !keepOther(f.path, error))
			return false;
		if (f.gameFile && !backup(f.path, error))
			return false;
		if (((f.path == notesPath_ && notesUnread_) || (f.path == namesPath() && gameNamesUnread_)) && !putAside(f.path, error))
			return false;
	}
	QVector<QPair<QString, QByteArray>> writes;
	for (const Prepared::File &f : p.files)
		writes.append({f.path, f.bytes});
	for (const Prepared::File &f : p.files)
		if (f.gameFile && savedGame(f.path))
			writes.append({f.path + QStringLiteral(".orig.sum"), GameFiles::hash(f.bytes).toHex()});
	if (!writeAll(writes, error))
		return false;
	for (const Prepared::File &f : p.files)
	{
		onDisk_.insert(f.path, GameFiles::hash(f.bytes));
		if (f.path == notesPath_)
			notesUnread_ = false;
		if (f.path == namesPath())
			gameNamesUnread_ = false;
	}

	fixedFile_ = p.fixed;
	nonFixedFile_ = p.nonFixed;
	cache_ = p.cache;
	npcData_ = p.npcs;
	saveFiles_ = p.save;
	for (auto g = p.given.cbegin(); g != p.given.cend(); ++g)
		for (auto s = g->cbegin(); s != g->cend(); ++s)
			maps_[g.key()].items[s.key()].record = s.value() ? s.value() : -1;
	// Every record's place as the files have them now.
	for (int m : fixedDirty_ + nonFixedDirty_)
		for (MapItem::Source source : {MapItem::Fixed, MapItem::NonFixed})
		{
			MapData &d = maps_[m];
			if (source == MapItem::NonFixed && d.fromCache)
				continue;
			int n = 0;
			for (MapItem &i : d.items)
				if (i.source == source && i.deleted)
					i.record = -1;
			std::function<void(int)> number = [&](int i) {
				d.items[i].record = n++;
				for (int c : d.items[i].contents)
					if (!d.items[c].deleted)
						number(c);
			};
			for (size_t i = 0; i < d.items.size(); i++)
				if (d.items[i].source == source && d.items[i].parent < 0 && !d.items[i].deleted)
					number(int(i));
		}
	if (const int m = cache_.valid() ? cache_.mapIn() : -1; m > 0 && fixedDirty_.contains(m) | nonFixedDirty_.contains(m))
	{
		MapData &d = maps_[m];
		if (gameInProgress())
			for (auto s = p.cacheSlots.cbegin(); s != p.cacheSlots.cend(); ++s)
			{
				d.items[s.key()].slot = s.value();
				if (d.items[s.key()].source == MapItem::NonFixed)
					d.items[s.key()].record = s.value() ? s.value() : -1;
			}
	}
	fixedDirty_.clear();
	nonFixedDirty_.clear();
	npcsDirty_.clear();
	cacheDirty_ = npcDataDirty_ = false;
	if (flagsDirty_)
		flagsInSave_ = true;
	flagsDirty_ = false;
	avatarSaved_ = avatar_;
	exe_.saved();
	typesDirty_ = shapesDirty_ = globsDirty_ = false;
	for (const QString &name : changedVoices())
		if (!voices_.contains(name))
			voices_.insert(name, Voices::build({}));
	voicesSaved_ = voices_;
	mediaSaved_ = media_;
	usecodeSaved_ = usecode_.file();
	ucNotesSaved_ = ucNotes_;
	gameNamesSaved_ = *gameNames_;
	recovered_.clear();
	return true;
}

bool World::keepOther(const QString &path, QString *error)
{
	QString aside = path + QStringLiteral(".outside");
	for (int n = 2; QFile::exists(aside); n++)
		aside = path + QStringLiteral(".outside%1").arg(n);
	if (!QFile::exists(path) || QFile::copy(path, aside))
		return true;
	if (error)
		*error = QStringLiteral("Cannot keep a copy of %1 as %2").arg(path, aside);
	return false;
}

QString World::namesPath() const
{
	return QDir(dataDir_).filePath(QStringLiteral("u8edit-names.json"));
}

bool World::hasNamesFile() const
{
	return GameFiles::exists(namesPath()) || !recovered_.value(namesPath()).isNull();
}

bool World::putAside(const QString &path, QString *error)
{
	QString aside = path + QStringLiteral(".unread");
	for (int n = 2; QFile::exists(aside); n++)
		aside = path + QStringLiteral(".unread%1").arg(n);
	if (!QFile::exists(path) || QFile::rename(path, aside))
		return true;
	if (error)
		*error = QStringLiteral("Cannot put %1 aside").arg(path);
	return false;
}

QStringList World::mediaPaths()
{
	return {QStringLiteral("SOUND/MUSIC.FLX"), QStringLiteral("SOUND/SOUND.FLX"), QStringLiteral("STATIC/EINTRO.SKF"), QStringLiteral("STATIC/ENDGAME.SKF"),
		QStringLiteral("STATIC/ANIM.DAT"), QStringLiteral("STATIC/U8GUMPS.FLX"), QStringLiteral("STATIC/GUMPAGE.DAT"), QStringLiteral("STATIC/U8MOUSE.SHP"),
		QStringLiteral("STATIC/U8FONTS.FLX"), QStringLiteral("STATIC/U8PAL.PAL"), QStringLiteral("STATIC/XFORMPAL.DAT"), QStringLiteral("STATIC/WPNOVLAY.DAT"),
		QStringLiteral("STATIC/ECREDITS.DAT"), QStringLiteral("STATIC/QUOTES.DAT")};
}

void World::setMedia(const QString &path, const QByteArray &bytes)
{
	media_.insert(path, bytes);
	if (path == QLatin1String("STATIC/U8PAL.PAL"))
		shapes_.setPalette(bytes);
}

void World::setVoiceFile(const QString &name, const QByteArray &bytes)
{
	if (bytes.isNull())
		voices_.remove(name);
	else
		voices_.insert(name, bytes);
}

QStringList World::changedVoices() const
{
	QStringList out;
	for (auto v = voices_.cbegin(); v != voices_.cend(); ++v)
		if (voicesSaved_.value(v.key()) != v.value())
			out << v.key();
	for (auto v = voicesSaved_.cbegin(); v != voicesSaved_.cend(); ++v)
		if (!voices_.contains(v.key()))
			out << v.key();
	return out;
}

bool World::setShapeRecords(const QMap<int, QByteArray> &records)
{
	if (!shapes_.setRecords(records))
		return false;
	shapesDirty_ = true;
	return true;
}

bool World::setUsecodeFile(const QByteArray &file, QString *error)
{
	const QByteArray before = usecode_.file();
	if (file == before)
		return true;
	if (!usecode_.setData(file, error))
	{
		usecode_.setData(before, nullptr);
		return false;
	}
	// What was read from the code: names and transitions.
	names_.reset();
	fullNames_.reset();
	transitionsStale_ = true;
	return true;
}
