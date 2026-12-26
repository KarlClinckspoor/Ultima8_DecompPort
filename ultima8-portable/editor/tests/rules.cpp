// u8edit-rules: what the game cannot take, and the editor must not write. Each test is a fault found in
// the review of 2026-12-26 (the numbers are its findings).
//
//   U8_DATA=~/games/ultima8 QT_QPA_PLATFORM=offscreen build/editor/u8edit-rules
//
// U8_SAVES, a folder of saved games of a game in progress, gives inProgress real ones as well.
#include <QtTest>

#include "data/adventure.h"
#include "data/anims.h"
#include "data/rolls.h"
#include "data/texts.h"
#include "ui/animview.h"
#include "ui/artview.h"
#include "ui/textsview.h"
#include "ui/shapetype.h"
#include "ui/translatedialog.h"
#include "data/film.h"
#include "data/tunes.h"
#include "data/effects.h"
#include "ui/soundsview.h"
#include "data/talk.h"
#include "data/changes.h"
#include "data/check.h"
#include "data/gamefiles.h"
#include "data/gametables.h"
#include "data/importmap.h"
#include "data/itemcache.h"
#include "data/language.h"
#include "data/modfile.h"
#include "data/scene.h"
#include "data/sprites.h"
#include "data/ucdecomp.h"
#include "data/ucode.h"
#include "data/uccomp.h"
#include "data/ucstack.h"
#include "data/uclink.h"
#include "data/usecode.h"
#include "data/voices.h"
#include "data/world.h"
#include "drawers/drawers.h"
#include "ui/edits.h"
#include "ui/itempanel.h"
#include "ui/mainwindow.h"
#include "ui/scenesview.h"
#include "ui/shapebrowser.h"
#include "ui/globpicker.h"
#include "ui/globeditor.h"
#include "ui/mapview.h"
#include "ui/spriteeditor.h"
#include "ui/usecodeview.h"
#include "ui/workspaces.h"
#include "data/workcopy.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QBuffer>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDirIterator>
#include <QDockWidget>
#include <QGroupBox>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTabBar>
#include <QToolBar>
#include <QToolButton>

namespace
{

bool copyTree(const QString &from, const QString &to)
{
	QDir().mkpath(to);
	for (const QFileInfo &f : QDir(from).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot))
	{
		const QString target = QDir(to).filePath(f.fileName());
		if (f.isDir() ? !copyTree(f.filePath(), target) : !QFile::copy(f.filePath(), target))
			return false;
		QFile::setPermissions(target, QFile::permissions(target) | QFileDevice::WriteOwner);
	}
	return true;
}

QByteArray flexOf(const QVector<QByteArray> &records)
{
	QByteArray head(0x80, '\0'), index, data;
	memset(head.data(), 0x1a, 0x52);
	auto put32 = [](QByteArray &b, quint32 v) { for (int i = 0; i < 4; i++) b.append(char(v >> (8 * i))); };
	QByteArray count;
	put32(count, quint32(records.size()));
	head.replace(0x54, 4, count);
	int at = 0x80 + int(records.size()) * 8;
	for (const QByteArray &r : records)
	{
		put32(index, r.isEmpty() ? 0 : quint32(at));
		put32(index, quint32(r.size()));
		at += int(r.size());
	}
	for (const QByteArray &r : records)
		data += r;
	return head + index + data;
}

}

class Rules : public QObject
{
	Q_OBJECT
private slots:
	void initTestCase();
	void init();
	void translucent();
	void searchContinue();
	void frameSize();
	void npcFlags();
	void inProgress_data();
	void inProgress();
	void allOrNothing();
	void typedIsSaved();
	void thrownAway();
	void spriteWindow();
	void otherGame();
	void fullChest();
	void rewrittenSave();
	void sizes_data();
	void sizes();
	void stackDepth();
	void leavingLoops_data();
	void leavingLoops();
	void shippedStack();
	void sceneText();
	void sceneGoes();
	void sceneNames();
	void sceneReturns();
	void sameMap();
	void modTwice();
	void modProgram();
	void modGlob();
	void noOriginal();
	void translated();
	void manyLines();
	void bigGlobs();
	void weightless();
	void goneClass();
	void pictureNumbers();
	void emptyGlob();
	void roomForTheMap();
	void panelsFollow();
	void itemPanel();
	void foldedScenes();
	void noScript();
	void workingCopy();
	void startsHere();
	void peopleComeAndGo();
	void emptyWorld();
	void talks();
	void tunesAndSounds();
	void otherFilms();
	void animations();
	void texts();
	void rolls();
	void interfacePictures();
	void colours();
	void avatarData();
	void copiedPerson();
	void freeShape();
	void newFilesInMods();
	void newTabs();
	void forDos();

private:
	bool compile(const QString &body, QByteArray *code, QString *why);
	QString source_, data_;
	std::unique_ptr<QTemporaryDir> temp_;
	QTemporaryDir settings_;
};

void Rules::initTestCase()
{
	source_ = qEnvironmentVariable("U8_DATA");
	if (source_.isEmpty())
		QSKIP("Set U8_DATA to an Ultima 8 folder.");
	QStandardPaths::setTestModeEnabled(true);
	// Settings of its own, not the user's.
	QSettings::setDefaultFormat(QSettings::IniFormat);
	QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings_.path());
	QCoreApplication::setOrganizationName("u8edit-rules");
	QCoreApplication::setApplicationName("u8edit-rules");
}

void Rules::init()
{
	temp_ = std::make_unique<QTemporaryDir>();
	data_ = temp_->filePath("u8");
	for (const char *part : {"STATIC", "USECODE", "SAVEGAME"})
		for (const QFileInfo &f : QDir(source_).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
			if (f.fileName().compare(QLatin1String(part), Qt::CaseInsensitive) == 0)
				QVERIFY(copyTree(f.filePath(), data_ + "/" + part));
	QVERIFY(QDir().mkpath(data_ + "/SOUND"));
	for (const char *name : {"MUSIC.FLX", "SOUND.FLX"})	// the recordings are 100 MB
		if (const QString from = World::filePath(source_, QString("SOUND/") + name); QFile::exists(from))
			QVERIFY(QFile::copy(from, data_ + "/SOUND/" + name) && QFile::setPermissions(data_ + "/SOUND/" + name, QFile::permissions(from) | QFileDevice::WriteOwner));
	for (const QFileInfo &f : QDir(source_).entryInfoList(QDir::Files))
		if (f.fileName().compare("U8.EXE", Qt::CaseInsensitive) == 0)
		{
			QVERIFY(QFile::copy(f.filePath(), data_ + "/U8.EXE"));
			QFile::setPermissions(data_ + "/U8.EXE", QFile::permissions(data_ + "/U8.EXE") | QFileDevice::WriteOwner);
		}
}

// 1: every translucent shape written by the editor and drawn by the game's six drawers, whole and cut by each
// edge: the pixels are the frame's, and the drawer keeps its stack.
void Rules::translucent()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const Shapes &shapes = w.shapes();
	const int W = 320, H = 200;
	// The recolouring drawers change what is on the screen; the blending ones draw what no colour is given for.
	const QByteArray recolour(256, '\x55'), keep(65536, '\xff');
	int drawn = 0;
	for (int s = 1; s < 1024; s++)
	{
		if (!shapes.frameCount(s) || !(shapes.type(s).trans || s % 40 == 0))
			continue;
		QVector<Frame> frames;
		for (int f = 0; f < shapes.frameCount(s); f++)
			if (const Frame *one = shapes.frame(s, f); one && one->width <= Sprites::MaxWidth && one->height <= Sprites::MaxHeight)
				frames << *one;
		if (frames.isEmpty())
			continue;
		const QByteArray record = Sprites::encodeShape(s, frames, &error);
		QVERIFY2(!record.isEmpty(), qPrintable(error));
		for (int f = 0; f < frames.size(); f++)
		{
			const Frame &fr = frames[f];
			const uint8_t *slot = reinterpret_cast<const uint8_t *>(record.constData()) + 6 + f * 6;
			const uint8_t *bytes = reinterpret_cast<const uint8_t *>(record.constData()) + (slot[0] | slot[1] << 8 | slot[2] << 16) + 8;
			for (const QPoint corner : {QPoint(60, 40), QPoint(-fr.width / 2, 20), QPoint(W - (fr.width + 1) / 2, 20), QPoint(20, -fr.height / 2),
					QPoint(20, H - (fr.height + 1) / 2)})
				for (int drawer = 0; drawer < 6; drawer++)
				{
					const bool flip = drawer & 1;
					std::vector<uint8_t> memory(65536, 0xee);
					const uint8_t *table = reinterpret_cast<const uint8_t *>(drawer < 4 ? recolour.constData() : keep.constData());
					const int x = corner.x() + (flip ? fr.width - 1 - fr.xoff : fr.xoff), y = corner.y() + fr.yoff;
					QVERIFY2(drawFrame(drawer, memory, W, H, x, y, bytes, table), qPrintable(QStringLiteral("shape %1 frame %2 drawer %3: "
						"the stack is lost").arg(s).arg(f).arg(drawer)));
					for (int py = 0; py < H; py++)
						for (int px = 0; px < W; px++)
						{
							const int fy = py - corner.y(), across = px - corner.x(), fx = flip ? fr.width - 1 - across : across;
							const bool in = fx >= 0 && fx < fr.width && fy >= 0 && fy < fr.height && fr.opaque[size_t(fy) * fr.width + fx];
							const uint8_t want = !in ? 0xee : drawer / 2 == 1 ? 0x55 : fr.pixels[size_t(fy) * fr.width + fx];
							if (memory[size_t(py) * W + px] != want)
								QFAIL(qPrintable(QStringLiteral("shape %1 frame %2 drawer %3 at %4,%5").arg(s).arg(f).arg(drawer).arg(px).arg(py)));
						}
					drawn++;
				}
			if (f > 12)
				break;
		}
	}
	QVERIFY(drawn > 10000);
}

// Compiles a new routine of the key's class and gives its code.
bool Rules::compile(const QString &body, QByteArray *code, QString *why)
{
	World w;
	if (!w.load(data_, QString(), why))
		return false;
	const int key = DoorInfo::KeyShape;
	const QString text = Ucdecomp::classText(w.usecode().record(key), key, &w.usecode(), why) + "\nroutine added {\n" + body + "}\n";
	Uclink::Result r;
	QVector<Uclink::Problem> problems;
	if (!Uclink::apply(w.usecode(), key, text, &r, &problems))
	{
		*why = problems.value(0).text;
		return false;
	}
	Usecode made;
	if (!made.setData(r.file, why))
		return false;
	*code = made.record(key).mid(12);
	return true;
}

// 2: `continue` in a search goes to search_next (0x73), which leaves the word the loop's jump takes.
void Rules::searchContinue()
{
	QByteArray code;
	QString why;
	const QString body = QStringLiteral(
		"    frame 60;\n    long arg_6;\n    int local_2;\n"
		"    foreach (local_60 in search_area(1, 0x12c)) {\n"
		"        local_2 = local_2 + 1;\n"
		"        if (local_2 > 3) {\n            continue;\n        }\n"
		"        local_2 = local_2 + 5;\n"
		"    }\n");
	QVERIFY2(compile(body, &code, &why), qPrintable(why));
	std::vector<Ucode::Instruction> all;
	QVERIFY(Ucode::decode(code, &all, nullptr));
	int next = -1, jumps = 0;
	for (const auto &i : all)
		if (i.op == 0x73)
			next = i.at;
	QVERIFY(next > 0);
	for (const auto &i : all)
		if (i.op == 0x52)
			jumps += i.at + 3 + qFromLittleEndian<qint16>(code.constData() + i.at + 1) == next;
	QCOMPARE(jumps, 1);
}

// 3: the game reads a frame's size as a signed byte.
void Rules::frameSize()
{
	QByteArray code;
	QString why;
	QVERIFY2(compile("    frame 126;\n    int local_2;\n    local_2 = 1;\n", &code, &why), qPrintable(why));
	for (const char *n : {"128", "300", "70000"})
	{
		why.clear();
		QVERIFY(!compile(QStringLiteral("    frame %1;\n    int local_2;\n    local_2 = 1;\n").arg(n), &code, &why));
		QVERIFY2(why.contains("127"), qPrintable(why));
	}
}

// Every item list of the cache is whole: each slot in one list, the counts and flags right.
static QString broken(const ItemCacheFile &c, const Shapes &shapes)
{
	std::vector<int> seen(ItemCacheFile::Slots, 0);
	std::function<QString(int)> walk = [&](int r) {
		if (seen[r]++)
			return QStringLiteral("slot %1 is twice in a list").arg(r);
		if (c.slotFree(r))
			return QStringLiteral("slot %1 is free and in a list").arg(r);
		for (int k : c.contents(r, shapes))
		{
			if (!(c.slot(k).flags & FlagContained) || c.slot(k).x != r)
				return QStringLiteral("slot %1 is in %2 and does not say so").arg(k).arg(r);
			if (const QString why = walk(k); !why.isEmpty())
				return why;
		}
		return QString();
	};
	for (int rx = 0; rx < 64; rx++)
		for (int ry = 0; ry < 64; ry++)
			for (int r : c.chain(rx, ry))
			{
				const MapItem it = c.slot(r);
				if (it.x >> 9 != rx || it.y >> 9 != ry || (it.flags & (FlagContained | FlagInNpcList)))
					return QStringLiteral("slot %1 is in the list of region %2,%3: %4,%5 flags %6").arg(r).arg(rx).arg(ry).arg(it.x).arg(it.y)
						.arg(it.flags, 0, 16);
				if (const QString why = walk(r); !why.isEmpty())
					return why;
			}
	for (int n = 1; n < 256; n++)
		if (!c.slotFree(n) && !c.slot(n).contained() && !seen[n] && !(c.slot(n).flags & FlagInNpcList))
			return QStringLiteral("character %1 is in no list").arg(n);
	return QString();
}

static ItemCacheFile cacheOf(const QString &save)
{
	SaveFile f;
	ItemCacheFile c;
	if (f.load(save, nullptr))
		c.parse(f.file("ITEMCACH.DAT"));
	return c;
}

static int characterOn(const World &w, int m, int n)
{
	const auto &items = w.map(m).items;
	for (size_t i = 0; i < items.size(); i++)
		if (!items[i].deleted && items[i].source == MapItem::Npc && items[i].parent < 0 && items[i].record == n)
			return int(i);
	return -1;
}

// 4: a character moved onto the map of the saved game and changed again after a save is in one list.
void Rules::npcFlags()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const int home = cacheOf(w.saveSource()).mapIn();
	int n = 0, m = 0, at = -1;
	for (n = 2; n < 256 && at < 0; n++)
		for (int k : w.mapNumbers())
			if (k != home && (at = characterOn(w, k, n)) >= 0)
			{
				m = k;
				break;
			}
	n--;
	QHash<int, int> there, back;
	const int now = w.moveNpc(m, at, home, &there, &back);
	QVERIFY2(w.save(&error), qPrintable(error));
	QVERIFY(!(cacheOf(w.saveSource()).slot(n).flags & FlagInNpcList));
	MapItem it = w.map(home).items[now];
	it.frame ^= 1;
	w.setItem(home, now, it);
	QVERIFY2(w.save(&error), qPrintable(error));
	const ItemCacheFile c = cacheOf(w.saveSource());
	QCOMPARE(c.slot(n).frame, it.frame);
	QCOMPARE(broken(c, w.shapes()), QString());
	QVERIFY(!(c.slot(n).flags & FlagInNpcList));
}

void Rules::inProgress_data()
{
	QTest::addColumn<QString>("save");
	QTest::newRow("made") << QString();
	const QDir d(qEnvironmentVariable("U8_SAVES"));
	if (!qEnvironmentVariableIsEmpty("U8_SAVES"))
		for (const QString &f : d.entryList({"u8save.*", "U8SAVE.*"}, QDir::Files))
			QTest::newRow(qPrintable(f)) << d.filePath(f);
}

// 5: in a game in progress every item the user did not touch keeps its slot, whatever else is done to the map.
void Rules::inProgress()
{
	QFETCH(QString, save);
	QString error;
	const QString mine = data_ + "/SAVEGAME/U8SAVE.005";
	SaveFile file;
	{
		World w;
		QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
		QVERIFY(file.load(save.isEmpty() ? w.saveSource() : save, &error));
	}
	QVector<QPair<QString, QByteArray>> parts;
	parts = file.files();
	int busySlot = 0;
	if (save.isEmpty())
	{
		// A kernel that is about one item: the first thing in the first region that has any.
		ItemCacheFile c;
		QVERIFY(c.parse(file.file("ITEMCACH.DAT")));
		QByteArray refs(1152, '\0');
		World w;
		QVERIFY(w.load(data_, QString(), &error));
		for (const MapItem &it : w.map(c.mapIn()).items)
			if (it.source == MapItem::NonFixed && it.parent < 0 && it.record > 0)
				busySlot = it.record;
		QVERIFY(busySlot);
		refs[busySlot >> 3] = char(1 << (busySlot & 7));
		parts.append({"KERNEL.DAT", flexOf({"id", "statics", "list", "sizes", refs, "types"})});
	}
	QFile out(mine);
	QVERIFY(out.open(QIODevice::WriteOnly));
	out.write(SaveFile::build(parts));
	out.close();

	World w;
	QVERIFY2(w.load(data_, mine, &error), qPrintable(error));
	const ItemCacheFile before = cacheOf(mine);
	const int m = before.mapIn();
	if (m <= 0)
		QSKIP("no map was loaded");
	QCOMPARE(broken(before, w.shapes()), QString());
	const auto counts = [&] {
		int n = 0;
		for (int r = 256; r < ItemCacheFile::Slots; r++)
			n += !before.slotFree(r);
		return n;
	};
	QVERIFY(counts() > 100);

	// Every fixed item was found, but for those the game itself has taken away.
	int fixed = 0, lost = 0;
	QVector<int> plain, held;
	int chest = -1, egg = -1;
	for (size_t i = 0; i < w.map(m).items.size(); i++)
	{
		const MapItem &it = w.map(m).items[i];
		if (it.source == MapItem::Fixed)
		{
			fixed++;
			lost += !it.slot;
		}
		if (it.source != MapItem::Fixed && it.source != MapItem::NonFixed)
			continue;
		const int family = w.shapes().type(it.shape).family;
		if (it.parent >= 0 && it.slot)
			held << int(i);
		else if (family == FamilyContainer && it.slot && it.contents.empty() && it.slot != busySlot)
			chest = int(i);
		else if (family == FamilyGlobEgg && it.slot && before.regionLoaded(it.x >> 9, it.y >> 9) && !w.globItems(it.quality, it).isEmpty())
			egg = int(i);
		else if (family == 0 && it.parent < 0 && it.slot && it.slot != busySlot)
			plain << int(i);
	}
	QVERIFY2(lost * 20 <= fixed, qPrintable(QStringLiteral("%1 of %2 fixed items not found").arg(lost).arg(fixed)));
	QVERIFY(plain.size() > 6);

	QSet<int> touched;
	auto change = [&](int i, const std::function<void(MapItem &)> &how) {
		MapItem it = w.map(m).items[i];
		touched << it.slot;
		how(it);
		w.setItem(m, i, it);
	};
	const int a = plain[0], b = plain[plain.size() / 2], c = plain[plain.size() - 1], dead = plain[plain.size() / 3];
	change(a, [](MapItem &i) { i.x = uint16_t(i.x < 0x4000 ? i.x + 1200 : i.x - 1200); });
	change(b, [](MapItem &i) { i.z = uint8_t(i.z + 1); });
	change(c, [](MapItem &i) { i.y = uint16_t(i.y ^ 2); });
	touched << w.map(m).items[dead].slot;
	w.setDeleted(m, dead, true);
	MapItem fresh = w.map(m).items[b];
	fresh.x = uint16_t(fresh.x ^ 4);
	const int added = w.addItem(m, fresh, -1);
	int inside = -1;
	if (chest >= 0)
	{
		MapItem apple;
		apple.shape = 330;
		inside = w.addItem(m, apple, chest);
		touched << w.map(m).items[chest].slot;
	}
	if (!held.isEmpty())
	{
		touched << w.map(m).items[held[0]].slot << w.map(m).items[w.map(m).items[held[0]].parent].slot;
		change(held[0], [](MapItem &i) { i.y = uint16_t(i.y ^ 1); });
	}
	QSet<int> fromGlob;
	if (egg >= 0)
	{
		const QVector<MapItem> was = w.globItems(w.map(m).items[egg].quality, w.map(m).items[egg]);
		for (int r = 256; r < ItemCacheFile::Slots; r++)
			if (const MapItem it = before.slot(r); !before.slotFree(r) && (it.flags & FlagDisposable))
				for (const MapItem &g : was)
					if (g.x == it.x && g.y == it.y && g.z == it.z && g.shape == it.shape)
						fromGlob << r;
		change(egg, [](MapItem &i) { i.z = uint8_t(i.z + 8); });
	}
	QVERIFY2(w.save(&error), qPrintable(error));

	const ItemCacheFile after = cacheOf(mine);
	QCOMPARE(after.mapIn(), m);
	QCOMPARE(broken(after, w.shapes()), QString());
	for (int r = 1; r < ItemCacheFile::Slots; r++)
	{
		if (touched.contains(r) || fromGlob.contains(r) || before.slotFree(r))
			continue;
		const MapItem x = before.slot(r);
		MapItem y = after.slot(r);
		y.next = x.next;	// its neighbour in a list may be another; broken() has looked at the lists
		if (after.slotFree(r) || !x.sameRecord(y))
			QFAIL(qPrintable(QStringLiteral("slot %1 (shape %2 at %3,%4) is now shape %5 at %6,%7; flags %8 now %9").arg(r).arg(x.shape).arg(x.x).arg(x.y)
				.arg(after.slotFree(r) ? -1 : y.shape).arg(y.x).arg(y.y).arg(x.flags, 0, 16).arg(y.flags, 0, 16)
				+ QStringLiteral(", z %1 %2, frame %3 %4, quality %5 %6, npc %7 %8, map %9").arg(x.z).arg(y.z).arg(x.frame).arg(y.frame).arg(x.quality)
				.arg(y.quality).arg(x.npcNum).arg(y.npcNum).arg(x.mapNum) + QStringLiteral(" %1").arg(y.mapNum)));
	}
	QVERIFY(after.slotFree(w.map(m).items[dead].slot) || w.map(m).items[dead].slot == 0);
	QCOMPARE(after.slot(w.map(m).items[added].slot).x, fresh.x);
	if (inside >= 0)
		QCOMPARE(after.contents(w.map(m).items[chest].slot, w.shapes()), std::vector<int>{w.map(m).items[inside].slot});
	if (egg >= 0)
	{
		const MapItem e = after.slot(w.map(m).items[egg].slot);
		QVERIFY(!w.globItems(e.quality, e).isEmpty());
		const MapItem g = w.globItems(e.quality, e)[0];
		const std::vector<int> all = after.chain(g.x >> 9, g.y >> 9);
		QVERIFY(std::any_of(all.begin(), all.end(), [&](int r) { const MapItem i = after.slot(r); return i.x == g.x && i.y == g.y && i.z == g.z
			&& i.shape == g.shape; }));
	}

	// Undone and saved again: the same items stand on the map as before.
	w.setDeleted(m, dead, false);
	w.setDeleted(m, added, true);
	if (inside >= 0)
		w.setDeleted(m, inside, true);
	QVERIFY2(w.save(&error), qPrintable(error));
	const ItemCacheFile again = cacheOf(mine);
	QCOMPARE(broken(again, w.shapes()), QString());
	int n0 = 0, n1 = 0;
	for (int r = 256; r < ItemCacheFile::Slots; r++)
	{
		n0 += !before.slotFree(r);
		n1 += !again.slotFree(r);
	}
	QCOMPARE(n1, n0);

	// What the editor shows when it reads the file again is what it wrote.
	World r;
	QVERIFY2(r.load(data_, mine, &error), qPrintable(error));
	QCOMPARE(r.mapRecord(m, MapItem::Fixed), w.mapRecord(m, MapItem::Fixed));

	// An item a script is running on is not taken away.
	if (busySlot)
	{
		int i = 0;
		while (w.map(m).items[i].slot != busySlot)
			i++;
		w.setDeleted(m, i, true);
		const QByteArray was = after.bytes();
		QVERIFY(!w.save(&error));
		QVERIFY2(error.contains("script running"), qPrintable(error));
	}
}

// Every file of a folder, by its path in it.
static QHash<QString, QByteArray> filesOf(const QString &dir)
{
	QHash<QString, QByteArray> out;
	QDirIterator it(dir, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
	while (it.hasNext())
	{
		QFile f(it.next());
		if (f.open(QIODevice::ReadOnly))
			out.insert(QDir(dir).relativeFilePath(f.fileName()), f.readAll());
	}
	return out;
}

// The files that are not the same.
static QByteArray unlike(const QHash<QString, QByteArray> &a, const QHash<QString, QByteArray> &b)
{
	QStringList out;
	for (const QString &f : (a.keys() + b.keys()))
		if (a.value(f) != b.value(f) || a.contains(f) != b.contains(f))
			out << f;
	out.removeDuplicates();
	return out.join(' ').toUtf8();
}

// An item of a family on a map, that is not inside another.
static int itemOf(const World &w, int m, int family, const std::function<bool(const MapItem &)> &also = {})
{
	const auto &items = w.map(m).items;
	for (size_t i = 0; i < items.size(); i++)
		if (!items[i].deleted && items[i].parent < 0 && (items[i].source == MapItem::Fixed || items[i].source == MapItem::NonFixed)
			&& w.shapes().type(items[i].shape).family == family && (!also || also(items[i])))
			return int(i);
	return -1;
}

// 6, 7: when one file cannot be written, none is; and after an undo the next save leaves all as they were.
void Rules::allOrNothing()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const int wall = itemOf(w, 5, 0, [](const MapItem &i) { return i.source == MapItem::Fixed; });
	QVERIFY(wall >= 0);
	const MapItem was = w.map(5).items[wall];
	const int damage = w.exeTables().weapons[2].baseDamage;
	auto change = [&](int by) {
		MapItem it = was;
		it.z = uint8_t(it.z + by);
		w.setItem(5, wall, it);
		w.exeTables().weapons[2].baseDamage = damage + by;
	};
	change(1);
	QVERIFY2(w.save(&error), qPrintable(error));	// the .orig files are there now
	const auto before = filesOf(data_);
	const QStringList targets = {"STATIC/FIXED.DAT", "U8.EXE"};
	for (const QString &target : targets)
		for (const char *in : {".u8edit-new", ".u8edit-old"})
		{
			const QString way = World::filePath(data_, target) + in;
			QVERIFY(QDir().mkpath(way + "/full"));
			change(2);
			QVERIFY(!w.save(&error));
			QVERIFY(QDir(way).removeRecursively());
			QCOMPARE(unlike(filesOf(data_), before), QByteArray());
			QVERIFY(w.dirty());
			change(1);
			QVERIFY2(w.save(&error), qPrintable(error));
			QCOMPARE(unlike(filesOf(data_), before), QByteArray());
		}
}

// 8: a number typed in the Item window counts without Enter.
void Rules::typedIsSaved()
{
	MainWindow window;
	window.resize(1200, 800);
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	window.show();
	const World &w = *window.world();
	const int wall = itemOf(w, 3, 0, [](const MapItem &i) { return i.source == MapItem::Fixed; });
	window.goToItem(3, wall, true);
	QApplication::setActiveWindow(&window);
	QTest::qWait(50);	// new fields show when the layout gets to them
	QSpinBox *box = nullptr;
	const int x = w.map(3).items[wall].x;
	for (QSpinBox *b : window.itemPanel()->findChildren<QSpinBox *>())
		if (!box && b->isVisibleTo(window.itemPanel()) && b->value() == x)
			box = b;
	QVERIFY(box);
	box->setFocus();
	QTRY_VERIFY(box->hasFocus());
	box->selectAll();
	QTest::keyClicks(box, QString::number(x + 6));
	QCOMPARE(int(w.map(3).items[wall].x), x);
	QVERIFY(window.save());
	QCOMPARE(int(w.map(3).items[wall].x), x + 6);
	World again;
	QVERIFY(again.load(data_, QString(), &error));
	QCOMPARE(int(again.map(3).items[wall].x), x + 6);
}

// 9, 35: what the game throws away is not made.
void Rules::thrownAway()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	Editor e;
	e.setWorld(&w);
	QSignalSpy said(&e, &Editor::refused);
	const int egg = itemOf(w, 3, FamilyMonsterEgg);
	QVERIFY(egg >= 0);
	MapItem bad = w.map(3).items[egg];
	bad.npcNum = 0xff;
	QVERIFY(!e.editItem(3, egg, bad, "x"));
	QCOMPARE(said.size(), 1);
	QVERIFY(w.map(3).items[egg].npcNum != 0xff);
	e.editItems(3, {egg}, [](MapItem &i) { i.npcNum = 0xff; }, "x");
	QVERIFY(w.map(3).items[egg].npcNum != 0xff);
	QCOMPARE(e.addItem(3, bad, -1, "x"), -1);
	QVERIFY(e.addItems(3, {bad}, "x").isEmpty());
	MapItem good = bad;
	good.npcNum = 0;
	QCOMPARE(e.addItem(0, good, -1, "x"), -1);
	QVERIFY(e.addItem(3, good, -1, "x") >= 0);
	QVERIFY(said.size() >= 5);
}

// 10, 11, 12, 37: the Sprite window.
void Rules::spriteWindow()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	Editor e;
	e.setWorld(&w);
	int shape = 0;
	for (int s = 100; !shape; s++)
		if (w.shapes().frameCount(s) == 1 && w.shapes().frame(s, 0) && w.shapes().frame(s, 0)->width > 8 && w.shapes().frame(s, 0)->height > 8)
			shape = s;
	const QByteArray record = w.shapes().record(shape);
	SpriteEditor sprite(w, &e, shape, 0);
	sprite.show();
	auto *canvas = sprite.findChild<SpriteCanvas *>();
	QVERIFY(canvas);
	canvas->setTool(SpriteCanvas::Fill);
	canvas->setColor(21);
	QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, canvas->rect().center());
	QVERIFY(sprite.apply());
	const auto first = w.shapes().frame(shape, 0)->pixels;
	canvas->setColor(33);
	QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, canvas->rect().center());
	QVERIFY(sprite.apply());
	QVERIFY2(w.shapes().frame(shape, 0)->pixels != first, "what was painted after Apply is lost");
	e.undo()->undo();
	QVERIFY(w.shapes().frame(shape, 0)->pixels == first);
	e.undo()->undo();
	QCOMPARE(w.shapes().record(shape), record);

	// More frames than two digits, out and in again.
	const QString base = temp_->filePath("pictures");
	QVERIFY(QDir().mkpath(base));
	SpriteEditor avatar(w, &e, 1, 0);
	QVERIFY2(avatar.exportImages(base + "/a.png", &error), qPrintable(error));
	QStringList files;
	for (const QFileInfo &f : QDir(base).entryInfoList({"*.png"}, QDir::Files))
		files << f.filePath();
	QCOMPARE(files.size(), w.shapes().frameCount(1));
	const QVector<Frame> before = avatar.frames();
	QVERIFY2(avatar.importImages(files, &error), qPrintable(error));
	QCOMPARE(avatar.frames().size(), before.size());
	for (int f = 0; f < before.size(); f++)
		if (before[f].width > 1)
			QVERIFY2(avatar.frames()[f].pixels == before[f].pixels && avatar.frames()[f].opaque == before[f].opaque, qPrintable(QString::number(f)));

	// One bad image among good ones changes nothing.
	SpriteEditor other(w, &e, shape, 0);
	const auto kept = other.frames()[0].pixels;
	QFile no(base + "/zz.png");
	QVERIFY(no.open(QIODevice::WriteOnly));
	no.write("no picture");
	no.close();
	QVERIFY(!other.importImages({files[20], no.fileName()}, &error));
	QCOMPARE(other.frames().size(), 1);
	QVERIFY(other.frames()[0].pixels == kept);
}

// 13: no Sprite window shows a world that is gone.
void Rules::otherGame()
{
	MainWindow window;
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	QPointer<SpriteEditor> open = new SpriteEditor(*window.world(), window.editor(), 100, 0, &window);
	open->show();
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	QVERIFY(!open);
}

// 14: a full chest stays a container.
void Rules::fullChest()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	Editor e;
	e.setWorld(&w);
	int m = 0, chest = -1;
	for (int k : w.mapNumbers())
		if (chest < 0 && (chest = itemOf(w, k, FamilyContainer, [](const MapItem &i) { return !i.contents.empty(); })) >= 0)
			m = k;
	QVERIFY(chest >= 0);
	MapItem it = w.map(m).items[chest];
	const int shape = it.shape;
	it.shape = 330;
	QVERIFY(w.shapes().type(330).family != FamilyContainer);
	QVERIFY(!e.editItem(m, chest, it, "x"));
	e.editItems(m, {chest}, [](MapItem &i) { i.shape = 330; }, "x");
	QCOMPARE(int(w.map(m).items[chest].shape), shape);
}

// 25: a save slot the game wrote again has a copy of that game kept.
void Rules::rewrittenSave()
{
	const QString slot = data_ + "/SAVEGAME/U8SAVE.004";
	QString error;
	{
		World w;
		QVERIFY(w.load(data_, QString(), &error));
		QVERIFY(QFile::copy(w.saveSource(), slot));
	}
	auto edit = [&](int bit) {
		World w;
		if (!w.load(data_, slot, &error))
			return false;
		w.setFlag(bit, 1, 1);
		return w.save(&error);
	};
	auto bytes = [](const QString &path) {
		QFile f(path);
		return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
	};
	const QByteArray first = bytes(slot);
	QVERIFY2(edit(7000), qPrintable(error));
	QVERIFY2(edit(7001), qPrintable(error));
	QCOMPARE(bytes(slot + ".orig"), first);
	QVERIFY(!QFile::exists(slot + ".orig.old"));
	// The game saves there.
	SaveFile s;
	QVERIFY(s.load(slot, &error));
	auto parts = s.files();
	for (auto &p : parts)
		if (p.first.compare("FLAG.DAT", Qt::CaseInsensitive) == 0)
			p.second[100] = char(p.second[100] ^ 1);
	const QByteArray played = SaveFile::build(parts);
	QFile f(slot);
	QVERIFY(f.open(QIODevice::WriteOnly) && f.write(played) == played.size());
	f.close();
	QVERIFY2(edit(7002), qPrintable(error));
	QCOMPARE(bytes(slot + ".orig"), played);
	QCOMPARE(bytes(slot + ".orig.old"), first);
}

void Rules::sizes_data()
{
	QTest::addColumn<QString>("body");
	QTest::addColumn<QString>("says");
	const QString head = "    frame 20;\n    long arg_6;\n    int local_2;\n    long local_6;\n    string local_8;\n    list<2> local_10;\n";
	auto row = [&](const char *name, const QString &line, const char *says) { QTest::newRow(name) << head + "    " + line + "\n" << says; };
	row("good", "local_2 = (int)local_6;", "");
	row("good flag", "flag[8191] = 1;", "");
	row("good list", "local_10 = list(1, 2, 3);", "");
	row("number as a string", "local_8 = 5;", "string");
	row("word as a string", "local_8 = local_2 + 1;", "string");
	row("number as a list", "local_10 = 5;", "list");
	row("string and number", "local_8 = \"a\" + local_2;", "string");
	row("long of a long", "local_6 = (long)local_6;", "long");
	row("int of a word", "local_2 = (int)local_2;", "word");
	row("pointer that is a word", "local_2 = *local_2;", "word");
	row("long in a flag", "flag[100] = local_6;", "long");
	row("not in a list", "local_2 = 5 in local_2;", "list");
	row("mixed list", "local_10 = list(1, \"a\");", "list");
	row("foreach over a word", "foreach (local_2 in local_2) {\n    }", "list");
	row("no such intrinsic", "local_2 = intrinsic_300(1);", "intrinsic_300");
	row("intrinsic without a number", "local_2 = intrinsic_x(1);", "intrinsic_x");
	row("flag outside", "flag[8192] = 1;", "8191");
	row("flag that ends outside", "local_2 = flag[8185:8];", "8191");
	row("wide flag", "local_2 = flag[100:17];", "16");
	row("flag nowhere", "local_2 = flag[70000];", "8191");
	QStringList many;
	for (int i = 0; i < 128; i++)
		many << "1";
	row("long list", "local_10 = list(" + many.join(", ") + ");", "127");
	row("long text", "Item::bark(arg_6, (ptr)\"" + QString(10300, 'a') + "\");", "9000");
}

// 16, 17, 18, 32
void Rules::sizes()
{
	QFETCH(QString, body);
	QFETCH(QString, says);
	QByteArray code;
	QString why;
	const bool ok = compile(body, &code, &why);
	QVERIFY2(ok == says.isEmpty(), qPrintable(why));
	QVERIFY2(why.contains(says), qPrintable(why));
}

// 15: what a routine and those it calls take.
void Rules::stackDepth()
{
	QByteArray code;
	QString why;
	QStringList some;
	for (int i = 0; i < 99; i++)
		some << QString::number(i);
	const QString list = "    list<2> local_2;\n    local_2 = list(" + some.join(", ") + ");\n";
	// A routine nothing starts takes nothing.
	QVERIFY2(compile(list, &code, &why), qPrintable(why));
	World w;
	QVERIFY(w.load(data_, QString(), &why));
	const int key = DoorInfo::KeyShape;
	const QString text = Ucdecomp::classText(w.usecode().record(key), key, &w.usecode(), &why);
	auto says = [&](const QString &more) {
		Uclink::Result r;
		QVector<Uclink::Problem> problems;
		return Uclink::apply(w.usecode(), key, text + more, &r, &problems) ? QString() : problems.value(0).text;
	};
	QString why2 = says("\nroutine combine {\n    long arg_6;\n" + list + "}\n");
	QVERIFY2(why2.contains("200"), qPrintable(why2));
	const QString called = "\nroutine helper {\n    frame 100;\n    int local_2;\n    local_2 = 1;\n}\n";
	QCOMPARE(says(QString("\nroutine combine {\n    frame 20;\n    long arg_6;\n    %1::helper();\n}\n").arg(key) + called), QString());
	why2 = says(QString("\nroutine combine {\n    frame 90;\n    long arg_6;\n    %1::helper();\n}\n").arg(key) + called);
	QVERIFY2(why2.contains("200"), qPrintable(why2));
}

void Rules::leavingLoops_data()
{
	QTest::addColumn<QString>("loop");
	const QString each = "        foreach (local_2 in local_6) {\n            if (local_2 == 2) {\n                %1;\n            }\n        }\n";
	const QString find = "        foreach (local_60 in search_area(1, 0x12c)) {\n            if (local_2 == 2) {\n                %1;\n            }\n        }\n";
	const QString outer = "    while (local_4 < 40) {\n        local_4 = local_4 + 1;\n%1    }\n";
	QTest::newRow("break of a list") << outer.arg(each.arg("break"));
	QTest::newRow("continue of a list") << outer.arg(each.arg("continue"));
	QTest::newRow("continue 2 of a list") << outer.arg(each.arg("continue 2"));
	QTest::newRow("break of a search") << outer.arg(find.arg("break"));
	QTest::newRow("continue 2 of a search") << outer.arg(find.arg("continue 2"));
	QTest::newRow("element") << outer.arg("        element(local_6, 1) = local_4;\n");
	QTest::newRow("break 2") << outer.arg(outer.arg(each.arg("break 2")));
	QTest::newRow("alone") << each.arg("break") + "    local_4 = 5;\n";
}

// 15: no loop leaves more on the stack at every turn, and the text comes back as it was written.
void Rules::leavingLoops()
{
	QFETCH(QString, loop);
	QString why;
	QByteArray code;
	const QString body = "    frame 60;\n    long arg_6;\n    int local_2, local_4;\n    list<2> local_6;\n    local_6 = list(1, 2, 3);\n" + loop;
	QVERIFY2(compile(body, &code, &why), qPrintable(why));
	QVector<Ucasm::Insn> all;
	QVERIFY(Ucasm::decodeInsns(code, &all, nullptr));
	int from = int(all.size()) - 1;
	while (from > 0 && all[from - 1].op != 0x79)
		from--;
	const Ucstack::Use use = Ucstack::routine(all, from, int(all.size()), DoorInfo::KeyShape);
	QVERIFY(!use.grows);
	QVERIFY2(use.most < 160, qPrintable(QString::number(use.most)));
	QVector<Ucdecomp::Routine> back;
	QVERIFY(Ucdecomp::decompile(QByteArray(12, '\0') + code, DoorInfo::KeyShape, &back, &why));
	QVERIFY2(back.last().lifted, qPrintable(back.last().why));
	QStringList want = loop.split('\n', Qt::SkipEmptyParts), got = back.last().text.split('\n', Qt::SkipEmptyParts);
	for (QStringList *l : {&want, &got})
		for (QString &line : *l)
			line = line.trimmed();
	for (const QString &line : want)
		QVERIFY2(got.contains(line), qPrintable(line + "\nis not in\n" + back.last().text));
}

// The game's own scripts fit, by this count.
void Rules::shippedStack()
{
	World w;
	QString error;
	QVERIFY(w.load(data_, QString(), &error));
	const Ucstack::File f(w.usecode());
	const auto most = f.deepest();
	QVERIFY2(most.bytes > 100 && most.bytes <= Ucstack::Size, qPrintable(QStringLiteral("%1 %2").arg(most.name).arg(most.bytes)));
	QVERIFY(f.over().isEmpty());
}

static Scene sceneOf(const World &w, const QVector<SceneStep> &steps)
{
	Scene s;
	s.classId = Scenes::freeClasses(w.usecode(), w.ucNotes()).first();
	s.name = "TEST";
	s.steps = steps;
	return s;
}

static SceneStep said(const QString &text)
{
	SceneStep s;
	s.kind = SceneStep::Say;
	s.text = text;
	return s;
}

// 19, 32: what is said is in the letters of the game's fonts, and fits.
void Rules::sceneText()
{
	World w;
	QString error;
	QVERIFY(w.load(data_, QString(), &error));
	QFile fonts(World::filePath(data_, "STATIC/U8FONTS.FLX"));
	QVERIFY(fonts.open(QIODevice::ReadOnly));
	const auto letters = Language::letters(fonts.readAll(), {});
	QVERIFY(letters.contains(QChar(0xe9)) && !letters.contains(QChar(0xe3)) && !letters.contains(QChar(0x416)));
	Scenes::setLetters(letters);
	QByteArray file;
	UcNotes notes;
	int step = -1;
	QVERIFY2(Scenes::build(w.usecode(), w.ucNotes(), sceneOf(w, {said(QString::fromUtf8("Ol\u00e9! \u00bfQu\u00e9?"))}), &file, &notes, &error, &step), qPrintable(error));
	Usecode made;
	QVERIFY(made.setData(file, &error));
	QVERIFY(made.record(sceneOf(w, {}).classId).contains(QByteArray("Ol\x82! \xa8Qu\x82?")));
	SceneStep first;
	first.kind = SceneStep::Wait;
	QVERIFY(!Scenes::build(w.usecode(), w.ucNotes(), sceneOf(w, {first, said(QString::fromUtf8("N\u00e3o"))}), &file, &notes, &error, &step));
	QCOMPARE(step, 1);
	QVERIFY2(error.contains(QChar(0xe3)), qPrintable(error));
	QVERIFY(!Scenes::build(w.usecode(), w.ucNotes(), sceneOf(w, {said(QString(10000, 'a'))}), &file, &notes, &error, &step));
	QVERIFY2(error.contains("9000"), qPrintable(error));
}

// 29: a deleted scene leaves no egg, and one step brings both back.
void Rules::sceneGoes()
{
	World w;
	QString error;
	QVERIFY(w.load(data_, QString(), &error));
	Editor e;
	e.setWorld(&w);
	SceneStep wait;
	const Scene s = sceneOf(w, {wait});
	QByteArray file;
	UcNotes notes;
	int step;
	QVERIFY(Scenes::build(w.usecode(), w.ucNotes(), s, &file, &notes, &error, &step));
	QVERIFY(e.editUsecode(s.classId, file, notes, "new"));
	// Though the usecode has nothing of it, a scene in the notes keeps its number.
	QVERIFY(!Scenes::freeClasses(Usecode(), notes).contains(s.classId));
	const int from = itemOf(w, 3, FamilyUsecodeEgg);
	MapItem egg = w.map(3).items[from];
	egg.quality = uint16_t(s.classId - UsecodeEggClassBase);
	QVERIFY(e.addItem(3, egg, -1, "egg") >= 0);
	QCOMPARE(Scenes::eggs(w, s.classId).size(), 1);
	QVERIFY(Scenes::remove(w.usecode(), w.ucNotes(), s.classId, &file, &notes, &error));
	QVERIFY(e.deleteScene(s.classId, file, notes, Scenes::eggs(w, s.classId), "gone"));
	QVERIFY(Scenes::eggs(w, s.classId).isEmpty() && !w.usecode().hasClass(s.classId));
	e.undo()->undo();
	QCOMPARE(Scenes::eggs(w, s.classId).size(), 1);
	QVERIFY(w.usecode().hasClass(s.classId));
}

// 30: names and comments in a scene's class outlive a change of its steps.
void Rules::sceneNames()
{
	World w;
	QString error;
	QVERIFY(w.load(data_, QString(), &error));
	SceneStep wait, walk;
	walk.kind = SceneStep::Walk;
	walk.x = walk.y = 1000;
	Scene s = sceneOf(w, {wait, walk});
	QByteArray file;
	UcNotes notes;
	int step;
	QVERIFY(Scenes::build(w.usecode(), w.ucNotes(), s, &file, &notes, &error, &step));
	Usecode u;
	QVERIFY(u.setData(file, &error));
	QString text = notes.show(u, s.classId, {}, &error);
	const int at = int(text.indexOf("setAvatarInStasis(1);"));
	QVERIFY(at > 0);
	text.insert(at, "// they stop here\n    ");
	UcNotes::Reading reading;
	QVector<Uclink::Problem> problems;
	QVERIFY(notes.read(u, s.classId, text, &reading, &problems));
	UcNotes named = notes.settle(u, u, s.classId, reading);
	QVERIFY(named.show(u, s.classId, {}, &error).contains("they stop here"));
	s.steps[0].a = 30;
	s.steps << said("Hello");
	UcNotes after;
	QVERIFY(Scenes::build(u, named, s, &file, &after, &error, &step));
	Usecode now;
	QVERIFY(now.setData(file, &error));
	const QString shown = after.show(now, s.classId, {}, &error);
	QVERIFY2(shown.contains("they stop here"), qPrintable(shown));
	QVERIFY(shown.contains("routine walk"));
}

// 31
void Rules::sceneReturns()
{
	World w;
	QString error;
	QVERIFY(w.load(data_, QString(), &error));
	SceneStep code;
	code.kind = SceneStep::Code;
	code.text = "if (flag[7000]) {\n    return;\n}";
	QVERIFY(Scenes::warnings(w, sceneOf(w, {code})).join(' ').contains("return"));
	code.text = "flag[7000] = 1;";
	QVERIFY(!Scenes::warnings(w, sceneOf(w, {code})).join(' ').contains("return"));
}

static QByteArray itemRecord(int x, int shape, int flags = 0)
{
	QByteArray r(16, '\0');
	r[0] = char(x);
	r[5] = char(shape);
	r[8] = char(flags & 0xff);
	r[9] = char(flags >> 8);
	return r;
}

// 20, 21
void Rules::sameMap()
{
	const QByteArray a = itemRecord(1, 10), b = itemRecord(2, 11), c = itemRecord(3, 12), in = itemRecord(1, 13, FlagContained);
	// Two worlds on a map that had nothing.
	QVERIFY(Mod::mergeItems("", a + b, c).isNull());
	// A newer version of the mod that is on.
	QCOMPARE(Mod::mergeItems("", a + b, a + b + c), a + b + c);
	QCOMPARE(Mod::mergeItems(c, c + a, c + a + b), c + a + b);
	// The same put on again after another; what is in a chest goes with it.
	QCOMPARE(Mod::mergeItems(c, c + a + in + b, c + a + in), c + a + in + b);
	// Two that each add.
	const QByteArray both = Mod::mergeItems(c, c + a, c + b);
	QVERIFY(both == c + a + b || both == c + b + a);
}

// with: what the mods before it changed, not saved yet.
static bool putOn(std::unique_ptr<World> &w, QHash<QString, QByteArray> &with, const QByteArray &mod, Mod::Applied *made, QString *error)
{
	if (!Mod::apply(*w, mod, made, error))
		return false;
	World::Recovered r;
	r.files = with;
	for (auto f = made->files.cbegin(); f != made->files.cend(); ++f)
		r.files.insert(f.key(), f.value());
	with = r.files;
	const QString dir = w->dataDir();
	w = std::make_unique<World>();	// a World is loaded once
	return w->load(dir, QString(), error, r);
}

// 21: A, B and A on again is A and B.
void Rules::modTwice()
{
	QString error;
	auto modOf = [&](int shape, int x) {
		World w;
		if (!w.load(data_, QString(), &error))
			return QByteArray();
		MapItem i;
		i.shape = uint16_t(shape);
		i.x = uint16_t(x);
		i.y = 5000;
		w.addItem(5, i, -1);
		return Mod::make(w, {"m", "", ""}, &error);
	};
	const QByteArray a = modOf(330, 5000), b = modOf(331, 5100);
	QVERIFY2(!a.isNull() && !b.isNull(), qPrintable(error));
	auto at = std::make_unique<World>();
	QVERIFY(at->load(data_, QString(), &error));
	const int before = at->savedItemCount(5);
	QHash<QString, QByteArray> with;
	for (const QByteArray &m : {a, b, a})
	{
		Mod::Applied made;
		QVERIFY2(putOn(at, with, m, &made, &error), qPrintable(error));
		QVERIFY2(made.clashes.isEmpty(), qPrintable(made.clashes.join('\n')));
	}
	QCOMPARE(at->savedItemCount(5), before + 2);
}

// 22: a mod changes the statistics in U8.EXE and nothing else, and What Changed tells of anything else.
void Rules::modProgram()
{
	QString error;
	World w;
	QVERIFY(w.load(data_, QString(), &error));
	w.exeTables().weapons[2].baseDamage += 3;
	const QByteArray good = Mod::make(w, {"m", "", ""}, &error);
	QVERIFY2(!good.isNull(), qPrintable(error));
	World clean;
	QVERIFY(clean.load(data_, QString(), &error));
	Mod::Applied made;
	QVERIFY(Mod::apply(clean, good, &made, &error));
	QVERIFY2(made.clashes.isEmpty(), qPrintable(made.clashes.join('\n')));

	// The same with one byte of code besides.
	const QString exe = World::filePath(data_, "U8.EXE");
	QByteArray was, is;
	QVERIFY(GameFiles::read(exe, &was, &error));
	is = was;
	is[0x20000] = char(is[0x20000] ^ 0x55);
	auto hex = [](const QByteArray &b) { return QString::fromLatin1(GameFiles::hash(b).toHex()); };
	QJsonObject bad = QJsonDocument::fromJson(good).object();
	QJsonArray files = bad["files"].toArray();
	bool changed = false;
	for (int i = 0; i < files.size(); i++)
	{
		QJsonObject f = files[i].toObject();
		if (f["path"].toString() != "U8.EXE")
			continue;
		QJsonObject c = f["change"].toObject();
		c["edits"] = QJsonArray{QJsonArray{0x20000, 1, QString::fromLatin1(is.mid(0x20000, 1).toBase64())}};
		c["is"] = c["was"].toString().size() == hex(is).size() ? hex(is) : hex(is).left(c["was"].toString().size());
		f["change"] = c;
		files[i] = f;
		changed = true;
	}
	QVERIFY(changed);
	bad["files"] = files;
	Mod::Applied second;
	QVERIFY(Mod::apply(clean, QJsonDocument(bad).toJson(), &second, &error));
	QVERIFY(!second.files.contains(exe));
	QVERIFY2(second.clashes.join(' ').contains("program"), qPrintable(second.clashes.join('\n')));

	QVERIFY(QFile::copy(exe, exe + ".orig"));
	QFile f(exe);
	QVERIFY(f.open(QIODevice::WriteOnly) && f.write(is) == is.size());
	f.close();
	World touched;
	QVERIFY(touched.load(data_, QString(), &error));
	QVector<Change> all;
	QVERIFY(Changes::find(touched, &all, &error));
	QCOMPARE(all.size(), 1);
	QCOMPARE(all[0].group, QString("U8.EXE"));
}

// 26: a mod that changes a glob near the start has the game read that map again.
void Rules::modGlob()
{
	QString error;
	World w;
	QVERIFY(w.load(data_, QString(), &error));
	const int home = cacheOf(w.saveSource()).mapIn();
	const int egg = itemOf(w, home, FamilyGlobEgg, [&](const MapItem &i) { return !w.globItems(i.quality, i).isEmpty(); });
	QVERIFY(egg >= 0);
	const int glob = w.map(home).items[egg].quality;
	auto items = w.globItems(glob, MapItem());
	items.removeLast();
	w.setGlobRecord(glob, World::encodeGlob(items, MapItem()));
	const QByteArray mod = Mod::make(w, {"m", "", ""}, &error);
	QVERIFY2(!mod.isNull(), qPrintable(error));
	World clean;
	QVERIFY(clean.load(data_, QString(), &error));
	Mod::Applied made;
	QVERIFY(Mod::apply(clean, mod, &made, &error));
	QVERIFY(made.files.contains(clean.saveSource()));
	QFile out(clean.saveSource());
	QVERIFY(out.open(QIODevice::WriteOnly));
	out.write(made.files.value(clean.saveSource()));
	out.close();
	const ItemCacheFile c = cacheOf(clean.saveSource());
	QCOMPARE(c.mapIn(), home);
	QVERIFY(!c.regionLoaded(w.map(home).items[egg].x >> 9, w.map(home).items[egg].y >> 9));
}

// 27
void Rules::noOriginal()
{
	QString error;
	const QString globs = World::filePath(data_, "STATIC/TYPEFLAG.DAT");
	{
		World w;
		QVERIFY(w.load(data_, QString(), &error));
		if (!Mod::withoutOriginal(w).isEmpty())
			QSKIP("not the English 2.13");
	}
	QByteArray was, is;
	QVERIFY(GameFiles::read(globs, &was, &error));
	is = was;
	is[800] = char(is[800] ^ 1);
	QFile f(globs);
	QVERIFY(f.open(QIODevice::WriteOnly) && f.write(is) == is.size());
	f.close();
	World w;
	QVERIFY(w.load(data_, QString(), &error));
	QCOMPARE(Mod::withoutOriginal(w), QStringList{"STATIC/TYPEFLAG.DAT"});
	QFile o(globs + ".orig");
	QVERIFY(o.open(QIODevice::WriteOnly) && o.write(was) == was.size());
	o.close();
	QVERIFY(Mod::withoutOriginal(w).isEmpty());
}

// 28: a translation made from a changed game still tells what was changed.
void Rules::translated()
{
	const QString table = QFINDTESTDATA("../tools/lang/pt_BR.json");
	if (table.isEmpty())
		QSKIP("no translation table");
	QString error;
	{
		World w;
		QVERIFY(w.load(data_, QString(), &error));
		const int wall = itemOf(w, 3, 0, [](const MapItem &i) { return i.source == MapItem::Fixed; });
		MapItem it = w.map(3).items[wall];
		it.z++;
		w.setItem(3, wall, it);
		const int key = DoorInfo::KeyShape;
		const QString text = Ucdecomp::classText(w.usecode().record(key), key, &w.usecode(), &error) + "\nroutine added {\n    flag[7000] = 1;\n}\n";
		Uclink::Result r;
		QVector<Uclink::Problem> problems;
		QVERIFY(Uclink::apply(w.usecode(), key, text, &r, &problems));
		QVERIFY(w.setUsecodeFile(r.file, &error));
		QVERIFY2(w.save(&error), qPrintable(error));
	}
	Language::Options o;
	o.englishDir = data_;
	o.tablePath = table;
	o.outputDir = temp_->filePath("pt");
	Language::Result r;
	QVERIFY2(Language::build(o, &r, &error), qPrintable(error));
	World w;
	QVERIFY2(w.load(o.outputDir, QString(), &error), qPrintable(error));
	QVector<Change> all;
	QVERIFY(Changes::find(w, &all, &error));
	QCOMPARE(all.size(), 2);
}

// 23
void Rules::manyLines()
{
	World w;
	QString error;
	QVERIFY(w.load(data_, QString(), &error));
	if (!w.canHaveVoices())
	{
		QVERIFY(QDir().mkpath(data_ + "/SOUND"));
		QVERIFY(w.load(data_, QString(), &error));
	}
	Editor e;
	e.setWorld(&w);
	QSignalSpy said(&e, &Editor::refused);
	QVector<Voices::Phrase> phrases;
	for (int i = 0; i < 140; i++)
		phrases.append({QByteArray::number(i) + QByteArray(230, 'a'), QByteArray()});
	QVERIFY(e.editVoices("E80", Voices::build(phrases), "x") && said.isEmpty());
	for (int i = 0; i < 10; i++)
		phrases.append({"b" + QByteArray::number(i) + QByteArray(230, 'a'), QByteArray()});
	const QByteArray much = Voices::build(phrases);
	QVERIFY(!e.editVoices("E80", much, "x"));
	QCOMPARE(said.size(), 1);
	w.setVoiceFile("E80", much);
	int found = 0;
	for (const Problem &p : Check::find(w))
		found += p.voice == "E80" && p.severity == Problem::Error && p.text.contains("32767");
	QCOMPARE(found, 1);
}

// 33
void Rules::bigGlobs()
{
	World w;
	QString error;
	QVERIFY(w.load(data_, QString(), &error));
	Editor e;
	e.setWorld(&w);
	const int glob = w.globUses().keys().first();
	MapItem it = w.globItems(glob, MapItem()).value(0);
	QVERIFY(it.shape);
	QVERIFY(!e.editGlob(glob, QVector<MapItem>(4096, it), "x"));
	QVERIFY(e.editGlob(glob, QVector<MapItem>(4095, it), "x"));
	auto errors = [&](const char *what) {
		int n = 0;
		for (const Problem &p : Check::find(w))
			n += p.glob == glob && p.severity == Problem::Error && p.text.contains(what);
		return n;
	};
	QCOMPARE(errors("4095"), 0);
	w.setGlobRecord(glob, World::encodeGlob(QVector<MapItem>(4096, it), MapItem()));
	QCOMPARE(errors("4095"), 1);
	it.shape = 2048;
	w.setGlobRecord(glob, World::encodeGlob({it}, MapItem()));
	QCOMPARE(errors("2048"), 1);
	QByteArray cut = World::encodeGlob({it}, MapItem());
	cut[0] = 9;
	w.setGlobRecord(glob, cut);
	QCOMPARE(errors("damaged"), 1);
}

// 34
void Rules::weightless()
{
	World w;
	QString error;
	QVERIFY(w.load(data_, QString(), &error));
	int coins = 0;
	for (int s = 1; s < w.shapes().count() && !coins; s++)
		if (w.shapes().type(s).family == FamilyQuantity)
			coins = s;
	auto errors = [&] {
		int n = 0;
		for (const Problem &p : Check::find(w))
			n += p.text.contains(QStringLiteral("shape %1 has no weight").arg(coins));
		return n;
	};
	QCOMPARE(errors(), 0);
	TypeInfo t = w.shapes().type(coins);
	t.weight = 0;
	w.setShapeType(coins, t);
	QCOMPARE(errors(), 1);
}

// 38
void Rules::goneClass()
{
	World w;
	QString error;
	QVERIFY(w.load(data_, QString(), &error));
	enum { Free = 1409 };
	auto errors = [&] {
		int n = 0;
		for (const Problem &p : Check::find(w))
			n += p.text.contains("which is not there") && p.text.contains(QString::number(Free));
		return n;
	};
	QCOMPARE(errors(), 0);
	const QByteArray file = Uclink::blankClass(w.usecode(), Free, QString(), &error);
	QVERIFY2(!file.isEmpty(), qPrintable(error));
	QVERIFY(w.setUsecodeFile(file, &error));
	QVERIFY(errors() > 10);
}

// 36: every colour number comes back through a PNG, though two look alike.
void Rules::pictureNumbers()
{
	World w;
	QString error;
	QVERIFY(w.load(data_, QString(), &error));
	int seen = 0;
	for (int s = 1; s < 1024; s += 7)
		for (int f = 0; f < std::min(3, w.shapes().frameCount(s)); f++)
		{
			const Frame *one = w.shapes().frame(s, f);
			if (!one || one->width < 1 || one->height < 1)
				continue;
			QByteArray png;
			QBuffer buffer(&png);
			QVERIFY(buffer.open(QIODevice::WriteOnly) && Sprites::toImage(*one, w.shapes().palette()).save(&buffer, "PNG"));
			int off = -1;
			const Frame back = Sprites::fromImage(QImage::fromData(png), one->xoff, one->yoff, w.shapes().palette(), &off);
			QCOMPARE(off, 0);
			QVERIFY(back.opaque == one->opaque);
			for (size_t i = 0; i < one->pixels.size(); i++)
				if (one->opaque[i])
					QCOMPARE(back.pixels[i], one->pixels[i]);
			seen++;
		}
	QVERIFY(seen > 100);
}

// 39: an egg of a glob that is empty there puts nothing down here.
void Rules::emptyGlob()
{
	QString error;
	const QString other = temp_->filePath("other");
	QVERIFY(copyTree(data_, other));
	World here, there;
	QVERIFY(here.load(data_, QString(), &error) && there.load(other, QString(), &error));
	int full = 0;
	for (int g = 1; g < here.globCount() && !full; g++)
		if (here.globRecord(g).size() > 20 && !here.globUses().contains(g))
			full = g;
	if (!full)
		full = here.globUses().keys().first();
	there.setGlobRecord(full, QByteArray());
	MapItem egg;
	egg.shape = uint16_t(there.globEggShape());
	egg.quality = uint16_t(full);
	egg.x = egg.y = 0x1234;
	egg.z = 3;
	const int map = 200;
	there.addItem(map, egg, -1);
	const MapImport plan = MapImport::plan(here, there, map, 201);
	QVERIFY2(plan.error.isEmpty(), qPrintable(plan.error));
	int eggs = 0;
	for (const MapItem &i : plan.clip.items)
		if (i.shape == egg.shape && i.x == egg.x && i.y == egg.y && i.z == egg.z)
		{
			eggs++;
			QVERIFY2(here.globRecord(i.quality).size() < 8 && !plan.globs.contains(i.quality), qPrintable(QString("%1 from %2, %3 there, %4 here, plan %5").arg(i.quality).arg(full).arg(there.globRecord(full).size()).arg(here.globRecord(i.quality).size()).arg(plan.globs.size())));
		}
	QCOMPARE(eggs, 1);
}

// The controls in sight: each field, button, box, list and tab counts as one.
static int controls(QWidget *in)
{
	int n = 0;
	for (QWidget *w : in->findChildren<QWidget *>())
	{
		if (!w->isVisible() || w->visibleRegion().isEmpty())
			continue;
		if (auto *bar = qobject_cast<QTabBar *>(w))
			n += bar->count();
		else if (qobject_cast<QAbstractSpinBox *>(w) || qobject_cast<QComboBox *>(w) || qobject_cast<QAbstractButton *>(w)
			|| (qobject_cast<QLineEdit *>(w) && !qobject_cast<QAbstractSpinBox *>(w->parentWidget()) && !qobject_cast<QComboBox *>(w->parentWidget()))
			|| (qobject_cast<QAbstractItemView *>(w) && !qobject_cast<QComboBox *>(w->parentWidget())))
			n += w->objectName().startsWith("qt_") ? 0 : 1;
	}
	return n;
}

// The map gets most of the window, and few controls are in sight, before anything is selected.
void Rules::roomForTheMap()
{
	QString error;
	for (const QSize size : {QSize(1400, 900), QSize(1920, 1000)})
	{
		QSettings().clear();
		MainWindow window;
		window.resize(size);
		window.show();
		QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
		QTest::qWait(200);
		const int percent = window.mapView()->width() * 100 / window.width();
		const int n = controls(&window);
		qInfo("%d wide: the map has %d percent, %d controls", size.width(), percent, n);
		if (const QString shots = qEnvironmentVariable("U8_SHOTS"); !shots.isEmpty())
		{
			auto shot = [&](const QString &name) {
				QTest::qWait(300);
				window.grab().save(QStringLiteral("%1/%2-%3.png").arg(shots, name).arg(size.width()));
			};
			shot("map");
			for (int i = 1; i < window.tabs()->count(); i++)
			{
				window.tabs()->setCurrentIndex(i);
				shot(window.tabs()->tabText(i).toLower().replace(' ', '-'));
			}
			window.tabs()->setCurrentIndex(0);
			const World &w = *window.world();
			int egg = -1, person = -1, wall = -1;
			const auto &items = w.map(window.mapView()->mapNumber()).items;
			for (int i = 0; i < int(items.size()); i++)
			{
				const int family = w.shapes().type(items[i].shape).family;
				if (items[i].source == MapItem::NonFixed && family == FamilyMonsterEgg)
					egg = i;
				if (items[i].source == MapItem::Npc && items[i].parent < 0 && items[i].record > 1)
					person = i;
				if (items[i].source == MapItem::Fixed && w.shapes().type(items[i].shape).solid)
					wall = i;
			}
			for (const auto &one : {qMakePair(QString("egg"), egg), qMakePair(QString("person"), person), qMakePair(QString("wall"), wall)})
				if (one.second >= 0)
				{
					window.goToItem(window.mapView()->mapNumber(), one.second, true);
					shot("item-" + one.first);
				}
		}
		QVERIFY2(percent >= 55, qPrintable(QString::number(percent)));
		QVERIFY2(n < 30, qPrintable(QString::number(n)));
	}
}

// The side panels are the map's: they go with it and come back as they were.
void Rules::panelsFollow()
{
	QString error;
	QSettings().clear();
	MainWindow window;
	window.resize(1400, 900);
	window.show();
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	QTest::qWait(100);
	Workspaces *tabs = window.tabs();
	QStringList spaces;
	for (int i = 0; i < tabs->workspaceBar()->count(); i++)
		spaces << tabs->workspaceBar()->tabText(i);
	QCOMPARE(spaces, QStringList({"World", "Story", "Art", "Sound", "Statistics"}));
	auto seen = [&] {
		QStringList out;
		for (QDockWidget *d : window.findChildren<QDockWidget *>())
			if (d->isVisible())
				out << d->objectName();
		out.sort();
		return out;
	};
	QCOMPARE(seen(), QStringList({"item", "items", "maps", "minimap", "shapes"}));
	window.findChild<QDockWidget *>("minimap")->hide();
	window.findChild<QDockWidget *>("items")->raise();
	QTest::qWait(50);
	const int width = window.mapView()->width();
	for (int i = 1; i < tabs->count(); i++)
	{
		tabs->setCurrentIndex(i);
		QCOMPARE(seen(), tabs->tabText(i) == "Globs" ? QStringList({"shapes"}) : QStringList());
	}
	QVERIFY(tabs->currentWidget()->width() > 1350);
	tabs->setCurrentIndex(0);
	QTest::qWait(50);
	QCOMPARE(seen(), QStringList({"item", "items", "maps", "shapes"}));
	QCOMPARE(window.mapView()->width(), width);
	QVERIFY(!window.findChild<QDockWidget *>("items")->visibleRegion().isEmpty());

	// The shapes are on their page, then beside the map again, with the same one picked.
	window.shapeBrowser()->showShape(150, 0);
	auto indexOf = [&](const QString &name) {
		for (int i = 0; i < tabs->count(); i++)
			if (tabs->tabText(i) == name)
				return i;
		return -1;
	};
	tabs->setCurrentIndex(indexOf("Shapes"));
	QVERIFY(window.shapeBrowser()->isVisible() && tabs->currentWidget()->isAncestorOf(window.shapeBrowser()));
	QCOMPARE(window.shapeBrowser()->shape(), 150);
	tabs->setCurrentIndex(0);
	QVERIFY(window.findChild<QDockWidget *>("shapes")->isAncestorOf(window.shapeBrowser()));

	// A glob picked in the list is the one open; one opened is the one picked.
	tabs->setCurrentIndex(indexOf("Globs"));
	QVERIFY(window.globPicker()->isVisible() && window.globEditor()->isVisible());
	window.globPicker()->choose({5});
	QCOMPARE(window.globEditor()->glob(), 5);
	window.globEditor()->openGlob(7);
	QCOMPARE(window.globPicker()->globs(), QVector<int>({7}));
	// Painting happens on the map, with the globs beside it.
	emit window.globPicker()->paintRequested(true);
	QCOMPARE(tabs->currentIndex(), 0);
	QVERIFY(window.mapView()->painting() && window.globPicker()->isVisible());
	QVERIFY(seen().contains("globs"));
	window.findChild<QDockWidget *>("globs")->hide();
	QTRY_VERIFY(!window.mapView()->painting());

	// The menus, and none of help's lines among the commands.
	QStringList menus;
	for (QAction *a : window.menuBar()->actions())
		menus << a->text().remove('&');
	QCOMPARE(menus, QStringList({"File", "Edit", "Map", "View", "Mod", "Play", "Help"}));
	for (QAction *a : window.findChildren<QAction *>())
		QVERIFY2(!a->text().startsWith("Click:"), qPrintable(a->text()));
	int buttons = 0;
	for (QAction *a : window.findChild<QToolBar *>("layers")->actions())
		buttons += !a->isSeparator();
	QVERIFY(buttons <= 10);	// eight, two of them with a word before
}

// Eggs are told in words; the raw numbers are folded away; a character's statistics come first.
void Rules::itemPanel()
{
	QString error;
	QSettings().clear();
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	MapItem egg;
	for (int s = 1; s < 1024 && !egg.shape; s++)
		if (w.shapes().type(s).family == FamilyMonsterEgg)
			egg.shape = uint16_t(s);
	egg.quality = uint16_t(806 | 7 << 11);
	egg.npcNum = 0x31;
	egg.mapNum = 0;
	egg.x = egg.y = 0x1200;
	const int at = w.addItem(200, egg, -1);
	ItemPanel panel;
	panel.resize(330, 800);
	panel.show();
	panel.showItem(&w, 200, at);
	QTest::qWait(50);
	QStringList said;
	QComboBox *monster = nullptr;
	for (QComboBox *c : panel.findChildren<QComboBox *>())
		if (c->isVisible())
		{
			said << c->currentText();
			if (c->currentData().toInt() == 806)
				monster = c;
		}
	QVERIFY2(said.contains("100 percent") && said.contains("loiter"), qPrintable(said.join('|')));
	QVERIFY(monster && monster->currentText().contains("rat", Qt::CaseInsensitive));
	QVERIFY(!monster->itemIcon(monster->currentIndex()).isNull());
	QSignalSpy edits(&panel, &ItemPanel::editItem);
	const int other = (monster->currentIndex() + 1) % monster->count();
	monster->setCurrentIndex(other);
	emit monster->activated(other);
	QCOMPARE(edits.size(), 1);
	const MapItem next = edits.first().at(2).value<MapItem>();
	QCOMPARE(EggInfo::monsterShape(next), monster->itemData(other).toInt());
	QCOMPARE(EggInfo::monsterProb(next), 7);

	auto box = [&](const QString &title) -> QGroupBox * {
		for (QGroupBox *b : panel.findChildren<QGroupBox *>())
			if (b->title() == title && !b->isHidden())
				return b;
		return nullptr;
	};
	QVERIFY(box("As in the File") && !box("As in the File")->isVisible());
	QVERIFY(box("Nudge") && !box("Nudge")->isVisible());
	for (QToolButton *b : panel.findChildren<QToolButton *>())
		if (b->text() == "Advanced" && b->isVisible())
			b->click();
	QVERIFY(box("As in the File")->isVisible());
	// It stays open for the next item.
	int map = 0, person = -1;
	for (int m : w.mapNumbers())
		for (int i = 0; i < int(w.map(m).items.size()) && person < 0; i++)
			if (const MapItem &it = w.map(m).items[i]; it.source == MapItem::Npc && it.parent < 0 && it.record > 1)
			{
				map = m;
				person = i;
			}
	QVERIFY(person >= 0);
	panel.showItem(&w, map, person);
	QTest::qWait(50);
	QVERIFY(box("As in the File")->isVisible());
	QGroupBox *stats = box(QStringLiteral("NPC %1").arg(w.map(map).items[person].record));
	QVERIFY(stats && stats->y() < box("Item")->y());
}

// The user's own scenes come first; the game's are folded until asked for.
void Rules::foldedScenes()
{
	QString error;
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	Editor e;
	e.setWorld(&w);
	ScenesView v(&e);
	v.show();
	v.reload();
	QTest::qWait(50);
	auto *list = v.findChild<QListWidget *>("scenes");
	QVERIFY(list && list->count() > 5);
	auto shown = [&] {
		int n = 0;
		for (int r = 0; r < list->count(); r++)
			n += !list->item(r)->isHidden();
		return n;
	};
	QCOMPARE(shown(), 1);
	QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(list->item(0)).center());
	QCOMPARE(shown(), list->count());
	QTest::mouseClick(list->viewport(), Qt::LeftButton, {}, list->visualItemRect(list->item(0)).center());
	QCOMPARE(shown(), 1);
}

void Rules::noScript()
{
	QVector<Ucdecomp::Routine> r;
	QString why;
	QVERIFY(!Ucdecomp::decompile(QByteArray(), 900, &r, &why));
	QVERIFY2(!why.contains("record") && why.contains("no script"), qPrintable(why));
}

void Rules::workingCopy()
{
	QString error;
	const QString to = temp_->filePath("copy");
	QVERIFY(!WorkCopy::make(data_, data_ + "/inside", nullptr, &error) && !QFileInfo::exists(data_ + "/inside"));
	int asked = 0;
	QVERIFY(!WorkCopy::make(data_, to, [&](qint64, qint64) { return ++asked < 3; }, &error));
	QVERIFY(!QFileInfo::exists(to));
	QVERIFY2(WorkCopy::make(data_, to, nullptr, &error), qPrintable(error));
	World w;
	QVERIFY2(w.load(to, QString(), &error), qPrintable(error));
	QVERIFY(QFileInfo(World::filePath(to, "STATIC/FIXED.DAT")).isWritable());
	// Never over anything.
	QVERIFY(!WorkCopy::make(data_, to, nullptr, &error));
	QVERIFY(QFileInfo::exists(World::filePath(to, "STATIC/FIXED.DAT")));
	QVERIFY(!QFileInfo::exists(WorkCopy::suggestion(data_)));
}

void Rules::startsHere()
{
	QString error;
	{
		World w;
		QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
		QVERIFY(!Adventure::start(w).valid());	// the original's opening
		QVERIFY(Adventure::startEgg(w) >= 0);
		QSet<QString> old;
		QVERIFY(Check::original(data_, w.saveSource(), &old, &error));
		Editor e;
		e.setWorld(&w);
		QVERIFY(e.startHere(39, 12000, 16000, 48));
		QVERIFY2(w.save(&error), qPrintable(error));
		// Without its egg nothing begins, and Check says so.
		auto said = [&] {
			for (const Problem &p : Check::find(w))
				if (p.text.contains("begins the game") && !old.contains(p.key))
					return true;
			return false;
		};
		QVERIFY(!said());
		QVERIFY(e.deleteItem(w.openMap(), Adventure::startEgg(w)));
		QVERIFY(said());
		e.undo()->undo();
		QVERIFY(!said());
	}
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const Adventure::Start at = Adventure::start(w);
	QCOMPARE(at.map, 39);
	QCOMPARE(at.x, 12000);
	QCOMPARE(at.y, 16000);
	QCOMPARE(at.z, 48);
}

// Added, saved, read again; taken away; and all of it undone gives the first bytes' game.
void Rules::peopleComeAndGo()
{
	QString error;
	int n = 0;
	const int where[2] = {39, 3};	// 3 is the map the saved game has loaded
	for (int map : where)
	{
		World w;
		QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
		Editor e;
		e.setWorld(&w);
		const int free = w.freeNpcWithClass();
		QVERIFY(free >= World::FirstNpc && free <= World::LastNpc);
		QCOMPARE(e.addCharacter(map, 14000, 6000, 8, 150, "Nobody"), -1);	// no shape of a person
		const int i = e.addCharacter(map, 14000, 6000, 8, 200, map == 3 ? "Mira" : "Old Tom");
		QVERIFY(i >= 0);
		n = w.map(map).items[i].record;
		QCOMPARE(n, free);
		QVERIFY(e.putInside(map, i, 82, 0) >= 0);
		QVERIFY2(w.save(&error), qPrintable(error));

		World r;
		QVERIFY2(r.load(data_, QString(), &error), qPrintable(error));
		int m = 0, at = -1;
		QVERIFY(r.findNpc(n, &m, &at));
		QCOMPARE(m, map);
		const MapItem it = r.map(m).items[at];
		QCOMPARE(int(it.x), 14000);
		QCOMPARE(int(it.shape), 200);
		QCOMPARE(int(it.npcNum), n);
		QCOMPARE(int(it.contents.size()), 1);
		const int hp = w.npcStats(n).hp;
		QVERIFY(hp > 0);
		QCOMPARE(r.npcStats(n).hp, hp);
		QCOMPARE(r.itemName(m, it), map == 3 ? QString("Mira") : QString("Old Tom"));
		QVERIFY(r.usecode().hasClass(NpcClassBase + n));
		// The slots: theirs is off the free list, and the rest of the list is whole.
		QCOMPARE(r.freeNpc() == n, false);

		// The same place again after a removal and a save between.
		QVERIFY(e.removeCharacter(map, i));
		QVERIFY(!w.usecode().hasClass(NpcClassBase + n));
		QVERIFY2(w.save(&error), qPrintable(error));
		World gone;
		QVERIFY2(gone.load(data_, QString(), &error), qPrintable(error));
		QVERIFY(!gone.findNpc(n, &m, &at));
		QCOMPARE(gone.freeNpcWithClass(), n);
		e.undo()->undo();
		QVERIFY2(w.save(&error), qPrintable(error));
		World back;
		QVERIFY2(back.load(data_, QString(), &error), qPrintable(error));
		QVERIFY(back.findNpc(n, &m, &at));
		QCOMPARE(int(back.map(m).items[at].contents.size()), 1);
		QCOMPARE(back.npcStats(n).hp, hp);
	}
	// One of the game's own goes, with their things, and the Avatar cannot.
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	Editor e;
	e.setWorld(&w);
	int m = 0, at = -1;
	QVERIFY(w.findNpc(1, &m, &at));
	QVERIFY(!e.removeCharacter(m, at));
	QVERIFY(w.findNpc(5, &m, &at));
	QVERIFY(e.removeCharacter(m, at));
	QVERIFY(w.usecode().hasClass(NpcClassBase + 5));	// a script of the game's stays
	QVERIFY2(w.save(&error), qPrintable(error));
	World r;
	QVERIFY2(r.load(data_, QString(), &error), qPrintable(error));
	QVERIFY(!r.findNpc(5, &m, &at));
	QCOMPARE(r.freeNpc(), 5);
}

void Rules::emptyWorld()
{
	QString error;
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	int before = 0;
	for (int m : w.mapNumbers())
		before += w.savedItemCount(m);
	Editor e;
	e.setWorld(&w);
	QElapsedTimer t;
	t.start();
	QVERIFY(e.emptyWorld());
	qInfo("%d items off in %lld ms", before, t.elapsed());
	QVERIFY(t.elapsed() < 20000);
	e.undo()->undo();
	int again = 0;
	for (int m : w.mapNumbers())
		again += w.savedItemCount(m);
	QCOMPARE(again, before);
	e.undo()->redo();
	QVERIFY2(w.save(&error), qPrintable(error));
	World r;
	QVERIFY2(r.load(data_, QString(), &error), qPrintable(error));
	int left = 0, people = 0;
	for (int m : r.mapNumbers())
		for (const MapItem &it : r.map(m).items)
			if (!it.deleted && it.parent < 0)
				(it.source == MapItem::Npc ? people : left)++;
	QCOMPARE(left, 1);
	QCOMPARE(people, 1);
	QVERIFY(Adventure::startEgg(r) >= 0);
	QVERIFY(Adventure::start(r).valid());
	if (const QString keep = qEnvironmentVariable("U8_KEEP"); !keep.isEmpty())
		QVERIFY(copyTree(data_, keep));
}

void Rules::talks()
{
	QString error;
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	Editor e;
	e.setWorld(&w);
	const int i = e.addCharacter(39, 12000, 16000, 48, 200, "Mira");
	QVERIFY(i >= 0);
	const int c = NpcClassBase + w.map(39).items[i].record;
	QVERIFY(!Talk::there(w.usecode(), c));
	Talk t;
	int bad;
	QVERIFY(!t.problem(&bad).isEmpty());
	t.first = "Good day, \"stranger\".";
	t.again = "You again!";
	t.metFlag = 7000;
	t.farewell = "Fare well.";
	t.topics = {{"Who are you?", "Mira, of course.", -1, -1, 7001}, {"What do you sell?", "Fish. Only fish.", 0, 7001, -1},
		{"Any news?", "The sea is calm.", -1, 7002, -1}};
	QVERIFY2(t.problem(&bad).isEmpty(), qPrintable(t.problem(&bad)));
	QByteArray file;
	UcNotes notes;
	QVERIFY2(t.write(w.usecode(), w.ucNotes(), c, &file, &notes, &error), qPrintable(error));
	QVERIFY(e.editUsecode(c, file, notes, "talk"));
	Talk back;
	QVERIFY2(Talk::read(w.usecode(), c, &back), qPrintable(t.source(true) + "\nis\n" + Ucdecomp::classText(w.usecode().record(c), c, &w.usecode(), &error)));
	QVERIFY(back == t);
	QCOMPARE(w.itemName(39, w.map(39).items[i]), QString("Mira"));	// the other routine is as it was
	// Changed and written again, it is the only one.
	t.topics.removeLast();
	t.again.clear();
	t.metFlag = -1;
	QVERIFY2(t.write(w.usecode(), w.ucNotes(), c, &file, &notes, &error), qPrintable(error));
	QVERIFY(e.editUsecode(c, file, notes, "talk"));
	QVERIFY(Talk::read(w.usecode(), c, &back));
	QVERIFY(back == t);
	QVERIFY(Talk::there(w.usecode(), NpcClassBase + 2) && !Talk::read(w.usecode(), NpcClassBase + 2, &back));	// Devon's own
	t.topics = {{"A", "a", 1, -1, -1}, {"B", "b", 0, -1, -1}};
	QVERIFY(!t.problem(&bad).isEmpty());
}

void Rules::tunesAndSounds()
{
	QString error, note;
	const QString kept = temp_->filePath("tunes-original");
	QVERIFY(copyTree(data_, kept));
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	Editor e;
	e.setWorld(&w);
	Flex music;
	QVERIFY(music.setData(w.media("SOUND/MUSIC.FLX"), "MUSIC", &error));
	const QStringList names = Tunes::names(music.record(0));
	QCOMPARE(names['1'], QString("intro"));
	QCOMPARE(names['b'], QString("combat"));
	int tunes = 0;
	for (int n = 1; n < 256; n++)
	{
		if (!music.size(n))
			continue;
		tunes++;
		QVector<Tunes::Event> a, b;
		QVERIFY2(Tunes::readXmi(music.record(n), &a, &error), qPrintable(error));
		if (n >= Tunes::AdLib && !names[n - Tunes::AdLib].isEmpty())
			QVERIFY2(Tunes::missing(a, music.record(Tunes::Instruments)).isEmpty(), qPrintable(QString::number(n)));
		QVERIFY(Tunes::readXmi(Tunes::writeXmi(a), &b, &error));
		QVERIFY(a == b);
		// As MIDI and back: the same notes at the same times.
		QVERIFY2(Tunes::readMidi(Tunes::writeMidi(a), &b, &error), qPrintable(error));
		auto notes = [](const QVector<Tunes::Event> &all) {
			QVector<QByteArray> out;
			for (const Tunes::Event &x : all)
				if (x.note())
					out << QByteArray::number(x.at) + ' ' + QByteArray::number(std::max(x.length, 1)) + ' ' + x.bytes.toHex();
			std::sort(out.begin(), out.end());
			return out;
		};
		const auto p = notes(a), q = notes(b);
		QCOMPARE(q.size(), p.size());
		int differ = 0;
		for (int i = 0; i < p.size(); i++)
			differ += p[i] != q[i];
		QVERIFY2(differ <= p.size() / 50, qPrintable(QString("tune %1: %2 of %3").arg(n).arg(differ).arg(p.size())));
	}
	QVERIFY(tunes > 50);
	QVector<Tunes::Event> none;
	QVERIFY(!Tunes::readMidi("nothing", &none, &error));

	SoundsView v(SoundsView::Tunes_), s(SoundsView::Effects_);
	v.setWorld(&w);
	s.setWorld(&w);
	connect(&v, &SoundsView::changeAsked, &e, &Editor::editMedia);
	QVERIFY(v.select('4'));	// docks
	const QByteArray midi = v.exported(&error);
	QVERIFY(midi.startsWith("MThd"));
	QVERIFY(v.select('1'));
	const QByteArray made = v.with(midi, &note, &error);
	QVERIFY2(!made.isEmpty(), qPrintable(error));
	QVERIFY(e.editMedia(v.path(), made, "tune"));
	QVERIFY(s.select(5));
	const QByteArray wav = s.exported(&error);
	QVERIFY(wav.startsWith("RIFF"));
	QVERIFY(s.select(6));
	const QByteArray effects = s.with(wav, &note, &error);
	QVERIFY2(!effects.isEmpty(), qPrintable(error));
	QVERIFY(e.editMedia(s.path(), effects, "sound"));
	QVERIFY(!s.with(midi, &note, &error).size());
	for (const Problem &p : Check::find(w))
		QVERIFY2(!p.text.contains(".FLX"), qPrintable(p.text));
	e.undo()->undo();
	QVERIFY(w.media("SOUND/SOUND.FLX") != effects);
	e.undo()->redo();
	World before;
	QVERIFY(before.load(kept, QString(), &error));
	int told = 0;
	for (const Change &c : Changes::between(before, w))
		told += c.what.contains("intro") || c.what.startsWith("sound 6");
	QCOMPARE(told, 3);

	// In a mod, over another change of the same file.
	QVERIFY2(w.save(&error), qPrintable(error));
	const QByteArray mod = Mod::make(w, {"Tunes", "", ""}, &error);
	QVERIFY2(!mod.isEmpty(), qPrintable(error));
	QVERIFY(mod.size() < 400000);
	World to;
	QVERIFY(to.load(kept, QString(), &error));
	Mod::Applied out;
	QVERIFY2(Mod::apply(to, mod, &out, &error), qPrintable(error));
	QVERIFY2(out.clashes.isEmpty(), qPrintable(out.clashes.join("; ")));
	// Record by record: the file may be laid out otherwise.
	auto sameRecords = [](const QByteArray &a, const QByteArray &b) {
		Flex x, y;
		if (!x.setData(a, QString(), nullptr) || !y.setData(b, QString(), nullptr) || x.count() != y.count())
			return false;
		for (int i = 0; i < x.count(); i++)
			if (x.record(i) != y.record(i))
				return false;
		return true;
	};
	int same = 0;
	for (auto f = out.files.cbegin(); f != out.files.cend(); ++f)
		same += f.key().endsWith("MUSIC.FLX") ? sameRecords(f.value(), made) : f.key().endsWith("SOUND.FLX") && sameRecords(f.value(), effects);
	QCOMPARE(same, 2);
}

void Rules::otherFilms()
{
	QString error;
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const QByteArray was = w.media("STATIC/EINTRO.SKF");
	QVERIFY(!was.isEmpty());
	Film f;
	QVERIFY2(f.load(Film::nothing(was), &error), qPrintable(error));
	QVERIFY(f.length() < 500);
	QCOMPARE(f.pictures(), 0);
	QImage red(640, 400, QImage::Format_RGB32), many(320, 200, QImage::Format_RGB32);
	red.fill(QColor(200, 0, 0));
	for (int y = 0; y < 200; y++)
		for (int x = 0; x < 320; x++)
			many.setPixel(x, y, qRgb(x * 255 / 319, y * 255 / 199, (x * 7 + y * 13) & 255));
	const QByteArray made = Film::slides(was, {red, many}, 3, 49, &error);
	QVERIFY2(!made.isEmpty(), qPrintable(error));
	QVERIFY2(f.load(made, &error), qPrintable(error));
	QCOMPARE(f.pictures(), 2);
	QVERIFY(f.length() > 8000 && f.length() < 13000);
	const QColor c = f.at(2500).pixelColor(160, 100);
	QVERIFY2(c.red() > 180 && c.green() < 20, qPrintable(c.name()));
	double off = 0;
	const QImage second = f.at(f.length() - 2500);
	for (int y = 0; y < 200; y += 5)
		for (int x = 0; x < 320; x += 5)
			off += std::abs(qRed(second.pixel(x, y)) - qRed(many.pixel(x, y))) / 2560.0;
	QVERIFY2(off < 40, qPrintable(QString::number(off)));
	QVERIFY(Film::slides(was, {}, 3, 0, &error).isEmpty());
	// Never taken away.
	Editor e;
	e.setWorld(&w);
	QVERIFY(!e.editMedia("STATIC/EINTRO.SKF", QByteArray(), "gone"));
	QVERIFY(e.editMedia("STATIC/EINTRO.SKF", Film::nothing(was), "skip"));
	QVERIFY(e.editMedia("STATIC/ENDGAME.SKF", made, "slides"));
	QVERIFY2(w.save(&error), qPrintable(error));
	World r;
	QVERIFY(r.load(data_, QString(), &error));
	QCOMPARE(r.media("STATIC/ENDGAME.SKF"), made);
	if (const QString keep = qEnvironmentVariable("U8_KEEP"); !keep.isEmpty())
		QVERIFY(copyTree(data_, keep + "-films"));
}

// Group G: what the editor had not reached. Each kind of file: read and written back the same, changed, saved,
// undone.
void Rules::animations()
{
	const QString path = "STATIC/ANIM.DAT";
	QString error;
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	Anims::All all;
	QVERIFY2(Anims::read(w.media(path), &all, &error), qPrintable(error));
	QVERIFY(all.size() > 50);
	QCOMPARE(Anims::write(all), w.media(path));
	const QByteArray flex = Anims::asFlex(w.media(path), &error);
	QCOMPARE(Anims::fromFlex(flex, &error), w.media(path));
	// Every step is written as it was read.
	for (const Anims::Set &s : all)
		for (const QByteArray &a : s)
		{
			QByteArray again = a;
			for (int d = 0; d < Anims::Directions; d++)
				for (int i = 0; i < Anims::steps(a); i++)
					Anims::setStep(&again, d, i, Anims::step(a, d, i));
			QCOMPARE(again, a);
		}

	Editor e;
	e.setWorld(&w);
	AnimView view;
	view.show();
	view.setWorld(&w);
	connect(&view, &FileView::changeAsked, &e, &Editor::editMedia);
	connect(&e, &Editor::mediaChanged, &view, &FileView::reload);
	const QByteArray before = w.media(path);
	QVERIFY(view.select(1, 0));
	int with = -1;
	for (int set : all[1].keys())
		if (view.select(1, set) && view.withSteps(Anims::steps(all[1][set]) + 1, &error).isEmpty())
			with = set;
	QVERIFY(with >= 0);	// the Avatar holds a weapon in one, so its steps are counted
	const int other = all.keys().last();
	QVERIFY(view.select(other, all[other].firstKey()));
	const int steps = Anims::steps(all[other].first());
	const QByteArray longer = view.withSteps(steps + 1, &error);
	QVERIFY2(!longer.isEmpty(), qPrintable(error));
	QVERIFY(e.editMedia(path, longer, "longer"));
	Anims::Step s = Anims::step(all[other].first(), 4, 0);
	s.sound = 7;
	s.flipped = !s.flipped;
	QVERIFY(e.editMedia(path, view.withStep(0, s), "step"));
	QVERIFY2(w.save(&error), qPrintable(error));
	World r;
	QVERIFY2(r.load(data_, QString(), &error), qPrintable(error));
	Anims::All now;
	QVERIFY2(Anims::read(r.media(path), &now, &error), qPrintable(error));
	QCOMPARE(Anims::steps(now[other].first()), steps + 1);
	// In the direction the view shows; the others are as they were.
	QVERIFY(Anims::step(now[other].first(), 4, 0) == s);
	QVERIFY(Anims::step(now[other].first(), 0, 0) == Anims::step(all[other].first(), 0, 0));
	QVERIFY(now[1] == all[1]);
	e.undo()->undo();
	e.undo()->undo();
	QCOMPARE(w.media(path), before);
	// Pictures are drawn, and one that the other shape has not is refused.
	QVERIFY(view.select(1, 0));
	const QImage a = view.picture(0);
	QVERIFY(a != QImage(a.size(), a.format()));
	int small = 0;
	for (int k = 2; k < 1024 && !small; k++)
		if (w.shapes().frameCount(k) == 1)
			small = k;
	QVERIFY(view.copied(small, &error).isEmpty() && !error.isEmpty());
	e.setWorld(nullptr);
	view.setWorld(nullptr);
}

void Rules::texts()
{
	QString error;
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const QVector<Texts::Text> all = Texts::all(w.usecode());
	QVERIFY(all.size() > 3000);
	Editor e;
	e.setWorld(&w);
	TextsView view(&e);
	view.show();
	view.setWorld(&w);
	connect(&e, &Editor::usecodeChanged, &view, [&view] { view.usecodeChanged(); });
	QStringList refusals;
	connect(&view, &FileView::refused, this, [&](const QString &why) { refusals << why; });
	QCOMPARE(view.count(), int(all.size()));
	int row = -1;
	for (int i = 0; i < all.size() && row < 0; i++)
		if (all[i].shown().size() > 12 && !all[i].shown().contains('\n'))
			row = i;
	const Texts::Text t = all[row];
	// A name and a comment given to the script stay with their places, though the code behind the text moves.
	const QByteArray file = w.usecode().file();
	QVERIFY2(view.change(row, "A text that is quite a lot longer than what was there before."), qPrintable(refusals.join(' ')));
	const QVector<Texts::Text> then = Texts::all(w.usecode());
	int found = 0;
	for (const Texts::Text &x : then)
		if (x.classId == t.classId && x.shown().startsWith("A text that is quite"))
			found = x.times;
	QCOMPARE(found, t.times);
	QVector<Ucdecomp::Routine> routines;
	QVERIFY2(Ucdecomp::decompile(w.usecode().record(t.classId), t.classId, &routines, &error), qPrintable(error));
	e.undo()->undo();
	QCOMPARE(w.usecode().file(), file);
	view.setFilter("Avatar");
	const int shown = view.count();
	QVERIFY(shown > 10 && shown < all.size());
	const int n = view.replaceAll("Avatar", "Wanderer");
	QVERIFY2(n > 10, qPrintable(refusals.join(' ')));
	QCOMPARE(e.undo()->index(), 1);
	int left = 0;
	for (const Texts::Text &x : Texts::all(w.usecode()))
		left += x.shown().contains("Wanderer") ? 1 : 0;
	QVERIFY(left >= n);
	QVERIFY2(w.save(&error), qPrintable(error));
	World r;
	QVERIFY2(r.load(data_, QString(), &error), qPrintable(error));
	QCOMPARE(r.usecode().file(), w.usecode().file());
	// No letter for it: refused, and nothing changed.
	refusals.clear();
	view.setFilter(QString());
	QVERIFY(!view.change(0, QString(QChar(0x4e00))));
	QCOMPARE(refusals.size(), 1);
	e.setWorld(nullptr);
	view.setWorld(nullptr);
}

void Rules::rolls()
{
	QString error;
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	Scenes::setLetters(Language::letters(w.media("STATIC/U8FONTS.FLX"), TranslateDialog::bundledFonts()));
	for (const char *path : {"STATIC/ECREDITS.DAT", "STATIC/QUOTES.DAT"})
	{
		const QByteArray was = w.media(path);
		QVERIFY(!was.isEmpty());
		const QString text = Rolls::text(was);
		QVERIFY(text.size() > 100);
		const QByteArray again = Rolls::file(text, Scenes::knownLetters(), &error);
		QVERIFY2(!again.isEmpty(), qPrintable(error));
		QCOMPARE(Rolls::text(again), text);
		QCOMPARE(Rolls::scrambled(Rolls::scrambled(was)), was);
	}
	Editor e;
	e.setWorld(&w);
	RollsView view;
	view.show();
	view.setWorld(&w);
	connect(&view, &FileView::changeAsked, &e, &Editor::editMedia);
	const QByteArray was = w.media("STATIC/ECREDITS.DAT");
	view.setText(Rolls::text(was) + "\n&Someone New");
	view.apply();
	QVERIFY(w.media("STATIC/ECREDITS.DAT") != was);
	QVERIFY2(w.save(&error), qPrintable(error));
	World r;
	QVERIFY2(r.load(data_, QString(), &error), qPrintable(error));
	QVERIFY(Rolls::text(r.media("STATIC/ECREDITS.DAT")).contains("Someone New"));
	e.undo()->undo();
	QCOMPARE(w.media("STATIC/ECREDITS.DAT"), was);
	e.setWorld(nullptr);
	view.setWorld(nullptr);
}

void Rules::interfacePictures()
{
	QString error;
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const Palette &palette = w.shapes().palette();
	int pictures = 0;
	for (const char *path : {"STATIC/U8GUMPS.FLX", "STATIC/U8FONTS.FLX", "STATIC/U8MOUSE.SHP"})
	{
		QVector<QByteArray> records{w.media(path)};
		Flex f;
		if (QString(path).endsWith(".FLX"))
		{
			QVERIFY(f.setData(w.media(path), path, &error));
			records.clear();
			for (int i = 0; i < f.count(); i++)
				records << f.record(i);
		}
		for (const QByteArray &r : records)
		{
			const QVector<Frame> frames = Sprites::framesOf(r, palette);
			if (r.isEmpty() || frames.isEmpty())
				continue;
			const QByteArray made = Sprites::encodeRecord(frames, &error);
			QVERIFY2(!made.isEmpty(), qPrintable(error));
			const QVector<Frame> again = Sprites::framesOf(made, palette);
			QCOMPARE(again.size(), frames.size());
			for (int i = 0; i < frames.size(); i++)
			{
				QCOMPARE(again[i].image, frames[i].image);
				QCOMPARE(QPoint(again[i].xoff, again[i].yoff), QPoint(frames[i].xoff, frames[i].yoff));
				QCOMPARE(again[i].packed, frames[i].packed);
				pictures++;
			}
		}
	}
	QVERIFY(pictures > 500);

	Editor e;
	e.setWorld(&w);
	ArtView view;
	view.show();
	view.setWorld(&w);
	connect(&view, &FileView::changeAsked, &e, &Editor::editMedia);
	connect(&e, &Editor::mediaChanged, &view, &FileView::reload);
	QVERIFY(view.count() > 50);
	int with = 0;
	for (int i = 1; i < 60 && !with; i++)
		if (view.select("STATIC/U8GUMPS.FLX", i) && view.area().width() > 20)
			with = i;
	QVERIFY(with);
	const QRect was = view.area();
	view.setArea(was.adjusted(2, 0, 0, 0));
	QCOMPARE(view.area(), was.adjusted(2, 0, 0, 0));
	e.undo()->undo();
	QCOMPARE(view.area(), was);

	// The sprite window on a letter of a font.
	Flex fonts;
	QVERIFY(fonts.setData(w.media("STATIC/U8FONTS.FLX"), "f", &error));
	SpriteEditor sprite(w, &e, "STATIC/U8FONTS.FLX", 0, 'A');
	sprite.show();
	QCOMPARE(sprite.frames().size(), Sprites::framesOf(fonts.record(0), palette).size());
	auto *canvas = sprite.findChild<SpriteCanvas *>();
	QVERIFY(canvas);
	const std::vector<uint8_t> letter = sprite.frames()['A'].pixels;
	canvas->setTool(SpriteCanvas::Fill);
	canvas->setColor(5);
	QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, canvas->rect().center());
	QVERIFY(sprite.apply());
	QVERIFY2(w.save(&error), qPrintable(error));
	World r;
	QVERIFY2(r.load(data_, QString(), &error), qPrintable(error));
	Flex now;
	QVERIFY(now.setData(r.media("STATIC/U8FONTS.FLX"), "f", &error));
	const QVector<Frame> letters = Sprites::framesOf(now.record(0), palette);
	QVERIFY(letters['A'].pixels != letter);
	QVERIFY(!letters['A'].packed);
	for (int i = 1; i < fonts.count(); i++)
		QCOMPARE(now.record(i), fonts.record(i));
	e.undo()->undo();
	QCOMPARE(w.media("STATIC/U8FONTS.FLX"), fonts.bytes());
	e.setWorld(nullptr);
	view.setWorld(nullptr);
}

void Rules::colours()
{
	QString error;
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	Editor e;
	e.setWorld(&w);
	ColoursView view;
	view.show();
	view.setWorld(&w);
	const QByteArray pal = w.media("STATIC/U8PAL.PAL"), mix = w.media("STATIC/XFORMPAL.DAT");
	const QRgb was = w.shapes().palette().color(100);
	// The same colour gives the same file.
	QCOMPARE(view.withColour(100, QColor::fromRgb(was)), pal);
	QVERIFY(e.editMedia("STATIC/U8PAL.PAL", view.withColour(100, QColor(255, 0, 255)), "c"));
	QCOMPARE(w.shapes().palette().color(100), qRgb(255, 0, 255));
	const QByteArray mixed = view.withMix(8, QColor(0, 255, 0), 0.5);
	QCOMPARE(mixed.size(), mix.size());
	Flex one, other;
	QVERIFY(one.setData(mix, "m", &error) && other.setData(mixed, "m", &error));
	int differ = 0;
	for (int i = 0; i < one.size(0); i++)
		differ += one.data(0)[i] != other.data(0)[i];
	QVERIFY2(differ > 20 && differ <= 256, qPrintable(QString::number(differ)));	// its table and no other
	QVERIFY(e.editMedia("STATIC/XFORMPAL.DAT", mixed, "m"));
	QVERIFY2(w.save(&error), qPrintable(error));
	World r;
	QVERIFY2(r.load(data_, QString(), &error), qPrintable(error));
	QCOMPARE(r.shapes().palette().color(100), qRgb(255, 0, 255));
	QCOMPARE(r.media("STATIC/XFORMPAL.DAT"), mixed);
	e.undo()->undo();
	e.undo()->undo();
	QCOMPARE(w.shapes().palette().color(100), was);
	QCOMPARE(w.media("STATIC/XFORMPAL.DAT"), mix);
	QImage image(16, 16, QImage::Format_RGB32);
	for (int i = 0; i < 256; i++)
		image.setPixel(i % 16, i / 16, w.shapes().palette().color(i));
	QCOMPARE(view.fromImage(image, &error), pal);
	QVERIFY(view.fromImage(QImage(5, 5, QImage::Format_RGB32), &error).isEmpty());
	e.setWorld(nullptr);
	view.setWorld(nullptr);
}

void Rules::avatarData()
{
	QString error;
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	Editor e;
	e.setWorld(&w);
	const QByteArray was = w.avatarData();
	QCOMPARE(int(was.size()), int(World::AvatarBytes));
	QByteArray named = was;
	named[World::AvatarName] = 'K';
	// The save new games begin from: a name would skip the beginning.
	QVERIFY(w.startsNewGames());
	QVERIFY(!e.editAvatar(named));
	QByteArray points = was;
	points[0] = char(600 & 0xff);
	points[1] = char(600 >> 8);
	QVERIFY(e.editAvatar(points));
	QVERIFY(w.dirty());
	QVERIFY2(w.save(&error), qPrintable(error));
	World r;
	QVERIFY2(r.load(data_, QString(), &error), qPrintable(error));
	QCOMPARE(r.avatarData(), points);
	e.undo()->undo();
	QCOMPARE(w.avatarData(), was);
	e.setWorld(nullptr);
	// Another save takes one.
	QVERIFY(QFile::copy(World::filePath(data_, "SAVEGAME/U8SAVE.000"), data_ + "/SAVEGAME/U8SAVE.001"));
	World o;
	QVERIFY2(o.load(data_, data_ + "/SAVEGAME/U8SAVE.001", &error), qPrintable(error));
	e.setWorld(&o);
	QVERIFY(e.editAvatar(named));
	QVERIFY2(o.save(&error), qPrintable(error));
	SaveFile save;
	QVERIFY(save.load(data_ + "/SAVEGAME/U8SAVE.001", &error));
	QCOMPARE(save.file("AVATAR.DAT"), named);
	e.setWorld(nullptr);
}

void Rules::copiedPerson()
{
	QString error;
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	Editor e;
	e.setWorld(&w);
	int map = -1, who = -1;
	size_t most = 0;
	for (int m : w.mapNumbers())
		for (size_t i = 0; m > 0 && i < w.map(m).items.size(); i++)	// map 0 is no place
			if (const MapItem &it = w.map(m).items[i]; it.source == MapItem::Npc && it.parent < 0 && !it.deleted && it.record >= World::FirstNpc && (who < 0 || it.contents.size() > most))
			{
				most = it.contents.size();
				map = m;
				who = int(i);
			}
	QVERIFY(who >= 0);
	// The game gives people their things as it goes, so here they get some: a bag with a thing in it, and armour.
	connect(&e, &Editor::refused, this, [](const QString &why) { qInfo("%s", qPrintable(why)); });
	int bag = -1;
	bag = e.putInside(map, who, 529, 0);
	QVERIFY(bag >= 0);
	QVERIFY(e.putInside(map, bag, 82, 0) >= 0);
	int worn = -1;
	for (int s = 1; s < 1024 && worn < 0; s++)
		if (w.shapes().type(s).equipType && !w.shapes().type(s).fixed)
			worn = e.putInside(map, who, s, 0);
	QVERIFY(worn >= 0);
	QVERIFY(w.map(map).items[worn].flags & FlagEquipped);
	const int done = e.undo()->index();
	const auto carried = [](const World &w, int m, int i) {
		QStringList out;
		std::function<void(int, int)> walk = [&](int at, int depth) {
			for (int c : w.map(m).items[at].contents)
				if (const MapItem &k = w.map(m).items[c]; !k.deleted)
				{
					out << QString("%1:%2/%3/%4").arg(depth).arg(k.shape).arg(k.frame).arg(k.flags & FlagEquipped);
					walk(c, depth + 1);
				}
		};
		walk(i, 0);
		out.sort();
		return out;
	};
	const MapItem from = w.map(map).items[who];
	const int count = w.savedItemCount(map);
	QCOMPARE(carried(w, map, who).size(), 3);
	const int copy = e.copyCharacter(map, who, 64, 0, "Second");
	QVERIFY(copy >= 0);
	QCOMPARE(e.undo()->index(), done + 1);
	const int n = w.map(map).items[copy].record;
	QCOMPARE(carried(w, map, copy), carried(w, map, who));
	QVERIFY2(w.save(&error), qPrintable(error));
	World r;
	QVERIFY2(r.load(data_, QString(), &error), qPrintable(error));
	int m = 0, at = 0;
	QVERIFY(r.findNpc(n, &m, &at));
	QCOMPARE(m, map);
	QCOMPARE(int(r.map(m).items[at].shape), int(from.shape));
	QCOMPARE(int(r.map(m).items[at].x), from.x + 64);
	QCOMPARE(carried(r, m, at), carried(w, map, who));
	QCOMPARE(r.npcStats(n).hp, w.npcStats(from.record).hp);
	QCOMPARE(r.npcStats(n).str, w.npcStats(from.record).str);
	QCOMPARE(r.itemName(m, r.map(m).items[at]), QString("Second"));
	e.undo()->undo();
	QCOMPARE(w.savedItemCount(map), count);
	QVERIFY(!w.usecode().hasClass(NpcClassBase + n));
	e.undo()->redo();
	QCOMPARE(carried(w, map, copy), carried(w, map, who));
	e.setWorld(nullptr);
}

void Rules::freeShape()
{
	QString error;
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	int used = -1, free = -1;
	for (int s = 1; s < 1024; s++)
		(w.shapeUse(s).isEmpty() ? free : used) = s;
	QVERIFY(used > 0 && free > 0);
	for (int s : {used, free})
	{
		ShapeTypeDialog d(w, s, 0);
		int family = 0;
		for (QComboBox *b : d.findChildren<QComboBox *>())
			if (b->count() == 16)
			{
				family++;
				QCOMPARE(b->isEnabled(), s == free);
				if (s == free)
					b->setCurrentIndex(FamilyContainer);
			}
		QCOMPARE(family, 1);
		// Nothing touched: the same record.
		if (s == used)
		{
			char a[8] = {}, b[8] = {};
			d.type().encode(a);
			w.shapes().type(s).encode(b);
			QCOMPARE(QByteArray(a, 8), QByteArray(b, 8));
		}
		else
			QCOMPARE(int(d.type().family), int(FamilyContainer));
	}
}

// A mod carries each of them, joins what two mods change, and takes it off again.
void Rules::newFilesInMods()
{
	QString error;
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	Editor e;
	e.setWorld(&w);
	Scenes::setLetters(Language::letters(w.media("STATIC/U8FONTS.FLX"), TranslateDialog::bundledFonts()));
	AnimView anims;
	anims.show();
	anims.setWorld(&w);
	ColoursView colours;
	colours.show();
	colours.setWorld(&w);
	Anims::All all;
	QVERIFY(Anims::read(w.media("STATIC/ANIM.DAT"), &all, &error));
	const int other = all.keys().last();
	QVERIFY(anims.select(other, all[other].firstKey()));
	Anims::Step s = Anims::step(all[other].first(), 4, 0);
	s.sound = s.sound == 9 ? 10 : 9;
	QVERIFY(e.editMedia("STATIC/ANIM.DAT", anims.withStep(0, s), "a"));
	QVERIFY(e.editMedia("STATIC/U8PAL.PAL", colours.withColour(100, QColor(255, 0, 255)), "p"));
	QVERIFY(e.editMedia("STATIC/XFORMPAL.DAT", colours.withMix(9, QColor(255, 0, 0), 0.5), "x"));
	QVERIFY(e.editMedia("STATIC/ECREDITS.DAT", Rolls::file(Rolls::text(w.media("STATIC/ECREDITS.DAT")) + "\nMore", Scenes::knownLetters(), &error), "r"));
	QMap<QString, QByteArray> want;
	for (const char *p : {"STATIC/ANIM.DAT", "STATIC/U8PAL.PAL", "STATIC/XFORMPAL.DAT", "STATIC/ECREDITS.DAT"})
		want[p] = w.media(p);
	QVERIFY2(w.save(&error), qPrintable(error));
	// What Changed tells of each of them, and the check finds nothing wrong with them.
	QVector<Change> changes;
	QVERIFY2(Changes::find(w, &changes, &error), qPrintable(error));
	QVERIFY(changes.size() >= 4);
	QSet<QString> known;
	QVERIFY2(Check::original(data_, QString(), &known, &error), qPrintable(error));
	for (const Problem &p : Check::find(w))
		QVERIFY2(known.contains(p.key), qPrintable(p.text));
	e.setWorld(nullptr);
	anims.setWorld(nullptr);
	colours.setWorld(nullptr);
	const QByteArray mod = Mod::make(w, {"m", "", ""}, &error);
	QVERIFY2(!mod.isNull(), qPrintable(error));
	init();		// the game as it was
	auto at = std::make_unique<World>();
	QVERIFY2(at->load(data_, QString(), &error), qPrintable(error));
	QHash<QString, QByteArray> with;
	Mod::Applied made;
	QVERIFY2(putOn(at, with, mod, &made, &error), qPrintable(error));
	QVERIFY2(made.clashes.isEmpty(), qPrintable(made.clashes.join('\n')));
	for (auto f = want.cbegin(); f != want.cend(); ++f)
		QVERIFY2(at->media(f.key()) == f.value(), qPrintable(f.key()));
}

// Not a check of its own: makes a folder to start in U8.EXE. U8_DOS is the new folder, U8_DOS_SAVE a saved game in
// progress. The game starts from that save, changed here: every translucent shape written by the editor (1), some of
// them round the Avatar, whole and cut by the screen's edges, on the map the save has loaded (5); and a character from
// another map beside them, saved, changed and saved again (4).
void Rules::forDos()
{
	const QString to = qEnvironmentVariable("U8_DOS"), from = qEnvironmentVariable("U8_DOS_SAVE");
	if (to.isEmpty() || from.isEmpty())
		QSKIP("Only with U8_DOS and U8_DOS_SAVE.");
	const QString mine = data_ + "/SAVEGAME/U8SAVE.000";
	QVERIFY(QFile::remove(mine) && QFile::copy(from, mine));
	QFile::setPermissions(mine, QFile::permissions(mine) | QFileDevice::WriteOwner);
	QString error;
	World w;
	QVERIFY2(w.load(data_, mine, &error), qPrintable(error));
	int m = 0, avatar = -1;
	QVERIFY(w.findNpc(1, &m, &avatar));
	QCOMPARE(m, w.openMap());
	const MapItem me = w.map(m).items[avatar];
	QVector<int> seen;
	int written = 0;
	for (int s = 1; s < 1024; s++)
	{
		if (!w.shapes().type(s).trans || !w.shapes().frameCount(s))
			continue;
		const QVector<Frame> frames = w.shapes().frames(s);
		QVERIFY2(w.setShapeFrames(s, frames, &error), qPrintable(error));
		written++;
		const Frame *f = w.shapes().frame(s, 0);
		if (f && f->width > 24 && f->height > 16 && !w.shapes().type(s).isEgg())
			seen << s;
	}
	QVERIFY(seen.size() > 5);
	int placed = 0;
	for (int ring = 1; ring <= 4; ring++)
		for (int k = 0; k < 8; k++, placed++)
		{
			static const int dx[] = {1, 1, 0, -1, -1, -1, 0, 1}, dy[] = {0, 1, 1, 1, 0, -1, -1, -1};
			MapItem i;
			i.shape = uint16_t(seen[placed % seen.size()]);
			i.x = uint16_t(me.x + dx[k] * ring * 192);
			i.y = uint16_t(me.y + dy[k] * ring * 192);
			i.z = uint8_t(me.z + 8);
			i.flags = placed % 2 ? FlagFlipped : 0;
			w.addItem(m, i, -1);
		}
	int n = 0, home = 0, at = -1;
	for (int k = World::FirstNpc; k <= World::LastNpc && !n; k++)
		if (w.findNpc(k, &home, &at) && home != m && home > 0)
			n = k;
	QVERIFY(n);
	QHash<int, int> there, back;
	const int now = w.moveNpc(home, at, m, &there, &back);
	MapItem it = w.map(m).items[now];
	it.x = uint16_t(me.x + 96);
	it.y = uint16_t(me.y + 96);
	it.z = me.z;
	w.setItem(m, now, it);
	QVERIFY2(w.save(&error), qPrintable(error));
	it = w.map(m).items[now];
	it.x = uint16_t(it.x + 32);
	w.setItem(m, now, it);
	QVERIFY2(w.save(&error), qPrintable(error));
	QCOMPARE(broken(cacheOf(mine), w.shapes()), QString());
	QVERIFY(copyTree(data_, to));
	qInfo("map %d, the Avatar at %d %d %d; %d translucent shapes written, %d items placed, character %d from map %d", m, me.x, me.y, me.z, written, placed, n, home);
}

void Rules::newTabs()
{
	MainWindow window;
	window.resize(1400, 900);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	Workspaces *tabs = window.tabs();
	const QString shots = qEnvironmentVariable("U8_SHOTS");
	for (QWidget *v : QList<QWidget *>{window.textsView(), window.rollsView(), window.animView(), window.artView(), window.coloursView()})
	{
		tabs->setCurrentWidget(v);
		QCOMPARE(tabs->currentWidget(), v);
		QTest::qWait(100);
		QVERIFY(v->isVisible());
		if (!shots.isEmpty())
			QVERIFY(window.grab().save(shots + "/new-" + tabs->tabText(tabs->currentIndex()) + ".png"));
	}
	QVERIFY(window.textsView()->count() > 3000);
	QVERIFY(window.artView()->count() > 50);
	QVERIFY(window.animView()->shape() >= 0);
}

QTEST_MAIN(Rules)
#include "rules.moc"
