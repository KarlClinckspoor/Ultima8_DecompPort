// The game world as the data files describe it: every map's items, the ways between maps, and
// the statistics the game keeps elsewhere. It can be changed and written back.
#pragma once

#include <QHash>
#include <QMap>
#include <QSet>
#include <QString>
#include <QVector>

#include <cstdint>
#include <memory>
#include <vector>

#include "data/flex.h"
#include "data/gamenames.h"
#include "data/gametables.h"
#include "data/itemnames.h"
#include "data/itemcache.h"
#include "data/shapes.h"
#include "data/ucnotes.h"
#include "data/usecode.h"

// Item status bits (item/item.h, item/itemcach.cpp).
enum ItemFlag : uint16_t
{
	FlagInDisplayList = 0x0001,
	FlagDisposable = 0x0002,
	FlagOwned = 0x0004,
	FlagContained = 0x0008,
	FlagInvisible = 0x0010,
	FlagFlipped = 0x0020,
	FlagInNpcList = 0x0040,
	FlagFastOnly = 0x0080,
	FlagGumpOpen = 0x0100,
	FlagEquipped = 0x0200,
	FlagEthereal = 0x0800,
	FlagFastArea = 0x2000,
	FlagHasGump = 0x8000,
};

QString flagNames(uint16_t flags);

// One item: the 16-byte record of FIXED.DAT, NONFIXED.DAT and the item cache (OneItem,
// item/glob.h), and where the editor found it.
struct MapItem
{
	enum Source { Fixed, NonFixed, Glob, Npc };

	uint16_t x = 0, y = 0;
	uint8_t z = 0;
	uint16_t shape = 0;
	uint8_t frame = 0;
	uint16_t flags = 0;
	uint16_t quality = 0;
	uint8_t npcNum = 0;
	uint8_t mapNum = 0;
	uint16_t next = 0;

	Source source = Fixed;
	int record = -1;	// its place in its file's map record, the slot it had in the item cache, or -1
	int parent = -1;	// the container holding it, or the glob egg that made it
	std::vector<int> contents;
	bool deleted = false;	// kept in the list so other items' indices stay put
	int deletedWith = -1;	// the item whose deletion took it: itself, or what held it

	bool contained() const { return flags & FlagContained; }
	bool flipped() const { return flags & FlagFlipped; }
	bool onMap() const { return !deleted && !contained() && z < 0xfb; }
	// The fields of the record, without where it came from.
	bool sameRecord(const MapItem &o) const;
	void copyRecord(const MapItem &o);
};

// A teleport egg's fields (item/egg.cpp): frame 0 sends, frame 1 receives. A sender's egg id
// (mapNum) is the map it goes to and its quality's low byte the receiving egg's number; the
// quality's high byte asks for a fade. The hatch range is in the npcNum byte, x in the high
// nibble, y in the low, in 32 unit steps either side.
struct EggInfo
{
	static int xRange(const MapItem &i) { return i.npcNum >> 4; }
	static int yRange(const MapItem &i) { return i.npcNum & 0xf; }
	static bool sends(const MapItem &i) { return i.frame == 0; }
	static int teleportId(const MapItem &i) { return i.quality & 0xff; }
	static int destMap(const MapItem &i) { return i.mapNum; }
	// Monster eggs (item/monegg.cpp).
	static int monsterShape(const MapItem &i) { return i.quality & 0x7ff; }
	static int monsterProb(const MapItem &i) { return i.quality >> 11; }
	static int monsterCount(const MapItem &i) { return i.npcNum & 7; }
	static int monsterActivity(const MapItem &i) { return i.mapNum & 7; }
	static int monsterId(const MapItem &i) { return i.mapNum >> 3; }
};

// Doors and keys, as the keyring's use routine (usecode class KEYRING 79) reads them: a key
// (KEY 82) opens a door (DOOR_NS 68, DOOR_EW 69, TDOOR_NS 340, TDOOR_EW 342) when the door's
// quality's low byte is the key's quality. In the door's quality, 0x400 is the lock and 0x100
// says it is open. A key of quality 0 is a blank; a keyring (79) holds keys.
struct DoorInfo
{
	enum { KeyShape = 82, KeyringShape = 79, Locked = 0x400, Open = 0x100 };
	static bool isDoor(int shape) { return shape == 68 || shape == 69 || shape == 340 || shape == 342; }
	static bool isKey(int shape) { return shape == KeyShape; }
	static int keyOf(const MapItem &door) { return door.quality & 0xff; }
	static bool locked(const MapItem &door) { return door.quality & Locked; }
	static bool open(const MapItem &door) { return door.quality & Open; }
};

struct MapData
{
	int number = 0;
	std::vector<MapItem> items;
	int fixedCount = 0;
	int nonFixedCount = 0;
	int globCount = 0;
	int npcCount = 0;
	int badCount = 0;
	bool fromCache = false;	// its movable items came from the saved game's item cache

	bool empty() const;
	// The teleport egg that receives teleport id, or -1.
	int receivingEgg(const Shapes &shapes, int id) const;
	// The item an item is (at last) inside of; the item itself when it is on the map.
	int root(int item) const;
	void recount();
};

// A way from one map to another.
struct Transition
{
	enum Kind
	{
		TeleportEgg,		// a sending teleport egg on the map
		UsecodeToEgg,		// usecode calling teleportToEgg
		UsecodeNpcTeleport	// usecode calling Npc::teleport with a fixed place
	};
	Kind kind = TeleportEgg;
	int fromMap = -1;		// -1: usecode that is not tied to any item on a map
	int fromItem = -1;		// the egg, or an item whose usecode does it
	int toMap = -1;
	int toEgg = -1;			// teleport id; -1 for a place
	int toItem = -1;		// the receiving egg, when it was found
	int x = 0, y = 0, z = 0;	// the place, for Npc::teleport and found eggs
	int classId = -1;		// the usecode class, for usecode transitions
};

class World
{
public:
	// dataDir holds STATIC and USECODE. savePath is a saved game (U8SAVE.nnn) or a GAMEDAT
	// folder (a game in progress); empty means SAVEGAME/U8SAVE.000, which new games start from.
	bool load(const QString &dataDir, const QString &savePath, QString *error) { return load(dataDir, savePath, error, Recovered()); }
	// Files not saved when the editor ended (Recovery): their bytes, and the hashes of the files on the
	// disk they were made from. They count as changes until they are saved.
	struct Recovered
	{
		QHash<QString, QByteArray> files;
		QHash<QString, QByteArray> madeFrom;
	};
	bool load(const QString &dataDir, const QString &savePath, QString *error, const Recovered &recovered);
	// The files changed since the game was installed as they were before (.orig), by path; and the
	// editor's own as not there (null bytes). For GameFiles.
	static QHash<QString, QByteArray> originals(const QString &dataDir, const QString &savePath);
	// A file of the game by its name there ("STATIC/FIXED.DAT"), in whatever case the disk has it; its last
	// part may not be there.
	static QString filePath(const QString &dataDir, const QString &name);

	const Shapes &shapes() const { return shapes_; }
	// About how many items (not counting glob items) a map can hold and still load.
	static int mapItemLimit();
	// GLOB.FLX: its records (a 16-bit count, then x, y, z, a 16-bit shape and a frame an item).
	int globCount() const { return globs_.count(); }
	QByteArray globRecord(int glob) const { return globs_.record(glob); }
	// The items glob puts down for an egg at this place.
	QVector<MapItem> globItems(int glob, const MapItem &egg) const;
	// How many glob eggs, on every map, have each glob.
	QHash<int, int> globUses() const;
	// The first glob that holds nothing and no egg names, but not this one; -1 when there is none.
	int freeGlob(int but = -1) const;
	// Takes a character and what they carry to another map, and returns their index there. The two
	// tables hold where each item is in the other map, and are filled as needed.
	int moveNpc(int from, int item, int to, QHash<int, int> *there, QHash<int, int> *back);
	void dropMap(int m) { started_.remove(m); }
	// Puts bytes in glob's record (empty bytes empty it), and makes the items of every glob egg of
	// that glob again.
	void setGlobRecord(int glob, const QByteArray &bytes);
	// A glob with this record already, or -1.
	int findGlob(const QByteArray &bytes) const;
	// The globs any glob egg on any map names, deleted eggs too (they may be brought back).
	QSet<int> globsInUse() const;
	// The glob record for these items, put down by an egg at egg (each item's x and y go in 2-unit
	// steps from the corner of the egg's 512-unit region, + 1; its z over the egg's).
	static QByteArray encodeGlob(const QVector<MapItem> &items, const MapItem &egg);
	// The first shape of the glob egg family, or -1.
	int globEggShape() const;
	// The glob eggs of a map by the 512-unit square they are in (squareOf), whose floor or scenery they are.
	QHash<int, QVector<int>> globEggsBySquare(int map) const;
	static int squareOf(int x, int y) { return (y >> 9) << 6 | x >> 9; }
	// The items a map would save (all but glob items and the deleted).
	int savedItemCount(int map) const;
	// Changes a shape's TYPEFLAG.DAT record (its size and flags), for every item of the shape.
	void setShapeType(int shape, const TypeInfo &type);
	// Puts new frames in a shape (U8SHAPES.FLX); false, with error, when they cannot be written.
	bool setShapeFrames(int shape, const QVector<Frame> &frames, QString *error);
	// The same with records of another U8SHAPES.FLX, by shape (Shapes::setRecords).
	bool setShapeRecords(const QMap<int, QByteArray> &records);
	const Usecode &usecode() const { return usecode_; }
	// ---- Recordings of what is said: the SOUND/E80.FLX files (data/voices.h), by name ("E80") ----
	QStringList voiceFiles() const { return voices_.keys(); }
	// Null when there is none.
	QByteArray voiceFile(const QString &name) const { return voices_.value(name); }
	// Null takes away one that is not on the disk; one that is stays there, with nothing in it.
	void setVoiceFile(const QString &name, const QByteArray &bytes);
	// The game folder has a SOUND folder to put them in.
	bool canHaveVoices() const { return !soundDir_.isEmpty(); }
	// Puts another EUSECODE.FLX (Uclink's) in place of the one loaded.
	bool setUsecodeFile(const QByteArray &file, QString *error);
	// The names and comments given to the usecode, kept in EUSECODE.notes.json beside it.
	const UcNotes &ucNotes() const { return ucNotes_; }
	void setUcNotes(const UcNotes &notes) { ucNotes_ = notes; }
	const MapData &map(int n) const;
	// Maps with any items, and those startMap began.
	QVector<int> mapNumbers() const;
	// Maps nothing is on, and that nothing leads to: free for a new one.
	QVector<int> freeMaps() const;
	// Puts an empty map among the maps, to be filled. An empty map is not written anywhere: the
	// files have a record for every number.
	bool startMap(int map);
	const QVector<Transition> &transitions() const;
	QString dataDir() const { return dataDir_; }
	// The animations a shape has (ANIM.DAT), by number (AnimSet).
	QSet<int> animations(int shape) const;
	QString saveSource() const { return saveSource_; }
	QString notes() const { return notes_; }
	// The user's names (u8edit-names.json). Shared, for the views that show them.
	std::shared_ptr<const GameNames> gameNames() const { return gameNames_; }
	void setGameNames(const GameNames &names) { *gameNames_ = names; }
	bool hasNamesFile() const;
	// Names kept elsewhere before there was a file: they are not a change, and are written with the next save.
	void adoptGameNames(const GameNames &names) { *gameNames_ = gameNamesSaved_ = names; }

	// The usecode class an item runs (spawnUnk): its NPC class, usecode egg class or shape.
	int classOf(const MapItem &item) const;
	QString describe(const MapItem &item) const;
	// What the item calls itself when the Avatar looks at it (ItemNames), or empty: its full
	// name, or the one the saved game's flags give.
	QString itemName(int map, const MapItem &item, bool full = true) const;

	// ---- Changing it ----

	// Why the item cannot be changed, or empty when it can.
	QString readOnlyReason(int map, int item) const;
	// Sets the item's record fields (not where it is in the lists).
	void setItem(int map, int item, const MapItem &fields);
	// A new item on the map, or in parent; returns its index. The file it goes in follows its
	// container, else its shape (fixed shapes in FIXED.DAT, the rest in NONFIXED.DAT).
	int addItem(int map, MapItem item, int parent = -1);
	// Takes the item and what it holds off the map, or puts them back.
	void setDeleted(int map, int item, bool deleted);

	ExeTables &exeTables() { return exe_; }
	const ExeTables &exeTables() const { return exe_; }
	// ---- What characters and containers hold ----
	// Whether things can be put in the item.
	bool holds(const MapItem &item) const { return shapes_.type(item.shape).family == FamilyContainer; }
	// An item worn by the character that has it: in one of eight places, its z.
	static bool worn(const MapItem &item) { return item.contained() && (item.flags & FlagEquipped); }
	// The place an item of the shape is worn in (0 shield, 1 arm, 2 head, 3 body, 4 legs, 5 weapon), or -1.
	int wornPlace(int shape) const { return shapes_.type(shape).equipType - 1; }
	// What the item wears in a place, or -1.
	int wearing(int map, int item, int place) const;
	// Its weight and all it holds, in tenths of a stone (Item::getWeightIncludingContents); and the
	// room it takes (Container::getTotalContentsVolume).
	int weight(int map, int item) const;
	int volume(int map, int item) const;
	// The most a character can carry (strength x 40, in the same tenths), or the room in a container.
	int capacity(int map, int item) const;
	// For tests: ITEMCACH.DAT and NPCDATA.DAT with every character's things written again.
	QByteArray rewriteInventoriesForTest(QByteArray *npcData);

	bool hasNpcData() const { return npcData_.valid(); }
	NpcStats npcStats(int npc) const { return npcData_.get(npc); }
	void setNpcStats(int npc, const NpcStats &s);

	// ---- Global flags: FLAG.DAT in the saved game, 0x400 bytes of bits (u8/flag.cpp) ----
	enum { FlagFileSize = 0x400 };
	// The saved game has a FLAG.DAT; without one (a new game) every flag is 0.
	bool flagsInSave() const { return flagsInSave_; }
	// A flag's value, as GlobalFlag::get reads it: width bits from bit, in the 32-bit word at
	// bit / 8.
	int flag(int bit, int width) const;
	void setFlag(int bit, int width, int value);
	const QByteArray &flagBytes() const { return flags_; }
	// A flag of any such bytes (the running game's).
	static int flagIn(const QByteArray &bytes, int bit, int width);

	bool dirty() const;
	// What a save would write, for asking the user.
	QStringList pendingFiles() const;
	// Writes everything changed. The first time a file is written, the original is kept beside
	// it as name.orig. When another program has changed one of the files since it was read nothing
	// is written, and inTheWay has them; with overOthers they are kept as name.outside and written.
	bool save(QString *error, bool overOthers = false);
	QStringList inTheWay() const { return inTheWay_; }
	// The files read, or written since, that are not on the disk as they were then.
	QStringList changedOnDisk() const;
	// The hash each had then; empty for one that was not there.
	const QHash<QString, QByteArray> &onDisk() const { return onDisk_; }
	// Everything a save would write.
	struct Prepared
	{
		struct File
		{
			QString path;
			QByteArray bytes;
			bool gameFile;		// its original is kept; else it is the editor's own
		};
		QVector<File> files;
		QStringList from;		// other files they were made from
		// What the world keeps once they are written.
		QByteArray fixed, nonFixed;
		ItemCacheFile cache;
		NpcDataFile npcs;
		QVector<QPair<QString, QByteArray>> save;
		QHash<int, QHash<int, int>> given;	// by map, the slots items were given
	};
	// What is not saved, as load takes it.
	bool unsavedWork(Recovered *out, QString *error) const;
	// Works it out, changing nothing. strict: false for what the game could not load.
	bool prepare(Prepared *out, bool strict, QString *error) const;
	// A map's items for one file as save would write them.
	QByteArray mapRecord(int map, MapItem::Source source) const { return serialize(maps_[map], source); }

private:
	void loadRecords(MapData &map, const Flex &file, int record, MapItem::Source source);
	void loadFromCache(MapData &map);
	void expandGlob(MapData &map, int egg);
	void loadNpcs(const Flex &nonFixed);
	void findTransitions() const;
	void markDirty(int map, int item);
	QByteArray serialize(const MapData &map, MapItem::Source source) const;
	static QByteArray rebuildFlex(const QByteArray &original, const QVector<QByteArray> &records,
		bool fileSizeField);
	bool loadFiles(const QString &dataDir, const QString &savePath, QString *error);
	static bool writeFile(const QString &path, const QByteArray &bytes, QString *error);
	// Keeps a copy of what another program made of the file.
	static bool keepOther(const QString &path, QString *error);
	// One that was not in the game is marked by an empty .orig when it is a voice file (originals).
	bool backup(const QString &path, QString *error);
	// Puts a character and all it holds in the item taken, and what it wears in its record. taken
	// gets the slot each of the map's items is given (0: none any more).
	bool writeInventory(int map, int npc, ItemCacheFile &cache, NpcDataFile &data, QHash<int, int> *taken, QString *error) const;

	QString dataDir_;
	QString staticDir_;
	QByteArray animFile_;
	QString saveSource_;
	bool saveIsDir_ = false;
	QString notes_;
	Shapes shapes_;
	bool typesDirty_ = false;
	bool shapesDirty_ = false;
	bool globsDirty_ = false;
	QString usecodePath_;
	QByteArray usecodeSaved_;	// as the file on the disk has it
	QString notesPath_;
	bool notesUnread_ = false;	// the file is there and could not be read: kept when saving
	UcNotes ucNotes_, ucNotesSaved_;
	std::shared_ptr<GameNames> gameNames_ = std::make_shared<GameNames>();
	GameNames gameNamesSaved_;
	bool gameNamesUnread_ = false;	// as notesUnread_
	QString namesPath() const;
	// Puts a file of the user's that could not be read aside, under a name of its own.
	static bool putAside(const QString &path, QString *error);
	QHash<QString, QByteArray> onDisk_;	// by path, the hash of each file as read or written
	QHash<QString, QByteArray> recovered_;	// files recovered and not saved yet
	QStringList inTheWay_;
	QSet<int> started_;		// maps that stay in the list with nothing on them
	Usecode usecode_;
	Flex globs_;
	QString soundDir_;
	QStringList changedVoices() const;
	QMap<QString, QByteArray> voices_, voicesSaved_;
	QByteArray fixedFile_;
	QByteArray nonFixedFile_;
	QVector<QPair<QString, QByteArray>> saveFiles_;	// a saved game's files, in its order
	ItemCacheFile cache_;
	NpcDataFile npcData_;
	ExeTables exe_;
	std::vector<MapData> maps_;
	mutable QVector<Transition> transitions_;
	mutable bool transitionsStale_ = true;
	mutable std::unique_ptr<ItemNames> names_;	// made when first asked, forgotten when flags change
	mutable std::unique_ptr<ItemNames> fullNames_;
	QSet<int> fixedDirty_;
	QSet<int> nonFixedDirty_;
	bool cacheDirty_ = false;
	QSet<int> npcsDirty_;		// characters (their taken) that changed, or whose things did
	bool npcDataDirty_ = false;
	QByteArray flags_ = QByteArray(FlagFileSize, '\0');
	bool flagsInSave_ = false;
	bool flagsDirty_ = false;
};
