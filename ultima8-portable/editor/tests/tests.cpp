// u8edit-tests: the editor against a copy of the game's data (U8_DATA).
//
//   U8_DATA=~/games/ultima8 QT_QPA_PLATFORM=offscreen build/editor/u8edit-tests
//
// The files are read and written back unchanged, then the main window is driven as a user would:
// select, drag, undo, place, delete, change a weapon, save; and what was saved is read again.

#include <QWheelEvent>
#include <QMouseEvent>
#include <QComboBox>
#include <QCheckBox>
#include <QGroupBox>
#include <QToolButton>
#include <QTreeWidget>
#include <QUndoStack>
#include <QCryptographicHash>
#include <QDir>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QLineEdit>
#include <QFile>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QMessageBox>
#include <QTimer>
#include <QSettings>
#include <QLabel>
#include <QTabWidget>
#include <QTcpSocket>
#include <QtEndian>
#include <QtTest>

#include "data/itemcache.h"
#include "data/itemnames.h"
#include "data/language.h"
#include "data/world.h"
#include "ui/modlist.h"
#include "ui/breakdialog.h"
#include "data/ucvm.h"
#include "data/debugpoint.h"
#include "data/changes.h"
#include "data/check.h"
#include "data/modfile.h"
#include "data/gamefiles.h"
#include "data/recovery.h"
#include "data/scene.h"
#include "ui/filmview.h"
#include "ui/names.h"
#include "ui/changesview.h"
#include "ui/checkview.h"
#include "ui/edits.h"
#include "ui/gamedata.h"
#include "ui/importdialog.h"
#include "ui/itempanel.h"
#include "ui/shapebrowser.h"
#include "ui/globeditor.h"
#include "ui/globpicker.h"
#include "ui/mainwindow.h"
#include "ui/translatedialog.h"
#include "ui/mapview.h"
#include "ui/scenepreview.h"
#include "ui/scenesview.h"
#include "ui/searchpanel.h"
#include "ui/itemlist.h"
#include "ui/liveedits.h"
#include "ui/livelink.h"
#include "ui/spriteeditor.h"
#include "ui/shapetype.h"
#include "data/sprites.h"
#include "ui/manualview.h"
#include "ui/flagsview.h"
#include "ui/usecodesource.h"
#include "ui/usecodeview.h"
#include "ui/usecodegraph.h"
#include "ui/voicesview.h"
#include "ui/workspaces.h"
#include "data/voices.h"
#include "data/ucasm.h"
#include "data/ucdecomp.h"
#include "data/uccomp.h"
#include "data/uclink.h"
#include "data/ucnotes.h"
#include "data/ucgen.h"
#include "data/ucparse.h"
#include "data/ucplaces.h"
#include "ui/codetext.h"

#include <QGraphicsScene>
#include <QPlainTextEdit>
#include <QListWidget>
#include <QProcess>
#include <QRandomGenerator>
#include <QListView>
#include <QPushButton>
#include <QPainter>
#include <QSignalSpy>
#include <QRegularExpression>
#include "data/disasm.h"
#include "data/ucode.h"

#include <QToolBar>
#include <QDataStream>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>

#include <QTextBlock>
#include <QScrollBar>
#include <QTextBrowser>

namespace
{

QString find(const QString &dir, const QString &name)
{
	QDir d(dir);
	for (const QString &e : d.entryList(QDir::AllEntries | QDir::NoDotAndDotDot))
		if (e.compare(name, Qt::CaseInsensitive) == 0)
			return d.filePath(e);
	return QString();
}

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

// The item a map's NPC number stands for.
int npcItem(const World &w, int map, int npc)
{
	const auto &items = w.map(map).items;
	for (size_t i = 0; i < items.size(); i++)
		if (!items[i].deleted && items[i].source == MapItem::Npc && items[i].parent < 0 && items[i].record == npc)
			return int(i);
	return -1;
}

// A mouse move with buttons held, sent to the widget itself: QTest::mouseMove moves the cursor
// instead in some Qt versions (6.2), which the offscreen platform never turns into an event.
void mouseMove(QWidget *w, QPoint at, Qt::MouseButtons buttons = Qt::LeftButton)
{
	QMouseEvent e(QEvent::MouseMove, QPointF(at), QPointF(w->mapToGlobal(at)), Qt::NoButton, buttons, Qt::NoModifier);
	QApplication::sendEvent(w, &e);
}

// A point in the view where the item is drawn, or (-1, -1).
QPoint whereIs(MapView *view, int item)
{
	for (int r = 0; r < 60; r++)
		for (int dy = -r; dy <= r; dy++)
			for (int dx = -r; dx <= r; dx++)
			{
				const QPoint p = view->rect().center() + QPoint(dx, dy);
				const QPointF m = view->center() + (QPointF(p) - QPointF(view->width() / 2.0, view->height() / 2.0)) / view->zoom();
				if (view->render().pick(m.toPoint(), view->options()) == item)
					return p;
			}
	return QPoint(-1, -1);
}

}

class Tests : public QObject
{
	Q_OBJECT

private slots:
	void initTestCase();
	void init();
	void roundTrip();
	void translation();
	void editInWindow();
	void itemNames();
	void panelSizes();
	void flags();
	void groupEdits();
	void doorsAndKeys();
	void picking();
	void manual();
	void usecodeListing();
	void usecodeGraph();
	void usecodeAssembly();
	void usecodeDecompile();
	void usecodeGenerate();
	void usecodeUnchanged();
	void usecodeStrings();
	void usecodePadded();
	void usecodeEdited();
	void usecodeMistakes();
	void usecodeSourcePage();
	void usecodeNotes();
	void usecodeNotesFile();
	void usecodeNaming();
	void newMap();
	void inventory();
	void scenes();
	void playedScenes();
	void playedScenesPage();
	void newClass();
	void searchEveryMap();
	void levelItemList();
	void placingBlocks();
	void shapeTypes();
	void sprites();
	void breakApartGlob();
	void makeGlobs();
	void globViews();
	void globEditor();
	void globPaint();
	void globFit();
	void savedMap();
	void npcToAnotherMap();
	void unfinishedScene();
	void startingThePort();
	void gameNames();
	void changedOutside();
	void recovery();
	void checkTheMod();
	void copyPaste();
	void importMap();
	void modDifferences();
	void modFile();
	void modsTogether();
	void modUsecode();
	void modFollows();
	void modByContent();
	void modWindow();
	void keysAndToolbar();
	void voiceSounds();
	void voices();
	void voiceMods();
	void films();
	void liveLink();
	void joinedGame();
	void modList();
	void liveItems();
	void usecodePlaces();
	void usecodeRunning();
	void usecodeStopped();
	void usecodeTrace();
	void debugWords();
	void usecodePoints();
	void scenePreview();
	void liveGame();

private:
	QTemporaryDir temp_;
	QString data_;
};

// The tests share one copy of the game, and some save into it: each starts from the usecode, the
// fixed items and the saved game as they were.
void Tests::init()
{
	const QDir d(data_);
	for (const char *file : {"USECODE/EUSECODE.FLX", "STATIC/FIXED.DAT", "STATIC/GLOB.FLX", "STATIC/TYPEFLAG.DAT", "STATIC/U8SHAPES.FLX",
			"U8.EXE", "SAVEGAME/U8SAVE.000"})
	{
		const QString orig = d.filePath(QString::fromLatin1(file) + ".orig");
		if (!QFile::exists(orig))
			continue;
		QVERIFY(QFile::remove(d.filePath(file)));
		QVERIFY(QFile::rename(orig, d.filePath(file)));
	}
	const QDir sound(d.filePath("SOUND"));
	for (const QString &orig : sound.entryList({"*.orig"}, QDir::Files))
	{
		QFile::remove(sound.filePath(orig.chopped(5)));
		QVERIFY(QFileInfo(sound.filePath(orig)).size() ? QFile::rename(sound.filePath(orig), sound.filePath(orig.chopped(5)))
			: QFile::remove(sound.filePath(orig)));
	}
	for (const char *file : {"USECODE/EUSECODE.notes.json", "USECODE/EUSECODE.notes.json.unread",
			"USECODE/EUSECODE.notes.json.unread2", "u8edit-names.json", "u8edit-names.json.unread"})
		QFile::remove(d.filePath(file));
}

void Tests::initTestCase()
{
	QStandardPaths::setTestModeEnabled(true);
	const QString source = qEnvironmentVariable("U8_DATA");
	if (source.isEmpty())
		QSKIP("Set U8_DATA to an Ultima 8 folder.");
	QVERIFY(temp_.isValid());
	// The settings too: neither the user's nor an earlier run's.
	Recovery::setFolder(temp_.filePath("recovery"));
	QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, temp_.filePath("settings"));
	data_ = temp_.filePath("u8");
	for (const char *part : {"STATIC", "USECODE", "SAVEGAME"})
	{
		const QString from = find(source, part);
		QVERIFY2(!from.isEmpty(), part);
		QVERIFY(copyTree(from, QDir(data_).filePath(QFileInfo(from).fileName())));
	}
	// The recordings, without the music and the effects.
	if (const QString from = find(source, "SOUND"); !from.isEmpty())
	{
		QVERIFY(QDir(data_).mkdir("SOUND"));
		for (const QString &file : QDir(from).entryList(QDir::Files))
			if (!Voices::nameOf(file).isEmpty())
			{
				const QString to = QDir(data_).filePath("SOUND/" + file);
				QVERIFY(QFile::copy(QDir(from).filePath(file), to));
				QFile::setPermissions(to, QFile::permissions(to) | QFileDevice::WriteOwner);
			}
	}
	const QString exe = find(source, "U8.EXE");
	if (!exe.isEmpty())
	{
		QVERIFY(QFile::copy(exe, QDir(data_).filePath("U8.EXE")));
		QFile::setPermissions(QDir(data_).filePath("U8.EXE"), QFile::permissions(QDir(data_).filePath("U8.EXE")) | QFileDevice::WriteOwner);
	}
}

// The panels' edges can be dragged, whatever is on the pages of the tabs in the middle.
void Tests::panelSizes()
{
	MainWindow window;
	window.resize(1600, 900);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	QTest::qWait(100);
	QCOMPARE(window.width(), 1600);
	QWidget *middle = window.centralWidget();
	auto *tabs = window.tabs();
	QVERIFY(middle->isAncestorOf(tabs));
	for (int i = 0; i < tabs->count(); i++)
		qInfo("%s: at least %d wide", qPrintable(tabs->tabText(i)), tabs->widget(i)->minimumSizeHint().width());
	QVERIFY2(middle->minimumSizeHint().width() <= 480, qPrintable(QString::number(middle->minimumSizeHint().width())));
	QDockWidget *maps = window.findChild<QDockWidget *>("maps"), *item = window.findChild<QDockWidget *>("item");
	QDockWidget *shapes = window.findChild<QDockWidget *>("shapes"), *mini = window.findChild<QDockWidget *>("minimap");
	QVERIFY(maps && item && shapes && mini);
	// Drags the edge at p by d, as the mouse does.
	auto drag = [&](QPoint p, QPoint d) {
		QTest::mouseMove(&window, p);
		QTest::mousePress(&window, Qt::LeftButton, {}, p);
		for (int k = 1; k <= 4; k++)
		{
			const QPoint at = p + d * k / 4;
			QMouseEvent move(QEvent::MouseMove, at, window.mapToGlobal(at), Qt::NoButton, Qt::LeftButton, {});
			QApplication::sendEvent(&window, &move);
			QTest::qWait(10);	// the window moves the edge from a timer
		}
		QTest::mouseRelease(&window, Qt::LeftButton, {}, p + d);
		QTest::qWait(50);
	};
	const int gap = window.style()->pixelMetric(QStyle::PM_DockWidgetSeparatorExtent, nullptr, &window);
	const int y = window.height() / 2;
	int was = maps->width();
	drag(QPoint(maps->geometry().right() + 1 + gap / 2, maps->geometry().center().y()), QPoint(100, 0));
	QCOMPARE(maps->width(), was + 100);
	drag(QPoint(maps->geometry().right() + 1 + gap / 2, maps->geometry().center().y()), QPoint(-100, 0));
	QCOMPARE(maps->width(), was);
	// The edge of the right side, where Shapes is in front of Item.
	QVERIFY(!shapes->visibleRegion().isEmpty() && item->visibleRegion().isEmpty());
	was = shapes->width();
	drag(QPoint(shapes->x() - 1 - gap / 2, y), QPoint(-60, 0));
	QCOMPARE(shapes->width(), was + 60);
	item->raise();
	QTest::qWait(50);
	QCOMPARE(item->width(), was + 60);
	was = mini->height();
	drag(QPoint(mini->geometry().center().x(), mini->y() - 1 - gap / 2), QPoint(0, -80));
	QCOMPARE(mini->height(), was + 80);
}

// Every map written back as it was read gives the bytes it was read from.
void Tests::roundTrip()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	Flex fixed;
	QVERIFY(fixed.load(find(find(data_, "STATIC"), "FIXED.DAT"), &error));
	SaveFile save;
	QVERIFY(save.load(w.saveSource(), &error));
	Flex nonFixed;
	QVERIFY(nonFixed.setData(save.file("NONFIXED.DAT"), "NONFIXED.DAT", &error));
	for (int m = 1; m < 256; m++)
	{
		QCOMPARE(w.mapRecord(m, MapItem::Fixed), fixed.record(m));
		if (!w.map(m).fromCache)
			QCOMPARE(w.mapRecord(m, MapItem::NonFixed), nonFixed.record(m));
	}
	QVERIFY(!w.dirty());
}

// File > Apply a Translation, with the Portuguese table: the usecode keeps its code and gets
// every string, the fonts get their letters, the voices go.
void Tests::translation()
{
	QString error;
	QFile f(QDir(data_).filePath(find(find(data_, "USECODE"), "EUSECODE.FLX")));
	QVERIFY(f.open(QIODevice::ReadOnly));
	const QByteArray usecode = f.readAll();
	QCOMPARE(Language::rebuildUsecode(usecode, {}, &error), usecode);
	QCOMPARE(Language::rebuildUsecode(usecode, Language::usecodeStrings(usecode, &error), &error), usecode);

	// A voice file at least, and the music, to see which stay.
	QDir(data_).mkpath("SOUND");
	for (const char *name : {"SOUND/E80.FLX", "SOUND/MUSIC.FLX"})
	{
		QFile s(QDir(data_).filePath(name));
		if (s.exists())
			continue;
		QVERIFY(s.open(QIODevice::WriteOnly));
		s.write("x");
	}
	int voices = 0;
	for (const QString &name : QDir(data_ + "/SOUND").entryList({"*.FLX"}, QDir::Files))
		voices += Voices::nameOf("SOUND/" + name).startsWith('E');

	Language::Options o;
	o.englishDir = data_;
	o.tablePath = QStringLiteral(U8EDIT_LANG_DIR "/pt_BR.json");
	o.outputDir = temp_.filePath("PORTUGUESE");
	Language::Result r;
	QVERIFY2(Language::build(o, &r, &error), qPrintable(error));
	QVERIFY(r.translated > 10000);
	QCOMPARE(r.untranslated, 0);
	QVERIFY(r.largestClass < 0xffff);
	QVERIFY2(r.warnings.isEmpty(), qPrintable(r.warnings.join('\n')));

	QFile pt(find(find(o.outputDir, "USECODE"), "EUSECODE.FLX"));
	QVERIFY(pt.open(QIODevice::ReadOnly));
	const QByteArray translated = pt.readAll();
	const auto before = Language::usecodeStrings(usecode, &error);
	const auto after = Language::usecodeStrings(translated, &error);
	QCOMPARE(after.size(), before.size());
	for (auto it = before.begin(); it != before.end(); ++it)
		QCOMPARE(after.value(it.key()).size(), it->size());
	qInfo("EUSECODE.FLX %s, U8FONTS.FLX %s",
		QCryptographicHash::hash(translated, QCryptographicHash::Md5).toHex().constData(),
		[&] {
			QFile fonts(find(find(o.outputDir, "STATIC"), "U8FONTS.FLX"));
			fonts.open(QIODevice::ReadOnly);
			return QCryptographicHash::hash(fonts.readAll(), QCryptographicHash::Md5).toHex();
		}().constData());
	QVERIFY(!QFile::exists(QDir(o.outputDir).filePath("GAMEDAT/NONFIXED.DAT")));
	QCOMPARE(r.voicesRemoved, voices);
	QVERIFY(!QFile::exists(QDir(o.outputDir).filePath("SOUND/E80.FLX")));
	QVERIFY(QFile::exists(QDir(o.outputDir).filePath("SOUND/MUSIC.FLX")));

	// The dialog finds the table that comes with the editor and suggests a folder beside the
	// English one.
	TranslateDialog dialog(data_);
	QVERIFY(!TranslateDialog::bundledTables().isEmpty());
	const QList<QLineEdit *> edits = dialog.findChildren<QLineEdit *>();
	QCOMPARE(edits.size(), 3);
	QVERIFY(edits[0]->text().endsWith("pt_BR.json"));
	QCOMPARE(QDir::fromNativeSeparators(edits[2]->text()), QDir(data_ + "/..").absoluteFilePath("PORTUGUESE"));
}

void Tests::editInWindow()
{
	MainWindow window;
	window.resize(1200, 800);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	QVERIFY(window.openMap(3));
	const World &w = *window.world();
	MapView *view = window.mapView();

	// Select Devon by clicking him, then drag him.
	const int devon = npcItem(w, 3, 2);
	QVERIFY(devon >= 0);
	window.goToItem(3, devon, false);
	view->select(-1);
	QApplication::processEvents();
	const QPoint at = whereIs(view, devon);
	QVERIFY(at.x() >= 0);
	QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, at);
	QCOMPARE(view->selected(), devon);
	const MapItem before = w.map(3).items[devon];
	QTest::mousePress(view, Qt::LeftButton, Qt::NoModifier, at);
	mouseMove(view, at + QPoint(20, 10));
	mouseMove(view, at + QPoint(40, 20));
	QTest::mouseRelease(view, Qt::LeftButton, Qt::NoModifier, at + QPoint(40, 20));
	const MapItem moved = w.map(3).items[devon];
	QVERIFY(moved.x != before.x || moved.y != before.y);
	QCOMPARE(moved.z, before.z);
	QVERIFY(w.dirty());
	window.editor()->undo()->undo();
	QCOMPARE(w.map(3).items[devon].x, before.x);
	QCOMPARE(w.map(3).items[devon].y, before.y);

	// Place a barrel where Devon stands, then delete it with the key and bring it back.
	const size_t count = w.map(3).items.size();
	view->startPlacing(115, 0);
	QTest::mouseMove(view, at);
	QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, at);
	QVERIFY(w.map(3).items.size() > count);
	int barrel = -1;
	for (size_t i = count; i < w.map(3).items.size(); i++)
		if (w.map(3).items[i].shape == 115 && w.map(3).items[i].source == MapItem::NonFixed)
			barrel = int(i);
	QVERIFY(barrel >= 0);
	QTest::keyClick(view, Qt::Key_Escape);
	QVERIFY(!view->placing());
	view->select(barrel);
	QTest::keyClick(view, Qt::Key_Delete);
	QVERIFY(w.map(3).items[barrel].deleted);
	window.editor()->undo()->undo();
	QVERIFY(!w.map(3).items[barrel].deleted);
	const MapItem placed = w.map(3).items[barrel];

	// The mace's base damage, typed into the table.
	if (w.exeTables().loaded())
	{
		auto *weapons = window.gameData()->findChild<QTableWidget *>("weapons");
		QVERIFY(weapons);
		weapons->item(0, 2)->setText("50");
		QCOMPARE(w.exeTables().weapons[0].baseDamage, 50);
	}

	QVERIFY(window.save());
	QVERIFY(!w.dirty());
	World again;
	QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
	bool found = false;
	for (const MapItem &it : again.map(3).items)
		found |= !it.deleted && it.shape == 115 && it.x == placed.x && it.y == placed.y && it.z == placed.z;
	QVERIFY(found);
	const int devonAgain = npcItem(again, 3, 2);
	QCOMPARE(again.map(3).items[devonAgain].x, before.x);
	if (again.exeTables().loaded())
		QCOMPARE(again.exeTables().weapons[0].baseDamage, 50);
	QVERIFY(QFile::exists(QDir(data_).filePath("SAVEGAME/U8SAVE.000.orig")));
}

// Names come from the class's look event, run in the editor's usecode machine: a key's by its
// quality, Devon's by what the flags say the Avatar knows of him.
void Tests::itemNames()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	ItemNames names(w, false);
	MapItem key;
	key.shape = 82;	// KEY
	key.quality = 59;
	QCOMPARE(names.look(0, key, &error), QStringLiteral("Key of the Conventicler"));
	key.quality = 0;
	QCOMPARE(names.look(0, key, &error), QStringLiteral("key blank"));

	int map = -1, devon = -1;
	for (int m : w.mapNumbers())
		if ((devon = npcItem(w, m, 2)) >= 0)
		{
			map = m;
			break;
		}
	QVERIFY(devon >= 0);
	const MapItem &it = w.map(map).items[devon];
	QCOMPARE(w.classOf(it), NpcClassBase + 2);
	// The full name does not wait for the story.
	QCOMPARE(w.itemName(map, it, true), QStringLiteral("Devon"));
	QCOMPARE(w.itemName(map, it, false), QStringLiteral("man"));
	w.setFlag(253, 2, 1);
	QCOMPARE(w.itemName(map, it, false), QStringLiteral("fisherman"));
	w.setFlag(252, 1, 1);
	QCOMPARE(w.itemName(map, it, false), QStringLiteral("Devon"));

	// An item with no look event has no name.
	MapItem plain;
	plain.shape = 190;
	QVERIFY(names.look(0, plain, &error).isEmpty());
	QVERIFY(!error.isEmpty());
}

// A flag set in the editor is written to the saved game's FLAG.DAT and read back.
void Tests::flags()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	QCOMPARE(w.flag(252, 1), 0);
	QVERIFY(!w.usecode().flagUses().isEmpty());
	w.setFlag(252, 1, 1);
	w.setFlag(1000, 4, 0x1f);	// kept to its 4 bits
	QCOMPARE(w.flag(252, 1), 1);
	QCOMPARE(w.flag(1000, 4), 0xf);
	QVERIFY(w.dirty());
	QVERIFY(w.pendingFiles().join(' ').contains("U8SAVE", Qt::CaseInsensitive));
	QVERIFY2(w.save(&error), qPrintable(error));
	QVERIFY(w.flagsInSave());

	World again;
	QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
	QVERIFY(again.flagsInSave());
	QCOMPARE(again.flag(252, 1), 1);
	QCOMPARE(again.flag(1000, 4), 0xf);
	QCOMPARE(again.flag(253, 2), 0);
	QCOMPARE(again.flagBytes().size(), int(World::FlagFileSize));
	SaveFile save;
	QVERIFY(save.load(again.saveSource(), &error));
	QCOMPARE(save.file("FLAG.DAT").size(), int(World::FlagFileSize));
}

// Moving, flipping, copying and deleting several items are each one step to undo.
void Tests::groupEdits()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	Editor editor;
	editor.setWorld(&w);
	int heard = 0;
	connect(&editor, &Editor::mapChanged, this, [&heard] { heard++; });
	const int map = 3;
	QVector<int> items;
	const auto &list = w.map(map).items;
	for (size_t i = 0; i < list.size() && items.size() < 5; i++)
		if (list[i].onMap() && list[i].source == MapItem::NonFixed)
			items << int(i);
	QCOMPARE(items.size(), 5);
	QVector<MapItem> before;
	for (int i : items)
		before << list[i];

	QVERIFY(editor.moveItems(map, items, 16, -8, 1));
	QCOMPARE(editor.undo()->count(), 1);
	QCOMPARE(heard, 1);	// the views hear once
	for (int k = 0; k < items.size(); k++)
	{
		QCOMPARE(int(list[items[k]].x), std::clamp(before[k].x + 16, 0, 0x7fff));
		QCOMPARE(int(list[items[k]].y), std::clamp(before[k].y - 8, 0, 0x7fff));
	}
	QVERIFY(editor.editItems(map, items, [](MapItem &i) { i.flags ^= FlagFlipped; }, "flip"));
	QCOMPARE(list[items[0]].flipped(), !before[0].flipped());
	const QVector<int> copies = editor.duplicateItems(map, items, 32, 0);
	QCOMPARE(copies.size(), items.size());
	QVERIFY(editor.deleteItems(map, items));
	for (int i : items)
		QVERIFY(list[i].deleted);
	QCOMPARE(editor.undo()->count(), 4);
	for (int k = 0; k < 4; k++)
		editor.undo()->undo();
	for (int k = 0; k < items.size(); k++)
	{
		QVERIFY(!list[items[k]].deleted);
		QVERIFY(list[items[k]].sameRecord(before[k]));
	}
	for (int c : copies)
		QVERIFY(list[c].deleted);
}

// A key opens the doors whose quality's low byte is its quality (KEYRING's use routine), and
// the search finds both by key:N.
void Tests::doorsAndKeys()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	int keys = 0, matched = 0;
	for (int m : w.mapNumbers())
	{
		const auto &items = w.map(m).items;
		for (size_t i = 0; i < items.size(); i++)
		{
			const MapItem &k = items[i];
			if (k.deleted || !DoorInfo::isKey(k.shape) || !k.quality)
				continue;
			keys++;
			QVERIFY(SearchPanel::matches(w, m, int(i), QStringLiteral("key:%1").arg(k.quality)));
			bool found = false;
			for (int m2 : w.mapNumbers())
				for (size_t j = 0; j < w.map(m2).items.size() && !found; j++)
				{
					const MapItem &d = w.map(m2).items[j];
					if (!d.deleted && DoorInfo::isDoor(d.shape) && DoorInfo::keyOf(d) == k.quality)
					{
						found = true;
						QVERIFY(SearchPanel::matches(w, m2, int(j), QStringLiteral("key:%1 is:door").arg(k.quality)));
					}
				}
			matched += found;
		}
	}
	QVERIFY(keys > 0);
	QVERIFY2(matched * 2 > keys, qPrintable(QStringLiteral("%1 of %2 keys open a door").arg(matched).arg(keys)));

	// Words match names, a number alone is a shape, and a bad term says why.
	const auto &items = w.map(3).items;
	int devon = npcItem(w, 3, 2);
	if (devon >= 0)
		QVERIFY(SearchPanel::matches(w, 3, devon, QStringLiteral("devon")));
	for (size_t i = 0; i < items.size(); i++)
		if (items[i].onMap())
		{
			QVERIFY(SearchPanel::matches(w, 3, int(i), QString::number(items[i].shape)));
			break;
		}
	QVERIFY(!SearchPanel::matches(w, 3, 0, QStringLiteral("shape:x"), &error));
	QVERIFY(!error.isEmpty());
}

// The right-click list has what is drawn at the point first, then what is near it; X-ray
// passes over what it fades.
void Tests::picking()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	MapRender r;
	r.build(w, 3);
	LayerOptions o;
	int tested = 0;
	for (const MapRender::Entry &e : r.entries())
	{
		if (e.rect.width() < 8 || e.rect.height() < 8 || !r.shows(e, o))
			continue;
		const QPoint pt(e.sx, e.sy - 2);
		const int top = r.pick(pt, o);
		if (top < 0)
			continue;
		const std::vector<int> all = r.pickAll(pt, 6, o);
		QVERIFY(!all.empty());
		QCOMPARE(all.front(), top);
		QVERIFY(std::find(all.begin(), all.end(), top) != all.end());
		// Fading everything at the point makes the pick pass over it.
		XRay x;
		x.on = true;
		x.center = pt;
		x.radius = 4;
		x.height = 0;
		std::fill(std::begin(x.opacity), std::end(x.opacity), 0);
		QCOMPARE(r.pick(pt, o, &x), -1);
		if (++tested == 20)
			break;
	}
	QVERIFY(tested > 0);
}

// The manual is built in, its sections are where Help leads, and every passage marked as
// inferred (brown) says so in a tooltip.
void Tests::manual()
{
	ManualView view;
	QTextDocument *doc = view.browser()->document();
	QVERIFY(doc->toPlainText().size() > 2000);
	const QString html = ManualView::html();
	for (const char *anchor : {"contents", "keys", "fields"})
		QVERIFY2(html.contains(QStringLiteral("name=\"%1\"").arg(QLatin1String(anchor))), anchor);
	const QColor brown(QStringLiteral("#b0702c"));
	int inferred = 0;
	for (QTextBlock b = doc->begin(); b.isValid(); b = b.next())
		for (auto it = b.begin(); !it.atEnd(); ++it)
		{
			const QTextCharFormat f = it.fragment().charFormat();
			if (f.foreground().color() == brown)
			{
				inferred++;
				QVERIFY2(!f.toolTip().isEmpty(), qPrintable(it.fragment().text()));
			}
		}
	QVERIFY(inferred > 0);
	// Links inside the manual lead to anchors that are there.
	static const QRegularExpression link(QStringLiteral("href=\"#([^\"]+)\""));
	for (auto m = link.globalMatch(html); m.hasNext();)
	{
		const QString target = m.next().captured(1);
		QVERIFY2(html.contains(QStringLiteral("name=\"%1\"").arg(target)), qPrintable(target));
	}
	// Enter in the Find box goes to what was typed and stays there (it pressed Contents too).
	view.show();
	QVERIFY(QTest::qWaitForWindowExposed(&view));
	auto *find = view.findChild<QLineEdit *>();
	QVERIFY(find);
	find->setFocus();
	QTest::keyClicks(find, QStringLiteral("stalactites"));
	QTest::keyClick(find, Qt::Key_Return);
	QCOMPARE(view.browser()->textCursor().selectedText(), QStringLiteral("stalactites"));
	const int found = view.browser()->verticalScrollBar()->value();
	view.showSection(QStringLiteral("contents"));
	QVERIFY(found > view.browser()->verticalScrollBar()->value() + 1000);
}

// Every class prints as assembly text and assembles back to exactly its own bytes, and the whole
// file made from those records is the original file, byte for byte.
void Tests::usecodeAssembly()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const Usecode &u = w.usecode();
	QHash<int, QByteArray> records;
	int bad = 0;
	qint64 textBytes = 0;
	for (int k = 0; k < u.classCount(); k++)
	{
		if (!u.hasClass(k))
			continue;
		const QByteArray record = u.record(k);
		const QString text = Ucasm::print(record, k, &u, &error);
		if (text.isEmpty())
		{
			qWarning("class %d does not print: %s", k, qPrintable(error));
			bad++;
			continue;
		}
		textBytes += text.size();
		int id = -1;
		const QByteArray back = Ucasm::assemble(text, &id, &error);
		if (back != record || id != k)
		{
			qWarning("class %d does not assemble back to its bytes (%s)", k, qPrintable(error));
			if (!back.isEmpty())
				for (int i = 12; i < qMin(back.size(), record.size()); i++)
					if (back[i] != record[i])
					{
						qWarning("  first difference at record byte %d (code offset %x): %02x, was %02x; sizes %d, was %d",
							i, i - 12, uint8_t(back[i]), uint8_t(record[i]), int(back.size()), int(record.size()));
						break;
					}
			bad++;
		}
		records.insert(k, back);
	}
	QCOMPARE(bad, 0);
	QVERIFY(records.size() > 500);
	qInfo("%d classes, %lld characters of assembly", int(records.size()), textBytes);
	const QByteArray file = Language::replaceUsecodeClasses(u.file(), records, &error);
	QVERIFY2(!file.isEmpty(), qPrintable(error));
	QVERIFY(file == u.file());

	// A change moves what points into the class: a label's users follow it.
	const int key = DoorInfo::KeyShape;
	QString text = Ucasm::print(u.record(key), key, &u, &error);
	const QString pad = QStringLiteral("    push_imm 0\n    pop_result\n");
	text.replace(QStringLiteral("code\n"), QStringLiteral("code\n") + pad);
	int id;
	const QByteArray longer = Ucasm::assemble(text, &id, &error);
	QVERIFY2(!longer.isEmpty(), qPrintable(error));
	QCOMPARE(longer.size(), u.record(key).size() + 4);
	QCOMPARE(int(uint8_t(longer[4])) | int(uint8_t(longer[5])) << 8, int(longer.size()));
	// Its event table points further on, and printing it again assembles to the same bytes.
	int moved = 0;
	for (int e = 0; e < 32; e++)
		if (u.eventOffset(key, e))
		{
			const int off = int(uint8_t(longer[12 + e * 4])) | int(uint8_t(longer[12 + e * 4 + 1])) << 8;
			QVERIFY(off >= u.eventOffset(key, e));
			moved++;
		}
	QVERIFY(moved > 0);
	QCOMPARE(Ucasm::assemble(Ucasm::print(longer, key, &u, &error), &id, &error), longer);
}

// The decompiler lifts most routines of the game to C-like text and leaves the rest as assembly;
// the lifted text of a few known routines is what the code does.
void Tests::usecodeDecompile()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const Usecode &u = w.usecode();
	int lifted = 0, total = 0, unparsed = 0, reprinted = 0;
	QHash<QString, int> why;
	for (int k = 0; k < u.classCount(); k++)
	{
		if (!u.hasClass(k))
			continue;
		QVector<Ucdecomp::Routine> routines;
		QVERIFY2(Ucdecomp::decompile(u.record(k), k, &routines, &error), qPrintable(error));
		for (const auto &r : routines)
		{
			total++;
			if (r.lifted)
			{
				lifted++;
				// The text parses, and prints again as the same text.
				Ucast::Block block;
				QString perr;
				if (!Ucparse::parseBlock(r.text, &block, &perr))
				{
					if (unparsed++ < 5)
						qWarning("class %d routine %04x does not parse: %s", k, r.start, qPrintable(perr));
				}
				else
				{
					QStringList lines;
					Ucast::render(block, 1, &lines);
					if (lines.join(QChar('\n')) != r.text && reprinted++ < 5)
						qWarning("class %d routine %04x prints differently after parsing", k, r.start);
				}
			}
			else
				why[r.why.section(QChar(' '), 0, 1)]++;
		}
	}
	QStringList reasons;
	for (auto it = why.cbegin(); it != why.cend(); ++it)
		reasons << QStringLiteral("%1 %2").arg(it.value()).arg(it.key());
	qInfo("%d of %d routines lifted; not lifted: %s", lifted, total, qPrintable(reasons.join(QStringLiteral(", "))));
	QVERIFY(total > 1500);
	QVERIFY2(lifted == total, qPrintable(reasons.join(QStringLiteral(", "))));
	QCOMPARE(unparsed, 0);
	QCOMPARE(reprinted, 0);

	// U8_DECOMP_OUT=<folder> writes every class's text there, to read.
	const QString outDir = qEnvironmentVariable("U8_DECOMP_OUT");
	if (!outDir.isEmpty())
	{
		QDir().mkpath(outDir);
		for (int k = 0; k < u.classCount(); k++)
			if (u.hasClass(k))
			{
				QFile f(QDir(outDir).filePath(QStringLiteral("%1_%2.uc").arg(k, 4, 10, QLatin1Char('0')).arg(u.className(k))));
				if (f.open(QIODevice::WriteOnly))
					f.write(Ucdecomp::classText(u.record(k), k, &u, &error).toUtf8());
			}
	}
	const QString egg = Ucdecomp::classText(u.record(1181), 1181, &u, &error);
	QVERIFY(egg.contains(QStringLiteral("if (Egg::getEggId(arg_6) == 1) {\n        return;\n    }")));
	QVERIFY(egg.contains(QStringLiteral("await spawn 1409::1c19(0, 60);")));
	QVERIFY(egg.contains(QStringLiteral("await Item::hurl(&local_2, 0, 0, 0, 4);")));
	const QString stalag = Ucdecomp::classText(u.record(330), 330, &u, &error);
	QVERIFY(stalag.contains(QStringLiteral("await Item::bark(arg_6, (ptr)\"stalactite \");")));
	QVERIFY(stalag.contains(QStringLiteral("while (local_2 <= 10) {")));
	const QString keyring = Ucdecomp::classText(u.record(DoorInfo::KeyringShape), DoorInfo::KeyringShape, &u, &error);
	QVERIFY(keyring.contains(QStringLiteral("foreach (local_2 in search_container(")));
	// An else that returns, inside an if with no else: the then part goes on to what follows.
	const QString avatar = Ucdecomp::classText(u.record(1025), 1025, &u, &error);
	QVERIFY(avatar.contains(QStringLiteral("                flag[40] = 0;\n                return;\n            }\n        }\n        if (flag[41]) {")));
	// A chain of processes, each waiting for the one before, starts each one once.
	const QString chain = Ucdecomp::classText(u.record(1037), 1037, &u, &error);
	QVERIFY(chain.contains(QStringLiteral("implies(spawn 1404::091c(arg_6, Item::getDirToItem(arg_6, 7), 0, 20), spawn 1404::15e7(arg_6, 47, local_4), spawn 1404::091c(")));
	// A process started inside a routine, a wait in the middle of a test, a jump two loops out, a list changed.
	QVERIFY(avatar.contains(QRegularExpression(QStringLiteral("after \\(spawn 1404::15e7\\(&local_23, 14, Npc::getDir\\(&local_23\\)\\)\\) \\{\n +set_process_info\\(1, 0\\);\n +suspend\\(\\);\n +Npc::setDead\\(&local_23\\);\n +\\}"))));
	QVERIFY(Ucdecomp::classText(u.record(1417), 1417, &u, &error).contains(QStringLiteral("(int)(await spawn 1404::08b9(&local_4)) == 0")));
	QVERIFY(Ucdecomp::classText(u.record(1430), 1430, &u, &error).contains(QStringLiteral("continue 2;")));
	QVERIFY(Ucdecomp::classText(u.record(672), 672, &u, &error).contains(QStringLiteral("element(local_16, local_18) = element(local_16, local_22);")));
}

// The tree gives the code back: every lifted routine is generated again and compared with the
// shipped bytes, all of them, twice: by Ucgen from what the decompiler recorded in the tree, and
// by Uccomp from the text alone (printed, parsed back, compiled by rules).
// To look at differences: U8_GEN_ROUTINE=class:start lists both codes (Ucgen);
// U8_RULES_SHOW="<key as listed>" shows where routines of that kind differ (U8_RULES_MAX more of
// them, U8_RULES_BEFORE more lines before, U8_RULES_BRIEF one line each);
// U8_RULES_ROUTINE=class:start shows one routine and its text (Uccomp).
void Tests::usecodeGenerate()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const Usecode &u = w.usecode();
	int total = 0, same = 0, shown = 0, byRules = 0, rulesShown = 0;
	const Uccomp::Signatures sigs = Uccomp::signatures(u);
	QHash<QString, int> why, rulesWhy;
	for (int k = 0; k < u.classCount(); k++)
	{
		if (!u.hasClass(k))
			continue;
		const QByteArray record = u.record(k);
		const QByteArray code = record.mid(12);
		QVector<Ucasm::Insn> insns;
		QVERIFY(Ucasm::decodeInsns(code, &insns, &error));
		QVector<Ucdecomp::Routine> routines;
		QVERIFY(Ucdecomp::decompile(record, k, &routines, &error));
		for (const auto &r : routines)
		{
			if (!r.lifted)
				continue;
			total++;
			QString gerr;
			const QByteArray gen = Ucgen::generate(r.tree, r.hasFrame, r.frame, &gerr, k, r.start);
			const QByteArray orig = code.mid(r.start, r.end - r.start);
			{
				// The same, by rules alone: the text parsed back, nothing the decompiler recorded.
				Ucast::Block parsed;
				QString cerr;
				QByteArray made;
				if (Ucparse::parseBlock(r.text, &parsed, &cerr))
					made = Uccomp::compile(parsed, &sigs, &cerr, nullptr, k, r.start);
				if (made == orig)
					byRules++;
				else
				{
					QVector<Ucasm::Insn> sv, mv;
					QByteArray ps(0x80, char(0)), pm(0x80, char(0));
					ps.append(orig);
					pm.append(made);
					Ucasm::decodeInsns(ps, &sv, nullptr);
					Ucasm::decodeInsns(pm, &mv, nullptr);
					auto text = [](const QVector<Ucasm::Insn> &v, int at) {
						if (at >= v.size())
							return QStringLiteral("(end)");
						QStringList a;
						for (int64_t x : v[at].args)
							a << QString::number(x);
						return v[at].name + (a.isEmpty() ? QString() : QStringLiteral(" ") + a.join(QChar(',')));
					};
					// The first instruction that differs, other than by a jump's distance (which only
					// moves because something after it differs).
					auto jumps = [](const Ucasm::Insn &i) { return i.op == 0x51 || i.op == 0x52 || i.op == 0x75 || i.op == 0x76; };
					int d = 0;
					while (d < sv.size() && d < mv.size()
						&& (text(sv, d) == text(mv, d) || (jumps(sv[d]) && sv[d].op == mv[d].op && (sv[d].op == 0x51 || sv[d].op == 0x52 || sv[d].args[0] == mv[d].args[0]))))
						d++;
					if (d == sv.size() && d == mv.size())
						d = 0;	// only the jumps differ: show the first
					while (d < sv.size() && d < mv.size() && text(sv, d) == text(mv, d) && d > 0)
						d++;
					QString rkey = made.isEmpty() ? QStringLiteral("cannot: ") + cerr.left(50)
						: QStringLiteral("%1 / %2").arg(text(sv, d).section(QChar(' '), 0, 0), text(mv, d).section(QChar(' '), 0, 0));
					if (!made.isEmpty() && d < sv.size() && d < mv.size() && sv[d].name == mv[d].name)
						rkey += QStringLiteral(" (operands)");
					rulesWhy[rkey]++;
					if (!made.isEmpty())
						qInfo("%d::%04x is made otherwise", k, r.start);
					const QString here = QStringLiteral("%1:%2").arg(k).arg(r.start, 4, 16, QLatin1Char('0'));
					if ((qEnvironmentVariable("U8_RULES_SHOW") == rkey && rulesShown++ < qEnvironmentVariableIntValue("U8_RULES_MAX") + 6) || qEnvironmentVariable("U8_RULES_ROUTINE") == here)
					{
						QStringList ctx;
						const int before = qEnvironmentVariableIntValue("U8_RULES_BEFORE") + 4;
						for (int j = qMax(0, d - before); j <= d + 3; j++)
							ctx << QStringLiteral("%1 | %2").arg(text(sv, j), -28).arg(text(mv, j));
						if (qEnvironmentVariableIsSet("U8_RULES_BRIEF"))
							qInfo("brief: %s ; %s ; [%s | %s] ; %s ; %s", qPrintable(d > 1 ? text(sv, d - 2) : QString()),
								qPrintable(d > 0 ? text(sv, d - 1) : QString()), qPrintable(text(sv, d)), qPrintable(text(mv, d)),
								qPrintable(text(sv, d + 1)), qPrintable(text(sv, d + 2)));
						else
							qInfo("rules: %s differs at instruction %d:\n    %s", qPrintable(here), d, qPrintable(ctx.join(QStringLiteral("\n    "))));
						if (qEnvironmentVariable("U8_RULES_ROUTINE") == here)
							qInfo("%s", qPrintable(r.text));
					}
				}
			}
			if (gen == orig)
			{
				same++;
				continue;
			}
			if (qEnvironmentVariable("U8_GEN_ROUTINE") == QStringLiteral("%1:%2").arg(k).arg(r.start, 4, 16, QLatin1Char('0')))
			{
				auto dump = [&](const char *title, const QByteArray &bytes) {
					QVector<Ucasm::Insn> v;
					QByteArray padded(0x80, char(0));
					padded.append(bytes);
					Ucasm::decodeInsns(padded, &v, nullptr);
					for (const auto &i : v)
					{
						QStringList a;
						for (int64_t x : i.args)
							a << QString::number(x);
						qInfo("%s %04x %s %s", title, i.at - 0x80, qPrintable(i.name), qPrintable(a.join(QChar(','))));
					}
				};
				dump("S", orig);
				dump("M", gen);
			}
			QString key;
			if (gen.isEmpty())
				key = QStringLiteral("cannot: ") + gerr.left(40);
			else
			{
				int d = 0;
				while (d < gen.size() && d < orig.size() && gen[d] == orig[d])
					d++;
				QString mn = QStringLiteral("(end)");
				for (const auto &i : insns)
					if (i.at <= r.start + d && r.start + d < i.at + i.size)
					{
						mn = i.name;
						break;
					}
				key = (gen.size() == orig.size() ? QStringLiteral("same size, ") : QStringLiteral("size differs, ")) + mn;
				if (shown++ < 12 || qEnvironmentVariable("U8_GEN_SHOW") == key)
				{
					qInfo("class %d routine %04x differs at +%x (%s): generated %d bytes, shipped %d", k, r.start, d, qPrintable(mn),
						int(gen.size()), int(orig.size()));
					auto list = [&](const QByteArray &bytes, int at) {
						QVector<Ucasm::Insn> v;
						QByteArray padded(0x80, char(0));
						padded.append(bytes);
						QStringList out;
						if (Ucasm::decodeInsns(padded, &v, nullptr))
							for (const auto &i : v)
								if (i.at >= 0x80 + at - 14 && i.at <= 0x80 + at + 14)
								{
									QStringList a;
									for (int64_t x : i.args)
										a << QString::number(x);
									out << QStringLiteral("%1 %2").arg(i.name, a.join(QChar(',')) + (i.text.isEmpty() ? QString() : QStringLiteral(" '%1'").arg(QString::fromLatin1(i.text.left(12)))));
								}
						return out.join(QStringLiteral(" | "));
					};
					qInfo("   shipped: %s", qPrintable(list(orig, d)));
					qInfo("   made:    %s", qPrintable(list(gen, d)));
				}
			}
			why[key]++;
		}
	}
	QList<QPair<int, QString>> sorted;
	for (auto it = why.cbegin(); it != why.cend(); ++it)
		sorted.append({it.value(), it.key()});
	std::sort(sorted.begin(), sorted.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
	QStringList lines;
	for (int i = 0; i < qMin(int(sorted.size()), 25); i++)
		lines << QStringLiteral("%1 %2").arg(sorted[i].first).arg(sorted[i].second);
	qInfo("%d of %d lifted routines generate to the shipped bytes; first differences: %s", same, total,
		qPrintable(lines.join(QStringLiteral("; "))));
	QVERIFY(total > 1500);
	QCOMPARE(same, total);

	// By rules alone (Uccomp from the text): how many, and where the rest first differ.
	QList<QPair<int, QString>> rsorted;
	for (auto it = rulesWhy.cbegin(); it != rulesWhy.cend(); ++it)
		rsorted.append({it.value(), it.key()});
	std::sort(rsorted.begin(), rsorted.end(), [](const auto &a, const auto &b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
	QStringList rlines;
	for (int i = 0; i < qMin(int(rsorted.size()), 30); i++)
		rlines << QStringLiteral("%1 %2").arg(rsorted[i].first).arg(rsorted[i].second);
	qInfo("by rules from the text: %d of %d routines compile to the shipped bytes; first differences:\n    %s", byRules, total,
		qPrintable(rlines.join(QStringLiteral("\n    "))));
	// One is not: the game's own 672::00eb leaves a value on the stack at every turn of a loop, and the compiler takes it off.
	QCOMPARE(byRules, total - 1);
	QCOMPARE(rulesWhy.keys(), QStringList{"push_local / add_sp"});
}

// Every class's text put back as it was printed, and with only its spacing and comments changed,
// gives the file it came from.
void Tests::usecodeUnchanged()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const Usecode &u = w.usecode();
	Uclink::Result r;
	QVector<Uclink::Problem> problems;
	for (int k = 0; k < u.classCount(); k++)
	{
		if (!u.hasClass(k))
			continue;
		QString text = Ucdecomp::classText(u.record(k), k, &u, &error);
		if (k % 2)
			text.replace(QStringLiteral(";\n"), QStringLiteral(";  // a note\n\n"));
		const bool ok = Uclink::apply(u, k, text, &r, &problems);
		QVERIFY2(ok, qPrintable(QStringLiteral("class %1 line %2: %3").arg(k).arg(problems.value(0).line).arg(problems.value(0).text)));
		QVERIFY(r.changed.isEmpty() && r.added.isEmpty());
		QVERIFY(r.file == u.file());
	}
}

// Strings made longer in the text give the same file, byte for byte, as Language::rebuildUsecode,
// which moves code its own way: in classes that others call, and in one of over 50K.
void Tests::usecodeStrings()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const Usecode &u = w.usecode();
	const auto all = Language::usecodeStrings(u.file(), &error);
	int tried = 0;
	bool moved = false;
	for (int k : {int(DoorInfo::KeyShape), 1026, 1049, 1404, 1409, 1427, 1429})
	{
		if (!u.hasClass(k))
			continue;
		const QString text = Ucdecomp::classText(u.record(k), k, &u, &error);
		// The first string a lifted routine has that is there once: assembly cannot be changed.
		const auto strings = all.value(k);
		for (int n = 0; n < strings.size(); n++)
		{
			const QString quoted = Ucast::fmt(Ucast::str(strings[n]));
			if (strings[n].size() < 4 || strings.count(strings[n]) != 1 || text.count(quoted) != 1)
				continue;
			const QString before = text.left(text.indexOf(quoted));
			if (before.lastIndexOf(QStringLiteral("\nasm routine ")) > before.lastIndexOf(QStringLiteral("\nroutine ")))
				continue;
			QString edited = text;
			QByteArray longer = strings[n] + " and \"more\" \\ of it";
			edited.replace(quoted, QStringLiteral("\"%1 and \\\"more\\\" \\\\ of it\"").arg(quoted.mid(1, quoted.size() - 2)));
			Uclink::Result r;
			QVector<Uclink::Problem> problems;
			QVERIFY2(Uclink::apply(u, k, edited, &r, &problems), qPrintable(QStringLiteral("class %1 line %2: %3").arg(k)
				.arg(problems.value(0).line).arg(problems.value(0).text)));
			QCOMPARE(r.changed.size(), 1);
			QCOMPARE(r.sizeAfter - r.sizeBefore, int(longer.size() - strings[n].size()));
			moved |= r.references > 0;
			auto given = strings;
			given[n] = longer;
			const QByteArray other = Language::rebuildUsecode(u.file(), {{k, given}}, &error);
			QVERIFY2(!other.isEmpty(), qPrintable(error));
			QVERIFY2(r.file == other, qPrintable(QStringLiteral("class %1: the two files differ").arg(k)));
			tried++;
			break;
		}
	}
	QVERIFY(tried >= 4);
	QVERIFY(moved);
}

// A statement that does nothing put in every routine: all the code moves, in every class, and
// everything still means the same. U8_PADDED_OUT=<file> writes the usecode, to play the game with.
void Tests::usecodePadded()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const Usecode &u = w.usecode();
	const Uccomp::Signatures sigs = Uccomp::signatures(u);
	const QString pad = QStringLiteral("    if (pid == 0) {\n        return;\n    }\n");
	static const QRegularExpression decls(QStringLiteral("^(    (frame|own|byte|int|long|string|strings|list|bytes)\\b[^=(]*;\n)*"));
	QHash<int, QVector<Uclink::Piece>> pieces;
	int count = 0;
	for (int k = 0; k < u.classCount(); k++)
	{
		if (!u.hasClass(k))
			continue;
		QVector<Ucdecomp::Routine> routines;
		QVERIFY(Ucdecomp::decompile(u.record(k), k, &routines, &error));
		for (const Ucdecomp::Routine &r : routines)
		{
			if (!r.lifted)
				continue;
			QString text = r.text + QChar('\n');
			text.insert(decls.match(text).capturedLength(), pad);
			Ucast::Block tree;
			int line = 0;
			QVERIFY2(Ucparse::parseBlock(text, &tree, &error, &line), qPrintable(error));
			Uclink::Piece p;
			p.start = r.start;
			p.code = Uccomp::compile(tree, &sigs, &error, &line, k, r.start);
			QVERIFY2(!p.code.isEmpty(), qPrintable(QStringLiteral("%1::%2 line %3: %4").arg(k).arg(r.start, 4, 16, QChar('0')).arg(line).arg(error)));
			QVERIFY(p.code.size() > r.end - r.start);
			pieces[k].append(p);
			count++;
		}
	}
	int references = 0;
	const QByteArray file = Uclink::relink(u, pieces, &references, &error);
	QVERIFY2(!file.isEmpty(), qPrintable(error));
	qInfo("%d routines padded, %d calls and spawns moved, %d bytes more", count, references, int(file.size() - u.file().size()));
	if (qEnvironmentVariableIsSet("U8_PADDED_OUT"))
	{
		QFile f(qEnvironmentVariable("U8_PADDED_OUT"));
		QVERIFY(f.open(QIODevice::WriteOnly));
		f.write(file);
	}
	Usecode padded;
	QVERIFY2(padded.setData(file, &error), qPrintable(error));
	// Each routine is where the n-th one was, and says the same but for the padding and for
	// where calls go, which are the same routines by their order.
	auto order = [](const Usecode &of) {
		QHash<QString, QString> names;
		for (int k = 0; k < of.classCount(); k++)
		{
			QVector<Ucdecomp::Routine> rs;
			if (of.hasClass(k) && Ucdecomp::decompile(of.record(k), k, &rs, nullptr))
				for (int n = 0; n < rs.size(); n++)
					names.insert(Uccomp::routineKey(k, rs[n].start), QStringLiteral("%1::#%2").arg(k).arg(n));
		}
		return names;
	};
	const auto oldNames = order(u), newNames = order(padded);
	QCOMPARE(newNames.size(), oldNames.size());
	static const QRegularExpression call(QStringLiteral("\\b\\d+::[0-9a-f]{4}\\b"));
	auto plain = [](const QString &text, const QHash<QString, QString> &names) {
		QString out;
		int done = 0;
		auto it = call.globalMatch(text);
		while (it.hasNext())
		{
			const auto m = it.next();
			out += text.mid(done, m.capturedStart() - done) + names.value(m.captured(), m.captured());
			done = int(m.capturedEnd());
		}
		return out + text.mid(done);
	};
	for (int k = 0; k < u.classCount(); k++)
	{
		if (!u.hasClass(k))
			continue;
		QVector<Ucdecomp::Routine> a, b;
		QVERIFY(Ucdecomp::decompile(u.record(k), k, &a, &error));
		QVERIFY(Ucdecomp::decompile(padded.record(k), k, &b, &error));
		QCOMPARE(b.size(), a.size());
		for (int e = 0; e < Ucode::EventCount; e++)
			QCOMPARE(padded.eventOffset(k, e) != 0, u.eventOffset(k, e) != 0);
		for (int n = 0; n < a.size(); n++)
		{
			if (!a[n].lifted)
				continue;
			QVERIFY2(b[n].lifted, qPrintable(b[n].why));
			QString was = a[n].text + QChar('\n');
			was.insert(decls.match(was).capturedLength(), pad);
			const QString is = plain(b[n].text + QChar('\n'), newNames);
			QCOMPARE(is, plain(was, oldNames));
		}
	}
	// The look routines run and give every name they gave.
	QVector<QPair<int, int>> items;
	QStringList before;
	for (int m : {1, 3, 5, 39})
		for (int i = 0; i < int(w.map(m).items.size()); i++)
			if (w.map(m).items[i].source != MapItem::Glob)
			{
				items.append({m, i});
				before << w.itemName(m, w.map(m).items[i]);
			}
	QVERIFY(w.setUsecodeFile(file, &error));
	for (int i = 0; i < items.size(); i++)
		QCOMPARE(w.itemName(items[i].first, w.map(items[i].first).items[items[i].second]), before[i]);
	QVERIFY(before.size() - before.count(QString()) > 100);
}

// New code: a look routine that tells keys apart with a new local and tests, calling a new
// routine; a class given an event it did not have. Run by the editor's machine, undone, saved.
void Tests::usecodeEdited()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const QByteArray original = w.usecode().file();
	const int key = DoorInfo::KeyShape;
	QString text = Ucdecomp::classText(w.usecode().record(key), key, &w.usecode(), &error);
	// look's body made anew; the rest of the class as it is.
	const int head = text.indexOf(QStringLiteral("routine look {"));
	QVERIFY(head >= 0);
	const int from = text.indexOf(QChar('\n'), head) + 1, to = text.indexOf(QStringLiteral("\n}\n"), from) + 1;
	text.replace(from, to - from, QStringLiteral(
		"    frame 6;\n"
		"    long arg_6;\n"
		"    int local_2, local_4;\n"
		"    string local_6;\n"
		"    local_2 = Item::getQuality(arg_6);  // the key's number\n"
		"    local_4 = 0;\n"
		"    while (local_4 < 100) {\n"
		"        local_4 = local_4 + 7;\n"
		"        if (local_4 > local_2) {\n"
		"            break;\n"
		"        }\n"
		"    }\n"
		"    if (local_2 == 0) {\n"
		"        local_6 = \"blank\";\n"
		"    } else if (local_2 < 20) {\n"
		"        local_6 = \"low\";\n"
		"    } else {\n"
		"        local_6 = \"high\";\n"
		"    }\n"
		"    82::say(arg_6, local_6 + \" key\", local_4);\n"));
	text += QStringLiteral(
		"\nroutine say {\n"
		"    long arg_6;\n"
		"    string arg_10;\n"
		"    int arg_12;\n"
		"    if (arg_12 >= 7 && arg_12 <= 105) {\n"
		"        Item::bark(arg_6, (ptr)arg_10);\n"
		"    }\n"
		"}\n");
	Uclink::Result r;
	QVector<Uclink::Problem> problems;
	QVERIFY2(Uclink::apply(w.usecode(), key, text, &r, &problems), qPrintable(QStringLiteral("line %1: %2").arg(problems.value(0).line)
		.arg(problems.value(0).text)));
	QCOMPARE(r.changed, QStringList{"look"});
	QCOMPARE(r.added, QStringList{"say"});
	Editor editor;
	editor.setWorld(&w);
	QSignalSpy told(&editor, &Editor::usecodeChanged);
	QVERIFY(editor.editUsecode(key, r.file, "Edit KEY"));
	QCOMPARE(told.size(), 1);
	MapItem it;
	it.shape = uint16_t(key);
	auto nameOf = [&](int quality) { it.quality = uint16_t(quality); return w.itemName(3, it); };
	QString why;
	it.quality = 0;
	QVERIFY2(!ItemNames(w, true).look(3, it, &why).isEmpty(), qPrintable(why));
	QCOMPARE(nameOf(0), QStringLiteral("blank key"));
	QCOMPARE(nameOf(19), QStringLiteral("low key"));
	QCOMPARE(nameOf(20), QStringLiteral("high key"));
	QCOMPARE(nameOf(99), QStringLiteral("high key"));

	// A class without a look event gets one.
	int plain = -1;
	for (int k = 1; k < 1024 && plain < 0; k++)
		if (w.usecode().hasClass(k) && !w.usecode().eventOffset(k, Ucode::EventLook) && w.shapes().type(k).family != FamilyGlobEgg)
			plain = k;
	QVERIFY(plain > 0);
	text = Ucdecomp::classText(w.usecode().record(plain), plain, &w.usecode(), &error)
		+ QStringLiteral("\nroutine look {\n    long arg_6;\n    Item::bark(arg_6, (ptr)\"a new thing\");\n}\n");
	QVERIFY2(Uclink::apply(w.usecode(), plain, text, &r, &problems), qPrintable(problems.value(0).text));
	QVERIFY(editor.editUsecode(plain, r.file, "Edit another"));
	QVERIFY(w.usecode().eventOffset(plain, Ucode::EventLook) > 0);
	it.shape = uint16_t(plain);
	QCOMPARE(nameOf(0), QStringLiteral("a new thing"));

	QVERIFY(w.dirty());
	QVERIFY(w.pendingFiles().contains("USECODE/EUSECODE.FLX"));
	const QByteArray edited = w.usecode().file();
	editor.undo()->undo();
	editor.undo()->undo();
	QVERIFY(w.usecode().file() == original);
	QVERIFY(!w.dirty());
	editor.undo()->redo();
	editor.undo()->redo();
	QVERIFY2(w.save(&error), qPrintable(error));
	QVERIFY(!w.dirty());
	World again;
	QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
	QVERIFY(again.usecode().file() == edited);
	it.quality = 0;
	it.shape = uint16_t(key);
	QCOMPARE(again.itemName(3, it), QStringLiteral("blank key"));
	QFile kept(find(find(data_, "USECODE"), "EUSECODE.FLX.orig"));
	QVERIFY(kept.open(QIODevice::ReadOnly));
	QVERIFY(kept.readAll() == original);
}

// What is wrong is refused, on its line, and nothing is made.
void Tests::usecodeMistakes()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const int key = DoorInfo::KeyShape;
	const QString text = Ucdecomp::classText(w.usecode().record(key), key, &w.usecode(), &error);
	// A new routine's own comment that looks like an offset is a comment.
	{
		Uclink::Result r;
		QVector<Uclink::Problem> problems;
		const QString with = text + "routine darken {    // fade to black\n}\n";
		QVERIFY2(Uclink::apply(w.usecode(), key, with, &r, &problems), problems.isEmpty() ? "" : qPrintable(problems[0].text));
	}
	// The rarer statements in a new routine, and again after it was made: the same text.
	{
		Uclink::Result r;
		QVector<Uclink::Problem> problems;
		const QString body = "    frame 6;\n    long arg_6;\n    int arg_10, local_4;\n    list<2> local_2;\n    set_process_info(1, *arg_6);\n"
			"    local_2 = list(1, 2);\n    element(local_2, 0) = arg_10;\n    while (local_4 < 3) {\n        while (local_4 < 2) {\n"
			"            local_4 = local_4 + 1;\n            if (local_4 == 1) {\n                continue 2;\n            }\n            break 2;\n"
			"        }\n    }\n    after (spawn 1409::1c19(0, 9), spawn 1409::1c19(0, 5)) {\n        set_process_info(1, 0);\n        suspend();\n"
			"        if (arg_10) {\n            return;\n        }\n        playSFX(arg_10);\n    }\n"
			"    if (Item::getX(arg_6) == 1 || (int)(await Item::use(arg_6)) == 2) {\n        playSFX(2);\n    }";
		QVERIFY2(Uclink::apply(w.usecode(), key, text + "routine test {\n" + body + "\n}\n", &r, &problems), qPrintable(problems.value(0).text));
		Usecode with;
		QVERIFY2(with.setData(r.file, &error), qPrintable(error));
		QVector<Ucdecomp::Routine> made;
		QVERIFY(Ucdecomp::decompile(with.record(key), key, &made, &error));
		QVERIFY2(made.last().lifted, qPrintable(made.last().why));
		QCOMPARE(made.last().text, body);
		// The process started inside says where its code is: still so after a routine before it grew.
		QString longer = Ucdecomp::classText(with.record(key), key, &with, &error);
		longer.insert(longer.indexOf("set_process_info("), "if (pid == 0) {\nreturn;\n}\n");
		QVERIFY2(Uclink::apply(with, key, longer, &r, &problems), qPrintable(problems.value(0).text));
		QVERIFY(with.setData(r.file, &error));
		QVERIFY(Ucdecomp::decompile(with.record(key), key, &made, &error));
		QVERIFY2(made.last().lifted, qPrintable(made.last().why));
		QCOMPARE(made.last().text, body);
	}
	const int lines = int(text.count(QChar('\n')));
	struct Case
	{
		const char *body;
		int line;		// of the body; 0: the heading
		const char *says;
	};
	const Case cases[] = {
		{"frame 2;\nint local_4;\nlocal_4 = 1;\n", 2, "outside the frame"},
		{"long arg_6;\nspawn 82::keep(arg_6, \"text\");\n}\nroutine keep {\nlong arg_6;\nstring arg_10;\n", 2, "own"},
		{"frame 2;\nlong arg_6;\nlocal_2 = 1;\n", 3, "not declared"},
		{"frame 2;\nint local_2;\nlocal_2 = 1\n", 3, "statement"},
		{"frame 2;\nint local_2;\n\nlocal_2 = (1 + ;\n", 4, "expected"},
		{"frame 2;\nint local_2;\nif (local_2 == 1) {\nlocal_2 = 2;\n", 0, "not closed"},
		{"frame 2;\nint local_2;\nlocal_2 = 70000;\n", 3, "fit a word"},
		{"frame 2;\nlong arg_6;\nint local_2;\nlocal_2 = arg_6;\n", 4, "long"},
		{"long arg_6;\nif (arg_6) {\nreturn;\n}\n", 2, "test"},
		{"long arg_6;\nItem::bark(arg_6);\n", 2, "arguments"},
		{"long arg_6;\nItem::nothing(arg_6);\n", 2, "unknown routine"},
		{"long arg_6;\nspawn 1404::0001(arg_6);\n", 2, "no routine"},
		{"long arg_6;\nspawn 1404::15e7(arg_6, 1);\n", 2, "bytes of arguments"},
		{"break;\n", 1, "outside a loop"},
		{"while (pid == 0) {\ncontinue 2;\n}\n", 2, "that many loops"},
		{"after (spawn 1409::1c19(0, 9)) {\nplaySFX(1);\n}\n", 1, "suspend"},
		{"after (spawn 1409::1c19(0, 9)) {\nset_process_info(1, 0);\nsuspend();\nbreak;\n}\n", 4, "outside a loop"},
		{"frame 2;\nint local_2;\nelement(local_2, 0) = 1;\n", 3, "not declared a list"},
		{"long arg_6;\nItem::bark(arg_6, (ptr)\"caf\xc3\xa9\");\n", 2, "by its number"},
		{"if (1 == 1) {\nint local_2;\n}\n", 2, "top of the routine"},
	};
	for (const Case &c : cases)
	{
		Uclink::Result r;
		QVector<Uclink::Problem> problems;
		const QString body = QString::fromUtf8(c.body);
		QVERIFY2(!Uclink::apply(w.usecode(), key, text + QStringLiteral("routine test {\n%1}\n").arg(body), &r, &problems), c.body);
		QCOMPARE(problems.size(), 1);
		QVERIFY2(problems[0].text.contains(QString::fromLatin1(c.says)), qPrintable(body + problems[0].text));
		QVERIFY2(problems[0].line == lines + 1 + c.line, qPrintable(QStringLiteral("%1line %2, not %3: %4").arg(body)
			.arg(problems[0].line - lines - 1).arg(c.line).arg(problems[0].text)));
		QVERIFY(r.file.isEmpty());
	}
	// The manual's example is right: put in KEY's text, its look changed and greet added.
	{
		const QString html = ManualView::html();
		const int pre = html.indexOf(QStringLiteral("<pre>\nroutine look"));
		QVERIFY(pre > 0);
		const QString example = html.mid(pre + 6, html.indexOf(QStringLiteral("</pre>"), pre) - pre - 6);
		const int from = text.indexOf(QStringLiteral("routine look {"));
		const int to = text.indexOf(QStringLiteral("\n}\n"), from) + 3;
		Uclink::Result r;
		QVector<Uclink::Problem> problems;
		const bool ok = Uclink::apply(w.usecode(), key, text.left(from) + example + text.mid(to), &r, &problems);
		QVERIFY2(ok, qPrintable(problems.value(0).text));
		QCOMPARE(r.changed, QStringList{"look"});
		QCOMPARE(r.added, QStringList{"greet"});
	}
	// A routine taken away, one there twice, one with more arguments than its callers give.
	Uclink::Result r;
	QVector<Uclink::Problem> problems;
	const int second = text.indexOf(QStringLiteral("\nroutine "), text.indexOf(QStringLiteral("\nroutine ")) + 1);
	QVERIFY(!Uclink::apply(w.usecode(), key, text.left(second), &r, &problems));
	QVERIFY(problems[0].text.contains("missing"));
	QVERIFY(!Uclink::apply(w.usecode(), key, text + text.mid(second), &r, &problems));
	QVERIFY(problems[0].text.contains("twice"));
	QVERIFY(!Uclink::apply(w.usecode(), key, text + "routine combine {\n    int arg_20;\n    arg_20 = 1;\n}\n", &r, &problems));
	QVERIFY(problems[0].text.contains("two arguments"));
	QVERIFY(!Uclink::apply(w.usecode(), key + 1, text, &r, &problems));
}

// The Source page: typed text is checked, applied as one step to undo, and shown again; a save
// takes it along, and with a mistake in it nothing is saved.
void Tests::usecodeSourcePage()
{
	MainWindow window;
	window.resize(1200, 800);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	UsecodeView *view = window.usecodeView();
	window.tabs()->setCurrentWidget(view);
	const int key = DoorInfo::KeyShape;
	view->showClass(key);
	view->setSourceMode(true);
	UsecodeSource *source = view->source();
	QCOMPARE(source->currentClass(), key);
	QVERIFY(!source->changed());
	const QString text = source->text()->toPlainText();
	QVERIFY(text.contains("key blank "));
	auto type = [&](const QString &from, const QString &to) {
		QTextCursor c = source->text()->document()->find(from);
		QVERIFY(!c.isNull());
		c.insertText(to);
	};
	const QByteArray original = window.world()->usecode().file();

	type("key blank ", "key made of nothing ");
	QVERIFY(source->changed());
	QVERIFY(source->check());
	QVERIFY(window.world()->usecode().file() == original);
	QVERIFY(source->apply());
	QVERIFY(!source->changed());
	QVERIFY(source->text()->toPlainText().contains("key made of nothing "));
	QCOMPARE(view->currentClass(), key);
	QVERIFY(view->listing()->toPlainText().contains("key made of nothing "));
	MapItem it;
	it.shape = uint16_t(key);
	QCOMPARE(window.world()->itemName(3, it), QStringLiteral("key made of nothing"));
	window.editor()->undo()->undo();
	QVERIFY(window.world()->usecode().file() == original);
	QCOMPARE(source->text()->toPlainText(), text);
	QCOMPARE(window.world()->itemName(3, it), QStringLiteral("key blank"));

	// A mistake: listed with its line, the cursor on it, and Save writes nothing.
	type("exclusive();", "exclusiv();");
	QVERIFY(!window.save());
	QCOMPARE(source->problems()->count(), 1);
	const int at = source->text()->textCursor().blockNumber();
	QVERIFY(source->text()->document()->findBlockByNumber(at).text().contains("exclusiv()"));
	QVERIFY(source->changed());
	QVERIFY(!window.world()->dirty());
	if (qEnvironmentVariableIsSet("U8_SOURCE_SHOT"))
		window.grab().save(qEnvironmentVariable("U8_SOURCE_SHOT"));

	// Put right, Save applies and writes it.
	type("exclusiv();", "exclusive();");
	type("key blank ", "blank ");
	QVERIFY(window.save());
	QVERIFY(!source->changed());
	QVERIFY(source->problems()->isHidden());
	World again;
	QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
	QCOMPARE(again.itemName(3, it), QStringLiteral("blank"));
	// Another class, the listing and the graph still show.
	view->showClass(1404);
	QCOMPARE(source->currentClass(), 1404);
	QVERIFY(source->text()->toPlainText().startsWith("class 1404"));
	view->setSourceMode(false);
	view->setGraphMode(true);
	view->showClass(key);
	QCOMPARE(view->currentClass(), key);
}

// With no notes the text is the decompiler's; with a comment on every line of every routine, it
// comes back the same after being read, and what goes to the compiler has none of it.
void Tests::usecodeNotes()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const Usecode &u = w.usecode();
	int classes = 0, lines = 0;
	for (int k = 0; k < u.classCount(); k++)
	{
		if (!u.hasClass(k))
			continue;
		const QString text = Ucdecomp::classText(u.record(k), k, &u, &error);
		const UcNotes none;
		// (Without the empty line some routines end with.)
		static const QRegularExpression hollow("\n\n\\}");
		const QStringList want = QString(text).replace(hollow, "\n}").split('\n'), is = none.show(u, k, nullptr, &error).split('\n');
		for (int i = 0; i < is.size(); i++)
			QCOMPARE(is[i], want.value(i));
		QCOMPARE(is.size(), want.size());
		UcNotes::Reading r;
		QVector<Uclink::Problem> problems;
		QVERIFY(none.read(u, k, is.join('\n'), &r, &problems));
		QVERIFY2(none.settle(u, u, k, r).empty(), qPrintable(QString::number(k)));

		// The same with flags named, and comments everywhere.
		const auto flags = [](int bit, int) { return QStringLiteral("flag \"%1] // x").arg(bit); };
		QStringList said;
		int n = 0;
		for (const QString &l : none.show(u, k, flags, &error).split('\n'))
		{
			if (!l.isEmpty() && l.trimmed() != "}")
				said << QStringLiteral("// over %1").arg(n) << QString();
			said << (l.isEmpty() ? l : l + QStringLiteral("  // at \"%1\"").arg(n));
			n++;
		}
		lines += n;
		const QString typed = said.join('\n');
		QVERIFY2(none.read(u, k, typed, &r, &problems), qPrintable(problems.value(0).text));
		QCOMPARE(r.plain.count('\n'), typed.count('\n'));
		for (const QString &l : r.plain.split('\n'))
			QVERIFY2(!l.contains("// at \"") && !l.contains("// over"), qPrintable(QString::number(k) + ": " + l));
		const UcNotes notes = none.settle(u, u, k, r);
		QVERIFY(!notes.empty());
		const QString shown = notes.show(u, k, flags, &error);
		QCOMPARE(shown.count("// over"), typed.count("// over"));
		QCOMPARE(shown.count("at \""), typed.count("at \""));
		// Shown and read again it is the same, and so are the notes from their file.
		QVERIFY(notes.read(u, k, shown, &r, &problems));
		QVERIFY2(notes.settle(u, u, k, r) == notes, qPrintable(QString::number(k)));
		Uclink::Result result;
		if (k % 8 == 0 || k == DoorInfo::KeyShape)
		{
			QVERIFY2(Uclink::apply(u, k, r.plain, &result, &problems), qPrintable(problems.value(0).text));
			QVERIFY(result.changed.isEmpty() && result.file == u.file());
			UcNotes again;
			QVERIFY2(again.fromJson(notes.toJson(u), u, &error), qPrintable(error));
			QVERIFY2(again == notes, qPrintable(QString::number(k)));
		}
		classes++;
	}
	qInfo("%d classes, %d lines commented", classes, lines);
	QVERIFY(classes > 500);
}

// Names and comments stay with their routine when its code moves, when the lines about them
// change, when strings are translated, and when another file is put in the usecode's place.
void Tests::usecodeNotesFile()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	Editor editor;
	editor.setWorld(&w);
	const int key = DoorInfo::KeyShape;
	const QByteArray original = w.usecode().file();
	UcNotes::Reading reading;
	QVector<Uclink::Problem> problems;
	Uclink::Result r;
	auto apply = [&](const QString &text) {
		const UcNotes notes = w.ucNotes();
		if (!notes.read(w.usecode(), key, text, &reading, &problems) || !Uclink::apply(w.usecode(), key, reading.plain, &r, &problems))
			return false;
		Usecode after;
		return after.setData(r.file, &error)
			&& editor.editUsecode(key, r.file, notes.settle(w.usecode(), after, key, reading), "Edit");
	};
	auto shown = [&] { return w.ucNotes().show(w.usecode(), key, nullptr, &error); };

	// A new routine keeps its name, and comments sit where they were put though the code about them
	// comes back written another way (else if, frame).
	QString text = shown();
	const int look = int(text.indexOf("routine look {"));
	const int end = int(text.indexOf("\n}\n", look)) + 3;
	text = QStringLiteral("// the keys of the game\n") + text.left(look) + QStringLiteral("// says what it opens\n"
		"routine look { // 0080 the first event\n"
		"    long arg_6;   // the key\n"
		"    int local_2;\n"
		"\n"
		"    // which key\n"
		"    local_2 = Item::getQuality(arg_6);\n"
		"    if (local_2 == 0) { // blank\n"
		"        82::greet(arg_6); // our own\n"
		"    } else if (local_2 == 8) {\n"
		"        // the mine\n"
		"        Item::bark(arg_6, (ptr)\"mine // key\"); // no comment in the string\n"
		"    }\n"
		"    // done\n"
		"}\n") + text.mid(end) + QStringLiteral("\n// new\nroutine greet {\n    long arg_6;\n    Item::bark(arg_6, (ptr)\"greet\"); // hello\n} // greet ends\n// the end\n");
	QVERIFY2(apply(text), qPrintable(problems.value(0).text + error));
	text = shown();
	QVERIFY(text.startsWith("// the keys of the game\nclass 82 KEY\n"));
	QVERIFY(text.contains("// says what it opens\nroutine look {    // 0080 the first event\n"));
	QVERIFY(text.contains("long arg_6;    // the key\n"));
	QVERIFY(text.contains("\n\n    // which key\n    local_2 = Item::getQuality(arg_6);\n"));
	QVERIFY(text.contains("if (local_2 == 0) {    // blank\n        82::greet(arg_6);    // our own\n"));
	QVERIFY(text.contains("if (local_2 == 8) {\n        // the mine\n        Item::bark(arg_6, (ptr)\"mine // key\");    // no comment in the string\n"));
	QVERIFY(text.contains("    // done\n}\n"));
	QVERIFY(text.contains("// new\nroutine greet {    // "));
	QVERIFY(text.contains("(ptr)\"greet\");    // hello\n}    // greet ends\n// the end\n"));
	QVERIFY(w.ucNotes().read(w.usecode(), key, text, &reading, &problems));
	QVERIFY(!apply(text));	// nothing to change: no step
	QCOMPARE(editor.undo()->count(), 1);

	// A longer look moves the routine; its name and comments go with it, and the call too.
	const int before = reading.sections.last().start;
	QVERIFY(apply(QString(text).replace("    // done\n", "    // done\n    Item::bark(arg_6, (ptr)\"and more\");\n")));
	QVERIFY(w.ucNotes().read(w.usecode(), key, shown(), &reading, &problems));
	const int now = reading.sections.last().start;
	QVERIFY(now > before);
	QCOMPARE(w.ucNotes().routineName(key, now), QStringLiteral("greet"));
	QVERIFY(shown().contains("82::greet(arg_6);    // our own"));
	QVERIFY(shown().contains("// done\n    Item::bark(arg_6, (ptr)\"and more\");"));

	// Undone, saved, loaded.
	editor.undo()->undo();
	QCOMPARE(shown(), text);
	QVERIFY(w.pendingFiles().contains("USECODE/EUSECODE.notes.json"));
	QVERIFY2(w.save(&error), qPrintable(error));
	QVERIFY(!w.dirty());
	{
		World again;
		QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
		QVERIFY(again.ucNotes() == w.ucNotes());
		QVERIFY(!again.dirty());
	}
	const QByteArray json = w.ucNotes().toJson(w.usecode());

	// The strings translated: the same routines. The original file: only what it has too; the rest
	// is kept, and comes back.
	{
		QVERIFY(Uclink::apply(w.usecode(), key, QString(Ucdecomp::classText(w.usecode().record(key), key, nullptr, &error))
			.replace("\"greet\"", "\"a much longer greeting\"").replace("\"mine // key\"", "\"clef\""), &r, &problems));
		Usecode translated, was;
		QVERIFY(translated.setData(r.file, &error) && was.setData(original, &error));
		UcNotes n;
		QVERIFY(n.fromJson(json, translated, &error));
		QCOMPARE(n.lost(), 0);
		const QString t = n.show(translated, key, nullptr, &error);
		QVERIFY(t.contains("82::greet(arg_6);    // our own"));
		QVERIFY(t.contains("longer greeting\");    // hello"));
		QVERIFY(n.fromJson(json, was, &error));
		QCOMPARE(n.lost(), 2);
		QVERIFY(n.show(was, key, nullptr, &error).startsWith("// the keys of the game\n"));
		UcNotes back;
		QVERIFY(back.fromJson(n.toJson(was), w.usecode(), &error));
		QVERIFY(back == w.ucNotes());
	}
	// A file that cannot be read is put aside, not written over.
	const QString path = QDir(data_).filePath("USECODE/EUSECODE.notes.json");
	{
		QFile f(path);
		QVERIFY(f.open(QIODevice::WriteOnly));
		f.write("{ mine, broken");
	}
	{
		World again;
		QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
		QVERIFY(again.notes().contains("could not be read"));
		UcNotes n;
		n.setVarName(key, 0x80, "arg_6", "theKey");
		again.setUcNotes(n);
		QVERIFY2(again.save(&error), qPrintable(error));
		QFile f(path + ".unread");
		QVERIFY(f.open(QIODevice::ReadOnly));
		QCOMPARE(f.readAll(), QByteArray("{ mine, broken"));
		World more;
		QVERIFY(more.load(data_, QString(), &error));
		QCOMPARE(more.ucNotes().varName(key, 0x80, "arg_6"), QStringLiteral("theKey"));
	}
	// So is a second one, and the first is still there.
	{
		QFile f(path);
		QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
		f.write("{ broken again");
	}
	{
		World again;
		QVERIFY(again.load(data_, QString(), &error));
		UcNotes n;
		n.setVarName(key, 0x80, "arg_6", "theKey");
		again.setUcNotes(n);
		QVERIFY2(again.save(&error), qPrintable(error));
		QFile first(path + ".unread"), second(path + ".unread2");
		QVERIFY(first.open(QIODevice::ReadOnly) && second.open(QIODevice::ReadOnly));
		QCOMPARE(first.readAll(), QByteArray("{ mine, broken"));
		QCOMPARE(second.readAll(), QByteArray("{ broken again"));
	}
}

// F2 on the Source page: a variable, a routine from a call to it in another class, a flag.
void Tests::usecodeNaming()
{
	MainWindow window;
	window.resize(1200, 800);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	UsecodeView *view = window.usecodeView();
	UsecodeSource *source = view->source();
	window.tabs()->setCurrentWidget(view);
	view->setSourceMode(true);
	auto on = [&](const QString &what, int into = 0) {
		QTextCursor c = source->text()->document()->find(what);
		if (c.isNull())
			return false;
		c.setPosition(c.selectionStart() + into);
		source->text()->setTextCursor(c);
		return true;
	};
	auto text = [&] { return source->text()->toPlainText(); };
	const int key = DoorInfo::KeyShape;
	view->showClass(key);
	const QString plain = text();
	const QByteArray code = window.world()->usecode().file();

	// A variable: every use in its routine, none in the others.
	const QString use = plain.mid(plain.indexOf("routine use {"));
	const int uses = int(plain.left(plain.indexOf("routine use {")).count("arg_6"));
	QVERIFY(uses > 3);
	QVERIFY(on("arg_6"));
	QCOMPARE(source->atCursor().variable, QStringLiteral("arg_6"));
	for (const char *bad : {"if", "2nd", "local_8", "a b", "Item::x", "func_0080"})
		QVERIFY2(!source->rename(bad, &error) && !error.isEmpty(), bad);
	QVERIFY2(source->rename("theKey", &error), qPrintable(error));
	QCOMPARE(int(text().count("theKey")), uses);
	QCOMPARE(text().mid(text().indexOf("routine use {")), use);
	QVERIFY(window.world()->usecode().file() == code);
	QCOMPARE(source->atCursor().variable, QStringLiteral("arg_6"));	// the cursor is still on it
	QCOMPARE(source->atCursor().name, QStringLiteral("theKey"));
	// Code typed with the name compiles, and a mistake is told with it.
	QVERIFY(on("key blank "));
	source->text()->textCursor().insertText("no ");
	QVERIFY(source->apply());
	QVERIFY(on("if (Item::getQuality(theKey)"));
	source->text()->textCursor().insertText("theKey = \"x\";\n");
	QVERIFY(!source->apply());
	QVERIFY2(source->problems()->item(0)->text().contains("theKey"), qPrintable(source->problems()->item(0)->text()));
	source->revert();
	window.editor()->undo()->undo();
	window.editor()->undo()->undo();
	QCOMPARE(text(), plain);
	window.editor()->undo()->redo();
	QCOMPARE(int(text().count("theKey")), uses);

	// A routine named from a call in one class shows its name everywhere.
	const Usecode &u = window.world()->usecode();
	int from = -1, cls = -1, start = -1;
	for (int k = 0; k < u.classCount() && from < 0; k++)
	{
		if (!u.hasClass(k))
			continue;
		static const QRegularExpression call("\\b(\\d+)::([0-9a-f]{4})\\(");
		const QString t = Ucdecomp::classText(u.record(k), k, &u, &error);
		for (auto it = call.globalMatch(t); it.hasNext() && from < 0;)
		{
			const auto m = it.next();
			const int c = m.captured(1).toInt(), s = m.captured(2).toInt(nullptr, 16);
			if (c != k && window.world()->ucNotes().whyNotRoutine(u, c, s, "openTheDoor").isEmpty())
			{
				from = k;
				cls = c;
				start = s;
			}
		}
	}
	QVERIFY(from >= 0);
	view->showClass(from);
	const QString place = QStringLiteral("%1::%2").arg(cls).arg(start, 4, 16, QChar('0'));
	QVERIFY(on(place, place.size()));
	const int calls = int(text().count(place));
	QVERIFY(!source->rename("look", &error));
	QVERIFY2(source->rename("openTheDoor", &error), qPrintable(error));
	QCOMPARE(int(text().count(QStringLiteral("%1::openTheDoor").arg(cls))), calls);
	QVERIFY(!text().contains(place));
	QVERIFY(view->listing()->toPlainText().contains("openTheDoor"));
	// Its name stands for it when this class is compiled.
	{
		QTextCursor c = source->text()->document()->find("::openTheDoor(");
		c.movePosition(QTextCursor::StartOfLine);
		c.insertText("Item::getX(0);\n");
		QVERIFY2(source->apply(), qPrintable(source->problems()->item(0) ? source->problems()->item(0)->text() : QString()));
		QVERIFY(text().contains("Item::getX(0);"));
		QCOMPARE(int(text().count(QStringLiteral("%1::openTheDoor").arg(cls))), calls);
	}
	view->showClass(cls);
	QVERIFY(text().contains(QStringLiteral("routine openTheDoor {    // %1").arg(start, 4, 16, QChar('0'))));
	QVERIFY(view->listing()->toPlainText().contains(": openTheDoor"));
	if (qEnvironmentVariableIsSet("U8_SOURCE_SHOT"))
		window.grab().save(qEnvironmentVariable("U8_SOURCE_SHOT"));
	// Its heading retyped is told to use F2; on its heading, F2 with no name takes the name away.
	QVERIFY(on("routine openTheDoor"));
	{
		QTextCursor c = source->text()->document()->find("openTheDoor");
		c.insertText("shutIt");
	}
	QVERIFY(!source->check());
	QVERIFY(source->problems()->item(0)->text().contains("F2"));
	source->revert();
	QVERIFY(on("openTheDoor"));
	QVERIFY(source->rename(QString(), &error));
	QVERIFY(!text().contains("openTheDoor"));
	// An event keeps its name.
	view->showClass(key);
	QVERIFY(on("routine look"));
	QVERIFY(!source->rename("inspect", &error));

	// A flag: the Flags tab's name.
	const FlagUse f = u.flagUses().first();
	view->showClass(f.classId);
	const QString bits = QStringLiteral("flag[%1").arg(f.bit);
	const QString had = FlagsView::flagName(f.bit, f.width);
	QVERIFY(on(bits, 6));
	QCOMPARE(source->atCursor().bit, f.bit);
	QVERIFY(source->rename("the test's flag", &error));
	QVERIFY(text().contains(bits));
	QVERIFY(text().contains("\"the test's flag\"]"));
	QCOMPARE(FlagsView::flagName(f.bit, f.width), QStringLiteral("the test's flag"));
	QVERIFY(on("the test's flag", 5));
	QVERIFY(source->rename(had, &error));
	QCOMPARE(FlagsView::flagName(f.bit, f.width), had);

	// Comments alone are a step to undo, and saved.
	view->showClass(key);
	QVERIFY(on("class 82"));
	source->text()->textCursor().insertText("// all about keys\n");
	QVERIFY(source->apply());
	QVERIFY(text().startsWith("// all about keys\nclass 82"));
	QVERIFY(window.save());
	World again;
	QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
	QCOMPARE(again.ucNotes().varName(key, 0x80, "arg_6"), QStringLiteral("theKey"));
	QVERIFY(again.usecode().file() == window.world()->usecode().file());
}

// A map nothing is on: begun, shown, filled, emptied by undo, saved with its items and there again.
void Tests::newMap()
{
	MainWindow window;
	window.resize(1200, 800);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	const World *w = window.world();
	const QVector<int> free = w->freeMaps();
	QVERIFY(free.size() > 150);
	QVERIFY(!free.contains(0) && !free.contains(3));
	const int map = free.first();
	QVERIFY(!window.openMap(map));
	QVERIFY(!window.newMap(0) && !window.newMap(3) && !window.newMap(256));
	QVERIFY(window.newMap(map, "The New Place"));
	QCOMPARE(window.mapView()->mapNumber(), map);
	QVERIFY(w->mapNumbers().contains(map));
	QVERIFY(!w->freeMaps().contains(map));
	QCOMPARE(w->pendingFiles(), QStringList{"u8edit-names.json"});	// an empty map is in no file, its name is
	QVERIFY(!window.mapView()->render().bounds().isEmpty());
	QCoreApplication::processEvents();
	if (qEnvironmentVariableIsSet("U8_MAP_SHOT"))
		window.grab().save(qEnvironmentVariable("U8_MAP_SHOT") + "-empty.png");

	// A shape put down with the mouse in the middle of the view lands in the middle of the world.
	int floor = -1;
	std::map<int, int> count;
	for (const MapItem &it : w->map(3).items)
		if (it.source == MapItem::Glob && w->shapes().type(it.shape).family == FamilyGeneric && w->shapes().type(it.shape).zSize == 0
			&& w->shapes().type(it.shape).xSize == 4 && w->shapes().type(it.shape).ySize == 4)
			count[it.shape] += w->shapes().type(it.shape).land;
	for (const auto &c : count)
		if (floor < 0 || c.second > count[floor])
			floor = c.first;
	QVERIFY(floor > 0);
	MapView *view = window.mapView();
	view->setPlaceBlock(QSize(8, 8));
	view->startPlacing(floor, 0);
	const QPoint middle(view->width() / 2, view->height() / 2);
	QTest::mouseMove(view, middle);
	QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, middle);
	view->stopPlacing();
	const auto &items = w->map(map).items;
	QCOMPARE(int(items.size()), 64);
	QVERIFY(std::abs(int(items[0].x) - 16384) < 2048 && std::abs(int(items[0].y) - 16384) < 2048);
	QCOMPARE(int(items[0].z), 0);
	QVERIFY(w->dirty());
	// Undone to the start, the map and its name are gone; done again, they are back.
	const int steps = window.editor()->undo()->index();
	QCOMPARE(Names::mapName(map), QStringLiteral("The New Place"));
	window.editor()->undo()->setIndex(0);
	QVERIFY(!w->mapNumbers().contains(map) && w->freeMaps().contains(map));
	QVERIFY(Names::mapName(map).isEmpty());
	QVERIFY(window.mapView()->mapNumber() != map);
	window.editor()->undo()->setIndex(steps);
	QVERIFY(w->mapNumbers().contains(map));
	QCOMPARE(Names::mapName(map), QStringLiteral("The New Place"));
	QCOMPARE(int(items.size()), 64);
	QVERIFY(window.openMap(map));
	// Undone, the map is empty again and still open.
	window.editor()->undo()->undo();
	QVERIFY(w->map(map).empty());
	QVERIFY(window.openMap(3) && window.openMap(map));
	window.openMap(3);
	window.editor()->undo()->redo();
	QCOMPARE(window.mapView()->mapNumber(), map);
	// A receiving egg, and one on map 4 that leads to it, where the replay session `teleport` puts
	// the Avatar.
	int eggShape = -1;
	MapItem sender;
	for (const MapItem &it : w->map(4).items)
		if (it.onMap() && w->shapes().type(it.shape).family == FamilyTeleportEgg && EggInfo::sends(it))
		{
			eggShape = it.shape;
			sender = it;
		}
	QVERIFY(eggShape >= 0);
	MapItem egg;
	egg.shape = uint16_t(eggShape);
	egg.frame = 1;
	egg.x = uint16_t(items[27].x);
	egg.y = uint16_t(items[27].y);
	egg.quality = 1;
	QVERIFY(window.editor()->addItem(map, egg, -1, "Egg") >= 0);
	sender.mapNum = uint8_t(map);
	sender.quality = 1;
	sender.x = 11871;
	sender.y = 17791;
	sender.z = 48;
	sender.npcNum = 0x44;
	QVERIFY(window.editor()->addItem(4, sender, -1, "Egg") >= 0);
	bool led = false;
	for (const Transition &t : w->transitions())
		led |= t.fromMap == 4 && t.toMap == map && t.toItem >= 0;
	QVERIFY(led);
	window.openMap(map);
	QCoreApplication::processEvents();
	if (qEnvironmentVariableIsSet("U8_MAP_SHOT"))
		window.grab().save(qEnvironmentVariable("U8_MAP_SHOT") + "-floor.png");
	QVERIFY(window.save());
	if (qEnvironmentVariableIsSet("U8_NEWMAP_OUT"))
		QVERIFY(QFile::copy(QDir(data_).filePath("STATIC/FIXED.DAT"), qEnvironmentVariable("U8_NEWMAP_OUT")));
	World again;
	QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
	QVERIFY(again.mapNumbers().contains(map));
	QCOMPARE(int(again.map(map).items.size()), 65);
	for (int m : again.mapNumbers())
		if (m != map && m != 4)
			QCOMPARE(again.map(m).items.size(), w->map(m).items.size());
}

// What characters and containers hold: written again unchanged it is the same bytes; things are
// given, worn, copied, put in bags, taken away, undone, saved and there again.
// Whether Scenes::places finds each step's code: what is said is among the bytes of its own step. Empty, or what is wrong.
static QString misplaced(const Usecode &u, const Scene &s)
{
	QVector<int> starts;
	int end = 0;
	if (!Scenes::places(u, s, &starts, &end))
		return "no places";
	if (starts.size() != s.steps.size() + 1 || starts.last() > end)
		return "not as many as there are steps";
	const QByteArray code = u.code(s.classId);
	for (int k = 0; k < s.steps.size(); k++)
	{
		if (starts[k] > starts[k + 1] || starts[k] < 0)
			return QStringLiteral("step %1 begins at %2, the next at %3").arg(k + 1).arg(starts[k]).arg(starts[k + 1]);
		if (s.steps[k].kind != SceneStep::Say)
			continue;
		const QByteArray said = s.steps[k].text.section('\n', 0, 0).left(20).toLatin1();
		if (!said.contains('?') && !code.mid(starts[k], starts[k + 1] - starts[k]).contains(said))
			return QStringLiteral("step %1 is not where it says \"%2\"").arg(k + 1).arg(QString::fromLatin1(said));
		if (starts[k + 1] > starts[k] && (Scenes::stepAt(starts, starts[k] + 1) != k || Scenes::stepAt(starts, starts[k + 1]) != k))
			return QStringLiteral("step %1 is not at its own place").arg(k + 1);
	}
	return QString();
}

void Tests::inventory()
{
	QString error;
	SaveFile file;
	{
		World w;
		QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
		QVERIFY(file.load(w.saveSource(), &error));
		QByteArray npcData;
		QVERIFY(w.rewriteInventoriesForTest(&npcData) == file.file("ITEMCACH.DAT"));
		QVERIFY(npcData == file.file("NPCDATA.DAT"));
	}
	MainWindow window;
	window.resize(1400, 1000);
	window.show();
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	const World &w = *window.world();
	Editor *editor = window.editor();
	QStringList refused;
	connect(editor, &Editor::refused, this, [&](const QString &why) { refused << why; });
	const Shapes &shapes = w.shapes();
	int weapon = -1, weapon2 = -1, coins = -1, bag = -1, scenery = -1;
	for (int s = 1; s < 1024; s++)
	{
		const TypeInfo &t = shapes.type(s);
		if (!shapes.frameCount(s))
			continue;
		if (!t.fixed && t.equipType == 6)
			(weapon < 0 ? weapon : weapon2) = s;
		if (!t.fixed && t.family == FamilyQuantity && coins < 0)
			coins = s;
		if (!t.fixed && t.family == FamilyContainer && t.bag && t.volume && t.weight && bag < 0)
			bag = s;
		if (t.fixed && scenery < 0)
			scenery = s;
	}
	QVERIFY(weapon > 0 && weapon2 > 0 && coins > 0 && bag > 0 && scenery > 0);
	auto held = [](const World &in, int map, int holder) {
		QStringList out;
		for (int c : in.map(map).items[holder].contents)
		{
			const MapItem &it = in.map(map).items[c];
			if (!it.deleted)
				out << QStringLiteral("%1:%2 q%3%4").arg(it.shape).arg(it.frame).arg(in.holds(it) ? 0 : it.quality)
					.arg(World::worn(it) ? QStringLiteral(" worn %1").arg(it.z) : QString());
		}
		return out;
	};

	// Devon: a weapon is worn, a second is not, and he takes no scenery.
	const int devon = npcItem(w, 3, 2);
	QVERIFY(devon >= 0);
	const QStringList devonHad = held(w, 3, devon);
	const int weight = w.weight(3, devon);
	const int first = editor->putInside(3, devon, weapon, 0);
	QVERIFY(first >= 0);
	QCOMPARE(w.wearing(3, devon, 5), first);
	QVERIFY(w.weight(3, devon) == weight + w.weight(3, first));
	const int second = editor->putInside(3, devon, weapon2, 0);
	QVERIFY(second >= 0 && !World::worn(w.map(3).items[second]));
	QCOMPARE(editor->putInside(3, devon, scenery, 0), -1);
	QCOMPARE(editor->putInside(3, second, coins, 0), -1);
	QCOMPARE(int(refused.size()), 2);
	// Two are not worn in one place; the first off, the second can be.
	MapItem f = w.map(3).items[second];
	f.flags |= FlagEquipped;
	f.z = 5;
	QVERIFY(!editor->editItem(3, second, f, "Wear"));
	MapItem off = w.map(3).items[first];
	off.flags &= ~FlagEquipped;
	off.z = 0;
	QVERIFY(editor->editItem(3, first, off, "Off"));
	QVERIFY(editor->editItem(3, second, f, "Wear"));
	QCOMPARE(w.wearing(3, devon, 5), second);
	const int copy = editor->duplicateItem(3, second, 32, 0);
	QVERIFY(copy >= 0 && !World::worn(w.map(3).items[copy]));
	QCOMPARE(w.map(3).items[copy].parent, devon);
	// A bag with coins in it; coins alone.
	const int sack = editor->putInside(3, devon, bag, 0);
	const int gold = editor->putInside(3, sack, coins, 0);
	QVERIFY(sack >= 0 && gold >= 0);
	MapItem much = w.map(3).items[gold];
	much.quality = 150;
	QVERIFY(editor->editItem(3, gold, much, "150"));
	const int loose = editor->putInside(3, sack, coins, 0);
	// Taken out, the bag thrown away and brought back: what was taken out stays out.
	QVERIFY(editor->deleteItem(3, loose));
	QVERIFY(editor->deleteItem(3, sack));
	editor->undo()->undo();
	QVERIFY(!w.map(3).items[gold].deleted && w.map(3).items[loose].deleted);
	QVERIFY(!editor->deleteItem(3, devon));
	// A bag with something in it stays a bag, and what is carried is not moved about the map.
	MapItem notBag = w.map(3).items[sack];
	notBag.shape = uint16_t(coins);
	QVERIFY(!editor->editItem(3, sack, notBag, "No bag"));
	QVERIFY(!editor->moveItem(3, second, 0, 0, 1));

	// The Avatar: into the backpack, but for what is worn.
	int avatarMap = -1, avatar = -1, pack = -1;
	for (int m : w.mapNumbers())
		if (npcItem(w, m, 1) >= 0)
			avatar = npcItem(w, avatarMap = m, 1);
	QVERIFY(avatar >= 0);
	for (int c : w.map(avatarMap).items[avatar].contents)
		if (w.map(avatarMap).items[c].shape == 529)
			pack = c;
	QVERIFY(pack >= 0);
	const int purse = editor->putInside(avatarMap, avatar, coins, 0);
	QCOMPARE(w.map(avatarMap).items[purse].parent, pack);
	const int sword = editor->putInside(avatarMap, avatar, weapon, 0);
	QCOMPARE(w.wearing(avatarMap, avatar, 5), sword);

	// The panel shows it, and its buttons do it.
	window.goToItem(avatarMap, avatar, true);
	QCoreApplication::processEvents();
	auto carried = [&]() -> QTreeWidget * {	// made again whenever the panel shows another item
		for (QTreeWidget *t : window.itemPanel()->findChildren<QTreeWidget *>())
			if (t->columnCount() == 2 && t->headerItem()->text(1) == "Worn" && t->isVisible())
				return t;
		return nullptr;
	};
	QTreeWidget *list = carried();
	QVERIFY(list);
	QCOMPARE(list->topLevelItemCount(), int(held(w, avatarMap, avatar).size()));
	auto button = [&](const QString &text) -> QPushButton * {
		for (QPushButton *b : window.itemPanel()->findChildren<QPushButton *>())
			if (b->text() == text && b->isVisible())
				return b;
		return nullptr;
	};
	window.shapeBrowser()->showShape(coins, 0);
	QVERIFY(button("Add the Picked Shape"));
	button("Add the Picked Shape")->click();
	QCOMPARE(int(held(w, avatarMap, pack).size()), 2);
	QCOMPARE(window.itemPanel()->item(), avatar);
	QCoreApplication::processEvents();
	QTest::qWait(300);
	if (qEnvironmentVariableIsSet("U8_INVENTORY_SHOT"))
		window.grab().save(qEnvironmentVariable("U8_INVENTORY_SHOT"));
	list = carried();
	QVERIFY(list);
	QTreeWidgetItemIterator at(list);
	while (*at && (*at)->data(0, Qt::UserRole).toInt() != purse)
		++at;
	QVERIFY(*at);
	list->setCurrentItem(*at);
	QVERIFY(button("Remove") && button("Remove")->isEnabled());
	button("Remove")->click();
	QVERIFY(w.map(avatarMap).items[purse].deleted);
	QCOMPARE(window.itemPanel()->item(), avatar);

	// Saved and loaded: the same, and the game's own lists hold together.
	const QStringList devonHas = held(w, 3, devon), avatarHas = held(w, avatarMap, avatar), packHas = held(w, avatarMap, pack);
	QCOMPARE(int(devonHas.size()), int(devonHad.size()) + 4);
	QVERIFY(window.save());
	auto check = [&](const QStringList &devonWants, const QStringList &sackWants) {
		World again;
		QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
		const int d = npcItem(again, 3, 2), a = npcItem(again, avatarMap, 1);
		QCOMPARE(held(again, 3, d), devonWants);
		QCOMPARE(held(again, avatarMap, a), avatarHas);
		for (int c : again.map(3).items[d].contents)
			if (again.map(3).items[c].shape == bag)
				QCOMPARE(held(again, 3, c), sackWants);
		SaveFile saved;
		QVERIFY(saved.load(again.saveSource(), &error));
		QByteArray npcData;
		QVERIFY(again.rewriteInventoriesForTest(&npcData) == saved.file("ITEMCACH.DAT"));
		QVERIFY(npcData == saved.file("NPCDATA.DAT"));
		NpcDataFile npcs;
		QVERIFY(npcs.parse(npcData));
		const int worn = again.wearing(3, d, 5);
		QCOMPARE(npcs.worn(2, 5), worn < 0 ? 0 : again.map(3).items[worn].record);
	};
	check(devonHas, {QStringLiteral("%1:0 q150").arg(coins)});
	if (qEnvironmentVariableIsSet("U8_INVENTORY_OUT"))
		QVERIFY(QFile::copy(w.saveSource(), qEnvironmentVariable("U8_INVENTORY_OUT")));
	// Undone after the save, and saved: slots are given back; done again, they are taken again.
	const int steps = editor->undo()->index();
	while (editor->undo()->canUndo())
		editor->undo()->undo();
	QCOMPARE(held(w, 3, devon), devonHad);
	QVERIFY(window.save());
	{
		World again;
		QVERIFY(again.load(data_, QString(), &error));
		QCOMPARE(held(again, 3, npcItem(again, 3, 2)), devonHad);
	}
	while (editor->undo()->index() < steps)
		editor->undo()->redo();
	QCOMPARE(held(w, avatarMap, pack), packHas);
	QVERIFY(window.save());
	check(devonHas, {QStringLiteral("%1:0 q150").arg(coins)});
}

// The same steps; a call to a routine of the class itself goes to where that is now.
static bool sameSteps(const Scene &a, const Scene &b)
{
	const QRegularExpression own(QStringLiteral("\\b%1::[0-9a-f]{4}").arg(a.classId));
	if (a.steps.size() != b.steps.size())
		return false;
	for (int k = 0; k < a.steps.size(); k++)
	{
		SceneStep s = a.steps[k], t = b.steps[k];
		s.text.replace(own, QString());
		t.text.replace(own, QString());
		if (!(s == t))
			return false;
	}
	return true;
}

// The game's own scenes: each opens as steps and is put back as it was, and a changed step changes its line alone.
void Tests::playedScenes()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const Usecode &u = w.usecode();
	int scenes = 0, known = 0, tried = 0;
	QSet<int> kinds;
	for (int k = 0; k < u.classCount(); k++)
		for (const Scenes::Played &p : Scenes::played(u, k))
		{
			const QByteArray where = QStringLiteral("%1 %2").arg(k).arg(p.name).toUtf8();
			Scene s;
			QVERIFY2(Scenes::open(u, k, p.start, &s, &error), qPrintable(where + ": " + error));
			scenes++;
			const QString lost = misplaced(u, s);
			QVERIFY2(lost.isEmpty(), qPrintable(where + ": " + lost));
			QByteArray file;
			UcNotes notes;
			int step = -1;
			QVERIFY2(Scenes::put(u, w.ucNotes(), s, &file, &notes, &error, &step), qPrintable(where + ": " + error));
			QVERIFY2(file == u.file(), where);
			for (int i = 0; i < s.steps.size(); i++)
			{
				const SceneStep &t = s.steps[i];
				if (t.kind == SceneStep::Code)
					continue;
				known++;
				// One of each kind and sort: another value, which is what is read again, and no other line changed.
				const int sort = int(t.kind) * 4 + (t.who < 0) * 2 + t.wait;
				if (kinds.contains(sort))
					continue;
				kinds.insert(sort);
				Scene c = s;
				SceneStep &n = c.steps[i];
				switch (t.kind)
				{
				case SceneStep::Walk: case SceneStep::Place: case SceneStep::CameraTo: n.x++; n.z = 7; break;
				case SceneStep::Turn: n.a = t.a == 3 ? 4 : 3; n.b = 0; break;
				case SceneStep::Animate: n.a = t.a == 47 ? 2 : 47; break;
				case SceneStep::Say: n.text = "He said \"no\" \\ yes"; break;
				case SceneStep::Wait: case SceneStep::Music: case SceneStep::Sound: n.a = t.a + 1; break;
				case SceneStep::CameraOn: n.who = 2; break;
				case SceneStep::FadeOut: case SceneStep::FadeIn: n.a = !t.a; break;
				default: n.b = !t.b; break;
				}
				if (SceneStep::hasWho(t.kind))
				{
					n.who = 2;
					n.by.clear();
				}
				const QByteArray which = where + " step " + QByteArray::number(i + 1);
				QVERIFY2(Scenes::put(u, w.ucNotes(), c, &file, &notes, &error, &step), qPrintable(which + ": " + error));
				Usecode with;
				QVERIFY(with.setData(file, &error));
				Scene again;
				QVERIFY2(Scenes::open(with, k, p.start, &again, &error), which);
				QVERIFY2(sameSteps(again, c), which);
				tried++;
			}
		}
	qInfo("%d scenes, %d steps told from usecode, %d changed", scenes, known, tried);
	QVERIFY(scenes >= 80);
	QVERIFY(known >= 1500);
	QVERIFY(tried >= 18);

	// A new step of every kind, and one with something wrong.
	const int c = 1045;
	const QVector<Scenes::Played> has = Scenes::played(u, c);
	QVERIFY(!has.isEmpty());
	Scene s;
	QVERIFY(Scenes::open(u, c, has.last().start, &s, &error));
	const int before = int(s.steps.size());
	for (int k = 0; k < SceneStep::Code; k++)
	{
		SceneStep n;
		n.kind = SceneStep::Kind(k);
		n.who = n.kind == SceneStep::CameraOn ? 1 : 2;
		n.x = 1000;
		n.y = 2000;
		n.z = 8;
		n.map = 3;
		n.a = n.kind == SceneStep::Wait ? 20 : n.kind == SceneStep::CameraTo || n.kind == SceneStep::CameraOn ? 2
			: n.kind == SceneStep::Walk || n.kind == SceneStep::Place || n.kind == SceneStep::Say ? 0 : 1;
		n.b = n.kind == SceneStep::Animate || n.kind == SceneStep::SetFlag;
		n.text = n.kind == SceneStep::Say ? QStringLiteral("Hello.") : QString();
		s.steps.insert(k, n);
	}
	QByteArray file;
	UcNotes notes;
	int step = -1;
	QVERIFY2(Scenes::put(u, w.ucNotes(), s, &file, &notes, &error, &step), qPrintable(QStringLiteral("%1 %2").arg(step).arg(error)));
	Usecode with;
	QVERIFY(with.setData(file, &error));
	Scene again;
	QVERIFY(Scenes::open(with, c, s.routine, &again, &error));
	QCOMPARE(again.steps.size(), before + int(SceneStep::Code));
	QVERIFY(sameSteps(again, s));
	SceneStep wrong;
	wrong.kind = SceneStep::Code;
	wrong.text = "nothing::here();";
	s.steps.insert(4, wrong);
	QVERIFY(!Scenes::put(u, w.ucNotes(), s, &file, &notes, &error, &step));
	QCOMPARE(step, 4);
}

// They are in the Scenes tab, with the names and comments of their usecode kept.
void Tests::playedScenesPage()
{
	QString error;
	MainWindow window;
	window.resize(1500, 1000);
	window.show();
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	const World &w = *window.world();
	const QByteArray original = w.usecode().file();
	ScenesView *view = window.scenesView();
	window.tabs()->setCurrentWidget(view);
	QApplication::processEvents();
	QListWidget *list = nullptr;
	for (QListWidget *l : view->findChildren<QListWidget *>())
		if (l->toolTip().contains("the ones the game came with"))
			list = l;
	QVERIFY(list);
	QVERIFY(list->count() > 80);
	const int c = 1155;
	int row = 0;
	while (row < list->count() && list->item(row)->data(Qt::UserRole).toInt() != c)
		row++;
	QVERIFY(row < list->count());
	list->setCurrentRow(row);
	QCOMPARE(view->scene().classId, c);
	const int start = view->scene().routine;
	QVERIFY(start >= 0x80);

	// A comment beside a step and one above it, made in Source, stay when the step is changed here.
	int k = 0;
	while (k < view->scene().steps.size() && view->scene().steps[k].kind != SceneStep::Wait)
		k++;
	QVERIFY(k < view->scene().steps.size());
	{
		QString text = w.ucNotes().show(w.usecode(), c, {}, &error);
		QStringList lines = text.split('\n');
		int at = 0;
		while (!lines[at].contains("await spawn 1409::1c19("))
			at++;
		lines[at] += "    // beside";
		lines.insert(at, "        // above");
		UcNotes::Reading reading;
		QVector<Uclink::Problem> problems;
		QVERIFY(w.ucNotes().read(w.usecode(), c, lines.join('\n'), &reading, &problems));
		window.editor()->editUsecode(c, original, w.ucNotes().settle(w.usecode(), w.usecode(), c, reading), "comments");
	}
	QCOMPARE(view->scene().routine, start);
	SceneStep s = view->scene().steps[k];
	s.a = 33;
	view->setStep(k, s);
	QVERIFY2(view->finish(), qPrintable(view->state()));
	QCOMPARE(view->scene().steps[k].a, 33);
	QVERIFY(w.usecode().file() != original);
	const QString now = w.ucNotes().show(w.usecode(), c, {}, &error);
	QVERIFY(now.contains("(0, 0xc6);    // beside"));
	QVERIFY(now.contains("// above\n"));

	// Steps added, moved, copied and taken out, and all of it undone.
	const int count = int(view->scene().steps.size());
	view->showPlayed(c, start, k);
	view->addStep(SceneStep::Say);
	QVERIFY2(view->finish(), qPrintable(view->state()));
	QCOMPARE(view->scene().steps.size(), count + 1);
	QCOMPARE(view->scene().steps[k + 1].kind, SceneStep::Say);
	view->copyStep();
	QCOMPARE(view->scene().steps.size(), count + 2);
	view->removeStep();
	view->showPlayed(c, start, k + 1);
	view->moveStep(-1);
	QVERIFY2(view->finish(), qPrintable(view->state()));
	QCOMPARE(view->scene().steps[k].kind, SceneStep::Say);
	// Two lines typed as usecode are two steps, one of them no usecode any more.
	view->addStep(SceneStep::Code);
	s = view->scene().steps[k + 1];
	QCOMPARE(s.kind, SceneStep::Code);
	s.text = "playMusic(5);\nexclusive();";
	view->setStep(k + 1, s);
	QVERIFY2(view->finish(), qPrintable(view->state()));
	QCOMPARE(view->scene().steps[k + 1].kind, SceneStep::Music);
	QCOMPARE(view->scene().steps[k + 2].text, QStringLiteral("exclusive();"));
	while (window.editor()->undo()->canUndo())
		window.editor()->undo()->undo();
	QVERIFY(w.usecode().file() == original);
	QCOMPARE(view->scene().routine, start);
	QCOMPARE(view->scene().steps.size(), count);

	// The editor's own scenes work beside them.
	const int mine = view->newScene();
	QVERIFY(mine > 0);
	QCOMPARE(view->scene().routine, -1);
	view->showPlayed(c, start);
	QCOMPARE(view->scene().classId, c);
	view->showScene(mine);
	QCOMPARE(view->scene().classId, mine);
	QCOMPARE(view->scene().routine, -1);
}

// A class for a shape that has none.
void Tests::newClass()
{
	QString error;
	MainWindow window;
	window.resize(1500, 1000);
	window.show();
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	const World &w = *window.world();
	const QByteArray original = w.usecode().file();
	int shape = 1;
	while (w.usecode().hasClass(shape))
		shape++;
	UsecodeView *view = window.findChild<UsecodeView *>();
	QVERIFY(view);
	view->showClass(shape);
	QVERIFY(!view->addClass(shape, "9BAD", 1, &error));
	QVERIFY(error.contains("letter"));
	QVERIFY(!view->addClass(82, "MINE", 1, &error));
	QVERIFY(error.contains("already"));
	QVERIFY(!view->addClass(shape, w.usecode().className(82), 1, &error));
	QVERIFY(error.contains("82"));
	QVERIFY2(view->addClass(shape, "mine", 1, &error), qPrintable(error));
	QCOMPARE(w.usecode().className(shape), QStringLiteral("MINE"));
	QCOMPARE(w.usecode().events(shape), 1u << 1);
	QCOMPARE(view->currentClass(), shape);
	// The rest of the game's usecode is as it was, and the class takes more.
	Usecode was;
	QVERIFY(was.setData(original, &error));
	for (int k = 0; k < was.classCount(); k++)
		if (k != shape)
			QVERIFY(was.record(k) == w.usecode().record(k) && was.events(k) == w.usecode().events(k));
	const QString text = w.ucNotes().show(w.usecode(), shape, {}, &error);
	Uclink::Result r;
	QVector<Uclink::Problem> problems;
	QVERIFY2(Uclink::apply(w.usecode(), shape, text + "routine look {\n    long arg_6;\n    Item::bark(arg_6, (ptr)\"mine\");\n}\n", &r, &problems),
		qPrintable(problems.value(0).text));
	window.editor()->undo()->undo();
	QVERIFY(w.usecode().file() == original);
}

// Scenes: made step by step in their tab, with places picked on the map; the usecode follows, comes
// back with undo, and is refused when a step is wrong; saved and loaded.
void Tests::scenes()
{
	QString error;
	MainWindow window;
	window.resize(1500, 1000);
	window.show();
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	QVERIFY(window.openMap(3));
	const World &w = *window.world();
	Editor *editor = window.editor();
	ScenesView *view = window.scenesView();
	const QByteArray original = w.usecode().file();
	const QVector<int> free = Scenes::freeClasses(w.usecode());
	QVERIFY(free.size() > 100);
	const int flag = Scenes::freeFlag(w.usecode(), w.ucNotes());
	QVERIFY(flag > 0);

	// Every kind of step compiles, waited for and not.
	const int c = view->newScene();
	QCOMPARE(c, free.first());
	QCOMPARE(w.usecode().className(c), QStringLiteral("SCENE1"));
	QCOMPARE(w.usecode().events(c), 1u << 7);
	QCOMPARE(view->scene().onceFlag, flag);
	for (int k = 0; k < SceneStep::KindCount; k++)
	{
		view->addStep(SceneStep::Kind(k));
		QCOMPARE(view->scene().steps.size(), k + 1);
		QVERIFY2(view->finish(), qPrintable(SceneStep::canWait(SceneStep::Kind(k)) ? view->state() : Scenes::kindName(SceneStep::Kind(k))));
		SceneStep s = view->scene().steps[k];
		s.wait = false;
		view->setStep(k, s);
		QVERIFY(view->finish());
		QVERIFY(!view->describe(s).isEmpty());
	}
	QVERIFY(Scene::fromJson(c, w.ucNotes().scenes()[c]) == view->scene());
	QVERIFY(!Scenes::changedByHand(w.usecode(), w.ucNotes(), view->scene()));
	QCOMPARE(misplaced(w.usecode(), view->scene()), QString());
	// Two undos a step, one for the scene: the file as it was.
	while (editor->undo()->canUndo())
		editor->undo()->undo();
	QVERIFY(w.usecode().file() == original);
	QVERIFY(w.ucNotes().empty());
	QCOMPARE(view->scene().classId, -1);

	// A small one. Its egg and a place, picked on the map.
	QCOMPARE(view->newScene(), c);
	QVERIFY(view->state().contains("egg"));
	const int devon = npcItem(w, 3, 2);
	MapView *map = window.mapView();
	window.goToItem(3, devon, false);
	QApplication::processEvents();
	const QPoint middle = map->rect().center();
	auto button = [&](const QString &text) -> QPushButton * {
		for (QPushButton *b : view->findChildren<QPushButton *>())
			if (b->text() == text && !b->isHidden())
				return b;
		return nullptr;
	};
	auto click = [&](const QString &text, QPoint at) {
		QPushButton *b = button(text);
		QVERIFY(b);
		b->click();
		QVERIFY(map->placing());
		QApplication::processEvents();
		QTest::mouseMove(map, at);
		QTest::mouseClick(map, Qt::LeftButton, Qt::NoModifier, at);
		QVERIFY(!map->placing());
	};
	const size_t items = w.map(3).items.size();
	click("Put Its Egg on the Map...", middle);
	QCOMPARE(w.map(3).items.size(), items + 1);
	QCOMPARE(int(w.map(3).items.back().quality), c - 1151);
	QCOMPARE(Scenes::eggs(w, c).size(), 1);
	QCOMPARE(view->state(), QStringLiteral("Ready to play."));
	view->addStep(SceneStep::Walk);
	SceneStep s = view->scene().steps[0];
	s.who = 2;
	view->setStep(0, s);
	click("Pick on the Map...", middle + QPoint(60, 40));
	QCOMPARE(w.map(3).items.size(), items + 1);	// a place, not an item
	QVERIFY(view->scene().steps[0].x != s.x || view->scene().steps[0].y != s.y);
	view->addStep(SceneStep::Say);
	QCOMPARE(view->scene().steps[1].who, 2);	// who acted last
	s = view->scene().steps[1];
	s.text = QStringLiteral("I say \"hello\" \\ and\nthat\u2019s all.");
	view->setStep(1, s);
	QVERIFY(w.usecode().record(c).contains("I say \"hello\" \\ and that's all."));
	QCOMPARE(view->state(), QStringLiteral("Ready to play."));
	view->addStep(SceneStep::FadeOut);
	QVERIFY(view->state().contains("black"));
	QCOMPARE(view->step(), 2);
	view->moveStep(-2);
	QCOMPARE(view->scene().steps[0].kind, SceneStep::FadeOut);
	view->addStep(SceneStep::FadeIn);
	QCOMPARE(view->state(), QStringLiteral("Ready to play."));
	if (qEnvironmentVariableIsSet("U8_SCENE_SHOT"))
	{
		window.findChild<QTabWidget *>()->setCurrentWidget(view);
		view->showScene(c, 2);
		QTest::qWait(300);
		window.grab().save(qEnvironmentVariable("U8_SCENE_SHOT"));
	}

	// Usecode with a mistake is told of by its step, changes nothing, and holds back the save.
	view->addStep(SceneStep::Code);
	const int bad = view->step();
	const QByteArray good = w.usecode().file();
	s = view->scene().steps[bad];
	s.text = QStringLiteral("playSFX(3);\nnonsense(1);");
	view->setStep(bad, s);
	QVERIFY(!view->finish());
	QVERIFY2(view->state().contains(QStringLiteral("Step %1:").arg(bad + 1)), qPrintable(view->state()));
	QVERIFY(w.usecode().file() == good);
	QVERIFY(!window.save());
	s.text = QStringLiteral("playSFX(3);\nif (flag[41]) {\n    playMusic(5);\n}");
	view->setStep(bad, s);
	QVERIFY(view->finish());
	// An animation the game halts on is refused.
	view->addStep(SceneStep::Animate);
	s = view->scene().steps[view->step()];
	s.a = 11;
	view->setStep(view->step(), s);
	QVERIFY(!view->finish());
	view->removeStep();
	QVERIFY(view->finish());
	QVERIFY(w.animations(1).contains(2) && w.animations(1).size() > 20 && w.animations(2000).isEmpty());

	// Started from another class: the call is still right after the scene changes, and holds the scene.
	const int key = DoorInfo::KeyShape;
	const QString text = Ucdecomp::classText(w.usecode().record(key), key, &w.usecode(), &error)
		+ QStringLiteral("\nroutine play {\n    long arg_6;\n    temp = spawn %1::0080(arg_6);\n}\n").arg(c);
	Uclink::Result r;
	QVector<Uclink::Problem> problems;
	QVERIFY2(Uclink::apply(w.usecode(), key, text, &r, &problems), qPrintable(problems.value(0).text));
	QVERIFY(editor->editUsecode(key, r.file, "Call the scene"));
	view->addStep(SceneStep::Wait);
	QVERIFY2(view->finish(), qPrintable(view->state()));
	QCOMPARE(w.usecode().eventOffset(c, 7), 0x80);
	view->deleteScene();
	QVERIFY(w.usecode().hasClass(c));
	// Changed in Source: told, until it is made again.
	QString changed = Ucdecomp::classText(w.usecode().record(c), c, &w.usecode(), &error);
	changed.replace("playMusic(5)", "playMusic(6)");
	QVERIFY(Uclink::apply(w.usecode(), c, changed, &r, &problems));
	QVERIFY(editor->editUsecode(c, r.file, "By hand"));
	QVERIFY(view->state().contains("Source"));
	editor->undo()->undo();
	QVERIFY(!view->state().contains("Source"));

	const Scene scene = view->scene();
	const QByteArray file = w.usecode().file();
	QVERIFY(window.save());
	World again;
	QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
	QVERIFY(again.usecode().file() == file);
	QVERIFY(Scene::fromJson(c, again.ucNotes().scenes()[c]) == scene);
	QVERIFY(!Scenes::changedByHand(again.usecode(), again.ucNotes(), scene));
	QCOMPARE(Scenes::eggs(again, c).size(), 1);
}

// Every class disassembles; KEY's look event names its keys with Item::bark, its use event spawns
// KEYRING's routine, and the Usecode tab lists the keys on the maps as KEY's items.
void Tests::usecodeListing()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const Usecode &u = w.usecode();
	int classes = 0;
	for (int k = 0; k < u.classCount(); k++)
		if (u.hasClass(k))
		{
			QVector<Ucode::Line> lines;
			QVERIFY2(Ucode::disassemble(u, k, &lines, &error), qPrintable(QStringLiteral("%1: %2").arg(k).arg(error)));
			QVERIFY(!lines.isEmpty());
			classes++;
		}
	QVERIFY(classes > 500);

	QVector<Ucode::Line> key;
	QVERIFY(Ucode::disassemble(u, DoorInfo::KeyShape, &key, &error));
	bool lookHead = false, bark = false, blank = false, spawnsKeyring = false;
	for (const Ucode::Line &l : key)
	{
		lookHead |= l.kind == Ucode::Line::Head && l.event == Ucode::EventLook;
		bark |= l.note.startsWith(QLatin1String("Item::bark"));
		blank |= l.note.contains(QLatin1String("key blank"));
		spawnsKeyring |= l.op == QLatin1String("spawn") && l.callClass == DoorInfo::KeyringShape;
	}
	QVERIFY(lookHead);
	QVERIFY(bark);
	QVERIFY(blank);
	QVERIFY(spawnsKeyring);
	bool calledByKey = false;
	for (const auto &c : Ucode::callers(u, DoorInfo::KeyringShape))
		calledByKey |= c.first == DoorInfo::KeyShape;
	QVERIFY(calledByKey);

	UsecodeView view;
	view.setWorld(&w);
	view.showClass(DoorInfo::KeyShape, Ucode::EventUse);
	QCOMPARE(view.currentClass(), int(DoorInfo::KeyShape));
	QVERIFY(view.listing()->toPlainText().contains(QLatin1String("event 1: use")));
	auto *items = view.findChild<QTreeWidget *>(QStringLiteral("users"));
	QVERIFY(items);
	QVERIFY(items->topLevelItemCount() > 0);
}

// Blocks end at branches and returns and start at their targets; every block but the first is
// reached from another; LOCKDOOR's area event reads flags (red arrows in) and the graph draws
// them. With U8EDIT_GRAPH_PNG set, the graph is saved there as an image.
void Tests::usecodeGraph()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const Usecode &u = w.usecode();
	int routines = 0;
	for (int k = 0; k < u.classCount(); k++)
	{
		if (!u.hasClass(k))
			continue;
		QVector<Ucode::Line> lines;
		QVERIFY(Ucode::disassemble(u, k, &lines, &error));
		for (int h = 0; h < lines.size(); h++)
		{
			if (lines[h].kind != Ucode::Line::Head)
				continue;
			const QVector<Ucode::Block> blocks = Ucode::flowGraph(lines, h);
			routines++;
			QVector<int> reached(blocks.size(), 0);
			for (int b = 0; b < blocks.size(); b++)
			{
				QVERIFY(blocks[b].first <= blocks[b].last);
				for (int x = blocks[b].first; x < blocks[b].last; x++)
				{
					const int op = lines[x].opcode;
					QVERIFY2(op != 0x51 && op != 0x52 && op != 0x50, qPrintable(QStringLiteral("%1:%2").arg(k).arg(lines[x].at, 0, 16)));
				}
				for (const Ucode::Edge &e : blocks[b].out)
				{
					QVERIFY(e.to >= 0 && e.to < blocks.size());
					reached[e.to]++;
				}
			}
			for (int b = 1; b < blocks.size(); b++)
				if (!reached[b])
				{
					// Code after a return that nothing jumps to (dead code) has no way in.
					const int prev = lines[blocks[b - 1].last].opcode;
					QVERIFY2(prev == 0x50 || prev == 0x52, qPrintable(QStringLiteral("class %1 block %2").arg(k).arg(blocks[b].offset, 0, 16)));
				}
		}
	}
	QVERIFY(routines > 1000);

	const int lockdoor = UsecodeEggClassBase + 59;
	QCOMPARE(u.className(lockdoor), QStringLiteral("LOCKDOOR"));
	QVector<Ucode::Line> lines;
	QVERIFY(Ucode::disassemble(u, lockdoor, &lines, &error));
	int head = -1;
	for (int h = 0; h < lines.size(); h++)
		if (lines[h].kind == Ucode::Line::Head && lines[h].event == 15)
			head = h;
	QVERIFY(head >= 0);
	UsecodeGraph graph;
	graph.resize(1200, 900);
	graph.showRoutine(&w, lockdoor, lines, head);
	QVERIFY(graph.blockCount() > 3);
	QVERIFY(graph.flagArrows(false) > 0);
	// TELPFLAG (1215) sets the places the recall item knows: green arrows out.
	QCOMPARE(u.className(1215), QStringLiteral("TELPFLAG"));
	QVector<Ucode::Line> telp;
	QVERIFY(Ucode::disassemble(u, 1215, &telp, &error));
	int writes = 0;
	for (int h = 0; h < telp.size(); h++)
		if (telp[h].kind == Ucode::Line::Head)
		{
			UsecodeGraph g;
			g.showRoutine(&w, 1215, telp, h);
			writes += g.flagArrows(true);
		}
	QVERIFY(writes > 0);
	const QString png = qEnvironmentVariable("U8EDIT_GRAPH_PNG");
	if (!png.isEmpty())
	{
		const QRectF r = graph.scene()->sceneRect();
		QImage img((r.size() * 0.7).toSize(), QImage::Format_ARGB32_Premultiplied);
		img.fill(QColor(14, 16, 20));
		QPainter p(&img);
		p.setRenderHint(QPainter::Antialiasing);
		p.setRenderHint(QPainter::TextAntialiasing);
		graph.scene()->render(&p, QRectF(QPointF(0, 0), img.size()), r);
		p.end();
		img.save(png);
	}
}

// A search of every map by a word: how long it takes, and the kind buttons leave items out.
void Tests::searchEveryMap()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	SearchPanel panel;
	panel.setWorld(&w);
	for (const char *query : {"door", "mushroom", "is:egg"})
	{
		QElapsedTimer t;
		t.start();
		panel.run(QString::fromLatin1(query));
		QTRY_VERIFY_WITH_TIMEOUT(!panel.searching(), 300000);
		qInfo("search \"%s\", every map: %d found in %lld ms", query, panel.found(), t.elapsed());
		QVERIFY(panel.found() > 0);
	}

	// Leaving the glob items out finds fewer: the glob eggs' floors are on most maps.
	panel.setKinds(ItemQuery::AllKinds);
	panel.run(QStringLiteral("floor"));
	QTRY_VERIFY_WITH_TIMEOUT(!panel.searching(), 300000);
	const int all = panel.found();
	QElapsedTimer t;
	t.start();
	panel.setKinds(ItemQuery::AllKinds & ~ItemQuery::Globs);
	QTRY_VERIFY_WITH_TIMEOUT(!panel.searching(), 300000);
	qInfo("search \"floor\": %d found, %d without globs (%lld ms)", all, panel.found(), t.elapsed());
	QVERIFY(panel.found() < all);
	panel.setKinds(ItemQuery::AllKinds);
	QTRY_VERIFY_WITH_TIMEOUT(!panel.searching(), 300000);
	QCOMPARE(panel.found(), all);
}

// The Items dock lists the open map's items, by kind and by the filter typed; a map item chosen
// on the map is the list's current row.
void Tests::levelItemList()
{
	MainWindow window;
	window.resize(1200, 800);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	QVERIFY(window.openMap(3));
	const World &w = *window.world();
	ItemList *list = window.itemList();
	list->setFilter(QString());
	list->setKinds(ItemQuery::AllKinds);
	const int all = list->rows();
	int onMap = 0;
	for (const MapItem &it : w.map(3).items)
		onMap += it.onMap();
	QCOMPARE(all, onMap);
	list->setKinds(ItemQuery::AllKinds & ~ItemQuery::Globs);
	QVERIFY(list->rows() < all);
	for (int r = 0; r < list->rows(); r++)
		QVERIFY(w.map(3).items[list->itemAt(r)].source != MapItem::Glob);
	list->setFilter(QStringLiteral("is:egg"));
	QVERIFY(list->rows() > 0);
	for (int r = 0; r < list->rows(); r++)
		QVERIFY(SearchPanel::matches(w, 3, list->itemAt(r), QStringLiteral("is:egg")));
	list->setFilter(QStringLiteral("shape:x"));
	list->setFilter(QString());
	list->setKinds(ItemQuery::AllKinds);
	QCOMPARE(list->rows(), all);
}

// A generic shape is placed as a block, one step to undo; the wheel raises what is placed.
void Tests::placingBlocks()
{
	MainWindow window;
	window.resize(1200, 800);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	QVERIFY(window.openMap(3));
	const World &w = *window.world();
	MapView *view = window.mapView();
	int floor = -1;
	for (int s = 1; s < w.shapes().count() && floor < 0; s++)
	{
		const TypeInfo &t = w.shapes().type(s);
		if (t.family == FamilyGeneric && t.fixed && t.xSize > 0 && t.ySize > 0 && w.shapes().frame(s, 0))
			floor = s;
	}
	QVERIFY(floor > 0);
	const QPoint at = view->rect().center();
	view->setPlaceBlock(QSize(3, 2));
	view->startPlacing(floor, 0);
	QTest::mouseMove(view, at);
	QVector<MapItem> block = view->placement();
	QCOMPARE(block.size(), 6);
	const int z = block.last().z;

	// One notch of the wheel: 8 higher.
	QWheelEvent up(QPointF(at), QPointF(view->mapToGlobal(at)), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier,
		Qt::NoScrollPhase, false);
	QApplication::sendEvent(view, &up);
	block = view->placement();
	QCOMPARE(int(block.last().z), std::min(250, z + 8));

	const size_t count = w.map(3).items.size();
	QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, at);
	QCOMPARE(w.map(3).items.size(), count + 6);
	const TypeInfo &t = w.shapes().type(floor);
	const MapItem &last = w.map(3).items[count + 5];
	QCOMPARE(int(last.x) - t.worldX() * 2, int(w.map(3).items[count].x));
	window.editor()->undo()->undo();
	for (size_t i = count; i < count + 6; i++)
		QVERIFY(w.map(3).items[i].deleted);

	// Shapes that are not generic go one at a time.
	view->startPlacing(115, 0);
	QTest::mouseMove(view, at);
	QCOMPARE(view->placement().size(), 1);
	QTest::keyClick(view, Qt::Key_Escape);
}

// TYPEFLAG.DAT reads and writes back byte for byte; a shape's size changed in the editor is saved,
// undone, and drawn as boxes by the collision view.
void Tests::shapeTypes()
{
	{
		World w;
		QString error;
		QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
		QFile f(find(find(data_, "STATIC"), "TYPEFLAG.DAT"));
		QVERIFY(f.open(QIODevice::ReadOnly));
		const QByteArray file = f.readAll();
		for (int s = 0; s * 8 + 8 <= file.size(); s++)
		{
			char out[8];
			TypeInfo::decode(file.constData() + s * 8).encode(out);
			QVERIFY2(memcmp(out, file.constData() + s * 8, 8) == 0, qPrintable(QStringLiteral("shape %1").arg(s)));
		}
		QCOMPARE(w.shapes().typeFile(), file);
	}

	MainWindow window;
	window.resize(1000, 700);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	QVERIFY(window.openMap(3));
	const World &w = *window.world();
	const int shape = 115;	// a barrel
	const TypeInfo before = w.shapes().type(shape);
	TypeInfo bigger = before;
	bigger.zSize = uint8_t(std::min(15, before.zSize + 2));
	bigger.solid = !before.solid;
	window.editor()->editShapeType(shape, bigger, QStringLiteral("test"));
	QCOMPARE(w.shapes().type(shape).zSize, bigger.zSize);
	QVERIFY(window.world()->pendingFiles().contains(QStringLiteral("STATIC/TYPEFLAG.DAT")));
	window.editor()->undo()->undo();
	QCOMPARE(w.shapes().type(shape).zSize, before.zSize);
	window.editor()->undo()->redo();
	QVERIFY(window.save());
	{
		World again;
		QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
		QCOMPARE(again.shapes().type(shape).zSize, bigger.zSize);
		QCOMPARE(again.shapes().type(shape).solid, bigger.solid);
	}
	window.editor()->undo()->undo();
	QVERIFY(window.save());

	// The collision view draws the boxes, not the pictures.
	MapView *view = window.mapView();
	view->setZoom(1);
	const QImage pictures = view->grabView();
	LayerOptions o = view->options();
	o.collision = true;
	view->setOptions(o);
	const QImage boxes = view->grabView();
	QVERIFY(pictures != boxes);
	o.collision = false;
	view->setOptions(o);
}

// A shape record parsed the way the game draws it (u8/skipdraw.cpp): each row's skips and runs
// count the width down to exactly 0, and no run is empty. Returns why not, or empty.
static QString strictParse(const QByteArray &record)
{
	const char *s = record.constData();
	const int frames = read16(s + 4);
	for (int i = 0; i < frames; i++)
	{
		const char *slot = s + 6 + i * 6;
		const uint32_t offset = read32(slot) & 0x3fffffff & ~0x80000000u;
		const int size = read16(slot + 4);
		if (offset + uint32_t(size) > uint32_t(record.size()) || uint8_t(slot[3]) != 0x80)
			return QStringLiteral("frame %1: bad slot").arg(i);
		const char *h = s + offset + 8;
		const int width = int16_t(read16(h + 2)), height = int16_t(read16(h + 4));
		const bool compressed = read16(h) & 1;
		for (int row = 0; row < height; row++)
		{
			const char *entry = h + 10 + row * 2;
			const uint8_t *p = reinterpret_cast<const uint8_t *>(entry + read16(entry));
			int ax = width;
			for (;;)
			{
				ax -= *p++;
				if (ax == 0)
					break;
				if (ax < 0)
					return QStringLiteral("frame %1 row %2: skips pass the width").arg(i).arg(row);
				int n = *p++;
				const bool fill = compressed && (n & 1);
				if (compressed)
					n >>= 1;
				if (n == 0)
					return QStringLiteral("frame %1 row %2: an empty run").arg(i).arg(row);
				p += fill ? 1 : n;
				ax -= n;
				if (ax == 0)
					break;
				if (ax < 0)
					return QStringLiteral("frame %1 row %2: runs pass the width").arg(i).arg(row);
			}
			if (reinterpret_cast<const char *>(p) > s + offset + size)
				return QStringLiteral("frame %1 row %2: reads past the frame").arg(i).arg(row);
		}
	}
	return QString();
}

static bool sameFrames(const QVector<Frame> &a, const QVector<Frame> &b, const Palette &palette, QString *why)
{
	if (a.size() != b.size())
	{
		*why = QStringLiteral("%1 frames, not %2").arg(b.size()).arg(a.size());
		return false;
	}
	for (int i = 0; i < a.size(); i++)
	{
		const Frame &x = a[i], &y = b[i];
		if (x.width != y.width || x.height != y.height || x.xoff != y.xoff || x.yoff != y.yoff)
		{
			*why = QStringLiteral("frame %1: size or hot spot").arg(i);
			return false;
		}
		for (size_t k = 0; k < x.opaque.size(); k++)
			if (x.opaque[k] != y.opaque[k] || (x.opaque[k] && palette.color(x.pixels[k]) != palette.color(y.pixels[k])))
			{
				*why = QStringLiteral("frame %1: pixel %2").arg(i).arg(k);
				return false;
			}
	}
	return true;
}

// Frames written back read as they were and parse as the game draws them; images exported and
// imported again into a new shape come back the same, and survive a save; the checks refuse
// what the game cannot draw.
void Tests::sprites()
{
	MainWindow window;
	window.resize(1000, 700);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	World &w = const_cast<World &>(*window.world());
	const Palette &palette = w.shapes().palette();

	// A spread of shapes: the Avatar's many frames, small and large items, a translucent one.
	QVector<int> shapes{1, 2, 3, 115, 330, 508, 795};
	for (int s = 1; s < 855 && shapes.size() < 24; s += 53)
		shapes << s;
	for (int s = 1; s < 855; s++)
		if (w.shapes().type(s).trans && w.shapes().frameCount(s) > 0)
		{
			shapes << s;
			break;
		}
	for (int s : shapes)
	{
		const QVector<Frame> before = w.shapes().frames(s);
		bool usable = !before.isEmpty();
		for (const Frame &f : before)
			usable &= f.width > 0 && f.width <= Sprites::MaxWidth && f.height <= Sprites::MaxHeight;
		if (!usable)
			continue;
		const QByteArray record = Sprites::encodeShape(s, before, &error);
		QVERIFY2(!record.isEmpty(), qPrintable(error));
		const QString parse = strictParse(record);
		QVERIFY2(parse.isEmpty(), qPrintable(QStringLiteral("shape %1: %2").arg(s).arg(parse)));
		QVERIFY2(w.setShapeFrames(s, before, &error), qPrintable(error));
		QString why;
		QVERIFY2(sameFrames(before, w.shapes().frames(s), palette, &why), qPrintable(QStringLiteral("shape %1: %2").arg(s).arg(why)));
	}

	// Export a barrel, import it into an unused shape, write it, and read it after saving.
	QTemporaryDir out;
	QVERIFY(out.isValid());
	const QVector<Frame> barrel = w.shapes().frames(115);
	{
		SpriteEditor exporter(w, window.editor(), 115, 0);
		QVERIFY2(exporter.exportImages(out.filePath("shape_115"), &error), qPrintable(error));
	}
	QStringList pngs;
	for (const QString &f : QDir(out.path()).entryList({"shape_115_f*.png"}, QDir::Files, QDir::Name))
		pngs << out.filePath(f);
	QCOMPARE(pngs.size(), barrel.size());
	const int target = Sprites::FirstFree;
	QCOMPARE(w.shapes().frameCount(target), 0);
	SpriteEditor importer(w, window.editor(), target, 0);
	QVERIFY2(importer.importImages(pngs, &error), qPrintable(error));
	QString why;
	QVERIFY2(sameFrames(barrel, importer.frames().mid(0, barrel.size()), palette, &why), qPrintable(why));
	if (qEnvironmentVariableIsSet("U8_SHOTS"))
	{
		importer.resize(1100, 680);
		importer.show();
		QTest::qWait(50);
		importer.grab().save(QDir(qEnvironmentVariable("U8_SHOTS")).filePath("sprite-editor.png"));
		ShapeTypeDialog properties(w, 115, 0);
		properties.show();
		QTest::qWait(50);
		properties.grab().save(QDir(qEnvironmentVariable("U8_SHOTS")).filePath("shape-properties.png"));
	}
	QVERIFY(importer.apply());
	QVERIFY2(sameFrames(barrel, w.shapes().frames(target).mid(0, barrel.size()), palette, &why), qPrintable(why));
	QVERIFY(w.pendingFiles().contains(QStringLiteral("STATIC/U8SHAPES.FLX")));
	QVERIFY(window.save());
	{
		World again;
		QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
		QVERIFY2(sameFrames(barrel, again.shapes().frames(target).mid(0, barrel.size()), palette, &why), qPrintable(why));
		QCOMPARE(again.shapes().frames(115).size(), barrel.size());
	}
	window.editor()->undo()->undo();
	QVERIFY(window.save());

	// What the game cannot draw is refused; what may look wrong is a warning.
	Frame wide = Sprites::blank(Sprites::MaxWidth + 1, 10, palette);
	QVERIFY(!Sprites::check(wide, w.shapes().type(115)).errors.isEmpty());
	QVERIFY(Sprites::encodeShape(115, {wide}).isEmpty());
	Frame empty = Sprites::blank(8, 8, palette);
	QVERIFY(!Sprites::check(empty, w.shapes().type(115)).warnings.isEmpty());
	QVERIFY(!Sprites::checkShape(1100, {barrel.first()}, w.shapes().type(115)).warnings.isEmpty());
	QVERIFY(!Sprites::checkShape(115, {}, w.shapes().type(115)).errors.isEmpty());
	// A long row of one colour, and a gap of 254 in a 255-wide frame, still parse.
	Frame stripes = Sprites::blank(255, 3, palette);
	for (int x = 0; x < 255; x++)
		stripes.opaque[x] = 1;
	stripes.opaque[255] = 1;
	stripes.opaque[2 * 255 + 254] = 1;
	QVERIFY(strictParse(Sprites::encodeShape(115, {stripes})).isEmpty());
}

// A glob egg broken apart: its items become items of their own where they were, the egg goes,
// and one undo brings it all back.
void Tests::breakApartGlob()
{
	MainWindow window;
	window.resize(1000, 700);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	QVERIFY(window.openMap(3));
	const World &w = *window.world();
	const auto &items = w.map(3).items;
	int egg = -1, count = 0;
	for (size_t i = 0; i < items.size() && egg < 0; i++)
	{
		if (items[i].deleted || items[i].source != MapItem::Fixed || w.shapes().type(items[i].shape).family != FamilyGlobEgg)
			continue;
		int n = 0;
		bool fixedOnly = true;
		for (const MapItem &g : items)
			if (!g.deleted && g.source == MapItem::Glob && g.parent == int(i))
			{
				n++;
				fixedOnly &= w.shapes().type(g.shape).fixed;
			}
		if (n > 3 && fixedOnly)
		{
			egg = int(i);
			count = n;
		}
	}
	QVERIFY(egg >= 0);
	QVector<QPair<int, int>> where;
	for (const MapItem &g : items)
		if (!g.deleted && g.source == MapItem::Glob && g.parent == egg)
			where << qMakePair(g.x * 256 + g.z, g.shape * 256 + g.frame);
	const size_t before = items.size();
	window.mapView()->select(egg);
	window.breakApartGlob(false);
	QVERIFY(items[egg].deleted);
	QCOMPARE(items.size(), before + size_t(count));
	QVector<QPair<int, int>> now;
	for (size_t i = before; i < items.size(); i++)
	{
		QCOMPARE(items[i].source, MapItem::Fixed);
		now << qMakePair(items[i].x * 256 + items[i].z, items[i].shape * 256 + items[i].frame);
	}
	std::sort(where.begin(), where.end());
	std::sort(now.begin(), now.end());
	QCOMPARE(now, where);
	// No glob items of that egg are left.
	for (const MapItem &g : items)
		QVERIFY(g.deleted || g.source != MapItem::Glob || g.parent != egg);
	window.editor()->undo()->undo();
	QVERIFY(!items[egg].deleted);
	for (size_t i = before; i < before + size_t(count); i++)
		QVERIFY(items[i].deleted);
	int back = 0;
	for (const MapItem &g : items)
		back += !g.deleted && g.source == MapItem::Glob && g.parent == egg;
	QCOMPARE(back, count);
}

// What a glob egg puts down, as a multiset of (x, y, z, shape, frame).
static QVector<QVector<int>> globItemsOf(const World &w, int map, int egg)
{
	QVector<QVector<int>> out;
	for (const MapItem &g : w.map(map).items)
		if (!g.deleted && g.source == MapItem::Glob && g.parent == egg)
			out << QVector<int>{g.x, g.y, g.z, g.shape, g.frame};
	std::sort(out.begin(), out.end());
	return out;
}

// Painting with globs on an empty map and over the game's own: a stroke, a rectangle, one of several by
// chance, another height, squares that have a glob replaced or left, a glob and height taken from the map,
// each stroke one step to undo, saved and read back. U8_PAINT_SHOT=<file.png> saves pictures of it.
void Tests::globPaint()
{
	MainWindow window;
	window.resize(1500, 900);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	const World &w = *window.world();
	MapView *view = window.mapView();
	GlobPicker *picker = window.globPicker();
	QUndoStack *undo = window.editor()->undo();
	const int map = w.freeMaps().first();
	QVERIFY(window.newMap(map, "Painted"));
	QVector<int> globs;	// what the game uses most
	picker->window()->show();
	auto *order = picker->findChild<QComboBox *>();
	QVERIFY(order);
	order->setCurrentIndex(order->findData(GlobModel::MostUsed));
	for (int i = 0; i < 4; i++)
		globs << picker->model()->globAt(i);
	const QString shot = qEnvironmentVariable("U8_PAINT_SHOT");
	auto save = [&](const QString &what) {
		if (!shot.isEmpty())
			window.grab().save(QString(shot).replace(QStringLiteral(".png"), what + QStringLiteral(".png")));
	};

	int height = 0;
	view->setZoom(0.5);
	view->centerOn(MapRender::toScreen(20.5 * 512, 20.5 * 512, 0));
	auto point = [&](double x, double y) {
		const QPointF s = MapRender::toScreen((x + 0.5) * 512, (y + 0.5) * 512, height) - view->center();
		return (s * view->zoom() + QPointF(view->width() / 2.0, view->height() / 2.0)).toPoint();
	};
	auto move = [&](QPoint at, Qt::KeyboardModifiers m, Qt::MouseButtons b) {
		QMouseEvent e(QEvent::MouseMove, QPointF(at), QPointF(view->mapToGlobal(at)), Qt::NoButton, b, m);
		QCoreApplication::sendEvent(view, &e);
	};
	auto drag = [&](QPoint from, QPoint to, Qt::KeyboardModifiers m) {
		move(from, m, Qt::NoButton);
		QTest::mousePress(view, Qt::LeftButton, m, from);
		move(to, m, Qt::LeftButton);
	};
	// The squares that have a glob egg, with its glob and height; every egg's items are there.
	auto painted = [&](int m) {
		QMap<QPair<int, int>, QPair<int, int>> out;
		const auto there = w.globEggsBySquare(m);
		for (const auto &eggs : there)
			for (int i : eggs)
			{
				const MapItem &it = w.map(m).items[i];
				out[{it.x >> 9, it.y >> 9}] = {it.quality, it.z};
			}
		return out;
	};
	auto *button = [&]() -> QPushButton * {
		for (auto *b : picker->findChildren<QPushButton *>())
			if (b->isCheckable())
				return b;
		return nullptr;
	}();
	QVERIFY(button);

	// A quick drag paints every square on its way, once each, as one step.
	picker->choose({globs[0]});
	QVERIFY(button->isEnabled());
	button->click();
	QVERIFY(view->painting() && button->isChecked());
	const int steps = undo->index();
	drag(point(18, 20), point(23, 20), Qt::NoModifier);
	QCOMPARE(view->stroke().size(), 6);
	QVERIFY(painted(map).isEmpty());
	save(QStringLiteral(".stroke"));
	QTest::mouseRelease(view, Qt::LeftButton, Qt::NoModifier, point(23, 20));
	QCOMPARE(undo->index(), steps + 1);
	auto now = painted(map);
	QCOMPARE(now.size(), 6);
	for (int x = 18; x <= 23; x++)
		QCOMPARE(now.value({x, 20}), qMakePair(globs[0], 0));
	for (const MapItem &it : w.map(map).items)
		if (it.source != MapItem::Glob)
		{
			QCOMPARE(it.x & 511, 511);
			QCOMPARE(it.y & 511, 511);
		}
	const int first = w.globEggsBySquare(map).value(World::squareOf(18 * 512, 20 * 512)).value(0, -1);
	QCOMPARE(int(globItemsOf(w, map, first).size()), int(w.globItems(globs[0], w.map(map).items[first]).size()));
	// The same again changes nothing.
	drag(point(18, 20), point(23, 20), Qt::NoModifier);
	QTest::mouseRelease(view, Qt::LeftButton, Qt::NoModifier, point(23, 20));
	QCOMPARE(undo->index(), steps + 1);

	// A rectangle, one of three globs in each square; made smaller again, what is left keeps its globs.
	picker->choose({globs[1], globs[2], globs[3]});
	drag(point(18, 18), point(23, 22), Qt::ShiftModifier);
	QCOMPARE(view->stroke().size(), 30);
	const MapItem corner = view->stroke().first();
	move(point(21, 21), Qt::ShiftModifier, Qt::LeftButton);
	QCOMPARE(view->stroke().size(), 16);
	QCOMPARE(view->stroke().first().quality, corner.quality);
	move(point(23, 22), Qt::ShiftModifier, Qt::LeftButton);
	const QVector<MapItem> wanted = view->stroke();
	QTest::mouseRelease(view, Qt::LeftButton, Qt::ShiftModifier, point(23, 22));
	QCOMPARE(undo->index(), steps + 2);
	now = painted(map);
	QCOMPARE(now.size(), 30);	// the six there got new globs, no second egg
	QSet<int> used;
	for (const MapItem &egg : wanted)
	{
		QCOMPARE(now.value({egg.x >> 9, egg.y >> 9}).first, int(egg.quality));
		QVERIFY(globs.indexOf(egg.quality) >= 1);
		used << egg.quality;
	}
	QVERIFY(used.size() > 1);
	int eggs = 0;
	for (const MapItem &it : w.map(map).items)
		eggs += it.source != MapItem::Glob && it.onMap();
	QCOMPARE(eggs, 30);
	save(QStringLiteral(".rectangle"));
	undo->undo();
	QCOMPARE(painted(map).size(), 6);
	QCOMPARE(painted(map).value({18, 20}).first, globs[0]);
	undo->redo();
	QCOMPARE(painted(map), now);

	// Only empty squares, higher up: the wheel sets the height.
	picker->choose({globs[0]});
	picker->setPaintReplaces(false);
	QWheelEvent wheel(QPointF(point(20, 20)), QPointF(view->mapToGlobal(point(20, 20))), QPoint(), QPoint(0, 120), Qt::NoButton,
		Qt::NoModifier, Qt::NoScrollPhase, false);
	for (int i = 0; i < 3; i++)
		QCoreApplication::sendEvent(view, &wheel);
	height = 24;
	QCOMPARE(view->paintHeight(), 24);
	QCOMPARE(picker->paintHeight(), 24);
	drag(point(22, 19), point(25, 19), Qt::NoModifier);
	QTest::mouseRelease(view, Qt::LeftButton, Qt::NoModifier, point(25, 19));
	QCOMPARE(painted(map).size(), 32);
	QCOMPARE(painted(map).value({25, 19}), qMakePair(globs[0], 24));
	QCOMPARE(painted(map).value({23, 19}), now.value({23, 19}));

	// Escape and the right button drop a stroke, and painting only when there is none.
	drag(point(18, 25), point(20, 25), Qt::NoModifier);
	QTest::keyClick(view, Qt::Key_Escape);
	QTest::mouseRelease(view, Qt::LeftButton, Qt::NoModifier, point(20, 25));
	QCOMPARE(painted(map).size(), 32);
	QVERIFY(view->painting());

	// Ctrl+click takes the glob and height from the map.
	picker->setPaintHeight(0);
	height = 0;
	picker->choose({globs[1], globs[2]});
	QTest::mouseClick(view, Qt::LeftButton, Qt::ControlModifier, point(19, 21));
	QCOMPARE(picker->globs(), QVector<int>{now.value({19, 21}).first});
	QCOMPARE(picker->paintHeight(), 0);
	QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, point(19, 25));
	QCOMPARE(painted(map).value({19, 25}), now.value({19, 21}));

	// Those chosen stay chosen when the list is made again after an edit.
	picker->choose({globs[1], globs[2]});
	picker->changed();
	QTest::qWait(400);
	QCOMPARE(picker->globs().size(), 2);
	// Placing something else ends it.
	view->startPlacing(1, 0);
	QVERIFY(!view->painting() && !button->isChecked());
	view->stopPlacing();

	// Over a map of the game's: the egg there is changed, not another put beside it. The whole map at once.
	QVERIFY(window.openMap(3));
	const auto before = painted(3);
	picker->setPaintReplaces(true);
	picker->choose({globs[0]});
	// Painting begins at the height most of its globs have.
	QMap<int, int> heights;
	for (const auto &b : before)
		heights[b.second]++;
	QVERIFY(picker->paintHeight() == 0);
	button->click();
	for (int n : heights)
		QVERIFY(n <= heights.value(picker->paintHeight()));
	picker->setPaintHeight(0);
	view->setZoom(1.0 / 16);
	view->centerOn(MapRender::toScreen(32 * 512, 32 * 512, 0));
	QElapsedTimer timer;
	timer.start();
	drag(point(0, 0), point(63, 63), Qt::ShiftModifier);
	QCOMPARE(view->stroke().size(), 4096);
	QTest::mouseRelease(view, Qt::LeftButton, Qt::ShiftModifier, point(63, 63));
	qInfo("the whole map painted in %d ms", int(timer.elapsed()));
	QCOMPARE(painted(3).size(), 4096);
	timer.start();
	undo->undo();
	qInfo("and undone in %d ms", int(timer.elapsed()));
	QCOMPARE(painted(3), before);
	QTest::mouseClick(view, Qt::RightButton, Qt::NoModifier, point(30, 30));
	QVERIFY(!view->painting() && !button->isChecked());

	// Saved, and read back by another.
	const auto last = painted(map);
	QVERIFY(window.save());
	World again;
	QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
	int same = 0;
	for (const MapItem &it : again.map(map).items)
		if (it.source != MapItem::Glob)
			same += last.value({it.x >> 9, it.y >> 9}) == qMakePair(int(it.quality), int(it.z));
	QCOMPARE(same, last.size());
	QCOMPARE(again.globEggsBySquare(3).size(), before.size());
}

// What goes beside what, learnt from the maps: how well it answers for squares of the game's own; the brush that
// fits the neighbours; the suggestions under the pointer and as pictures; an egg given one, with its height.
// U8_FIT_SHOT=<file.png> saves pictures of them.
void Tests::globFit()
{
	MainWindow window;
	window.resize(1500, 900);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	const World &w = *window.world();
	MapView *view = window.mapView();
	GlobPicker *picker = window.globPicker();
	QUndoStack *undo = window.editor()->undo();
	const QString shot = qEnvironmentVariable("U8_FIT_SHOT");
	auto save = [&](QWidget *of, const QString &what) {
		if (!shot.isEmpty())
			of->grab().save(QString(shot).replace(QStringLiteral(".png"), what + QStringLiteral(".png")));
	};

	// Each square of map 4 with four neighbours, asked for: it was learnt from too, so it has to be among the
	// answers, at its height; and mostly near the top.
	GlobFit fit;
	QElapsedTimer timer;
	timer.start();
	fit.learn(w);
	qInfo("learnt in %d ms", int(timer.elapsed()));
	const auto town = GlobFit::placed(w, 4);
	int asked = 0, near = 0;
	for (auto i = town.cbegin(); i != town.cend(); ++i)
	{
		const GlobFit::Sides sides = GlobFit::around(town, i.key());
		if (GlobFit::count(sides) < 4 || w.globRecord(i->glob).size() <= 2)
			continue;
		const auto all = fit.fits(sides);
		int at = -1;
		for (int n = 0; n < all.size() && at < 0; n++)
			if (all[n].glob == i->glob && all[n].height == i->height)
				at = n;
		QVERIFY(at >= 0);
		QCOMPARE(all[at].sides, 4);
		asked++;
		near += at < 5;
	}
	QVERIFY(asked > 300);
	QVERIFY2(near > asked * 9 / 10, qPrintable(QStringLiteral("%1 of %2").arg(near).arg(asked)));
	QVERIFY(fit.fits(GlobFit::Sides()).isEmpty());
	QCOMPARE(fit.pick(GlobFit::Sides()).glob, -1);

	// An empty map, begun with a glob of grass and filled by the brush: what lies side by side does in the
	// game's maps too, nearly everywhere.
	const int map = w.freeMaps().first();
	QVERIFY(window.newMap(map, "Fitted"));
	int grass = -1;
	QHash<int, int> count;
	for (const auto &p : GlobFit::placed(w, 3))
		if (++count[p.glob] > count.value(grass) && !w.globItems(p.glob, MapItem()).isEmpty()
			&& w.usecode().className(w.globItems(p.glob, MapItem()).first().shape).contains(QStringLiteral("GRASS"), Qt::CaseInsensitive))
			grass = p.glob;
	if (grass < 0)
		grass = 1;
	picker->window()->show();
	picker->choose({grass});
	picker->setPaintFits(true);
	picker->setPaintHeight(48);
	emit picker->paintRequested(true);
	QVERIFY(view->painting() && view->fitting());
	view->setZoom(0.35);
	const int height = 48;
	view->centerOn(MapRender::toScreen(20.5 * 512, 20.5 * 512, height));
	auto point = [&](double x, double y) {
		const QPointF s = MapRender::toScreen((x + 0.5) * 512, (y + 0.5) * 512, height) - view->center();
		return (s * view->zoom() + QPointF(view->width() / 2.0, view->height() / 2.0)).toPoint();
	};
	auto move = [&](QPoint at, Qt::KeyboardModifiers m, Qt::MouseButtons b) {
		QMouseEvent e(QEvent::MouseMove, QPointF(at), QPointF(view->mapToGlobal(at)), Qt::NoButton, b, m);
		QCoreApplication::sendEvent(view, &e);
	};
	move(point(16, 16), Qt::NoModifier, Qt::NoButton);
	QTest::mousePress(view, Qt::LeftButton, Qt::ShiftModifier, point(16, 16));
	timer.start();
	move(point(25, 25), Qt::ShiftModifier, Qt::LeftButton);
	qInfo("100 squares fitted in %d ms", int(timer.elapsed()));
	QTest::mouseRelease(view, Qt::LeftButton, Qt::ShiftModifier, point(25, 25));
	auto now = GlobFit::placed(w, map);
	QCOMPARE(now.size(), 100);
	QCOMPARE(now.value(World::squareOf(16 * 512, 16 * 512)).glob, grass);
	auto joined = [&](int square) {	// how many of its neighbours it is known beside
		const auto sides = GlobFit::around(now, square);
		return qMakePair(fit.met(sides, now.value(square)), GlobFit::count(sides));
	};
	int met = 0, all = 0;
	for (auto i = now.cbegin(); i != now.cend(); ++i)
	{
		met += joined(i.key()).first;
		all += joined(i.key()).second;
	}
	qInfo("%d of %d sides are as in the game's maps", met, all);
	QCOMPARE(all, 360);
	// Chance decides, but of 18 fillings 14 met everywhere and the worst at 344.
	QVERIFY(met > all * 85 / 100);
	QCoreApplication::processEvents();
	save(&window, QStringLiteral(".brush"));

	// ] and [ go through the suggestions in the square under the pointer; a click paints the one shown.
	move(point(20, 20), Qt::NoModifier, Qt::NoButton);
	const int square = World::squareOf(20 * 512, 20 * 512);
	const auto offers = fit.fits(GlobFit::around(now, square));
	QVERIFY(offers.size() >= 3);
	QTest::keyClick(view, Qt::Key_BracketRight);
	const MapItem one = view->placement().value(0);
	QVERIFY(one.quality != now.value(square).glob || one.z != now.value(square).height);
	QTest::keyClick(view, Qt::Key_BracketRight);
	const MapItem two = view->placement().value(0);
	QVERIFY(one.quality != two.quality || one.z != two.z);
	QTest::keyClick(view, Qt::Key_BracketLeft);
	QCOMPARE(view->placement().value(0).quality, one.quality);
	const int steps = undo->index();
	QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, point(20, 20));
	QCOMPARE(undo->index(), steps + 1);
	QCOMPARE(GlobFit::placed(w, map).value(square).glob, int(one.quality));
	QCOMPARE(GlobFit::placed(w, map).value(square).height, int(one.z));

	// Of several chosen, the brush keeps to those.
	const auto another = std::find_if(offers.begin(), offers.end(), [&](const auto &c) { return c.glob != grass; });
	QVERIFY(another != offers.end());
	picker->choose({grass, another->glob});
	move(point(16, 27), Qt::NoModifier, Qt::NoButton);
	QTest::mousePress(view, Qt::LeftButton, Qt::NoModifier, point(16, 27));
	move(point(25, 27), Qt::NoModifier, Qt::LeftButton);
	QCOMPARE(view->stroke().size(), 10);
	for (const MapItem &egg : view->stroke())
		QVERIFY(egg.quality == grass || egg.quality == another->glob);
	QTest::keyClick(view, Qt::Key_Escape);
	QTest::mouseRelease(view, Qt::LeftButton, Qt::NoModifier, point(25, 27));

	// A whole map at once stays quick enough to drag.
	picker->choose({grass});
	const qreal zoom = view->zoom();
	const QPointF center = view->center();
	view->setZoom(1.0 / 16);
	view->centerOn(MapRender::toScreen(32 * 512, 32 * 512, height));
	QTest::mousePress(view, Qt::LeftButton, Qt::ShiftModifier, point(0, 0));
	timer.start();
	move(point(63, 63), Qt::ShiftModifier, Qt::LeftButton);
	const int filled = int(timer.elapsed());
	timer.start();
	move(point(62, 63), Qt::ShiftModifier, Qt::LeftButton);
	qInfo("4096 squares fitted in %d ms, the next move %d ms", filled, int(timer.elapsed()));
	QCOMPARE(view->stroke().size(), 4032);
	QTest::keyClick(view, Qt::Key_Escape);
	QTest::mouseRelease(view, Qt::LeftButton, Qt::ShiftModifier, point(62, 63));
	view->setZoom(zoom);
	view->centerOn(center);

	// F lists them as pictures, the best first; choosing one sets its height.
	move(point(21, 21), Qt::NoModifier, Qt::NoButton);
	now = GlobFit::placed(w, map);
	QTest::keyClick(view, Qt::Key_F);
	const auto listed = fit.fits(GlobFit::around(now, World::squareOf(21 * 512, 21 * 512)));
	QVERIFY(picker->model()->rowCount() > 0 && picker->model()->rowCount() <= listed.size());
	QCOMPARE(picker->model()->globAt(0), listed[0].glob);
	QCOMPARE(picker->fitHeight(listed[0].glob), listed[0].height);
	picker->setPaintHeight(200);
	auto *list = picker->findChild<QListView *>();
	QVERIFY(list);
	QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, list->visualRect(picker->model()->index(0, 0)).center());
	QCOMPARE(picker->globs(), QVector<int>{listed[0].glob});
	QCOMPARE(picker->paintHeight(), listed[0].height);
	QTest::qWait(100);
	save(picker, QStringLiteral(".list"));
	view->stopPlacing();

	// The selected egg's square is listed when an egg is selected, and what it is given comes at its height.
	QVERIFY(window.openMap(4));
	int egg = -1;
	const auto eggs = w.globEggsBySquare(4);
	for (auto i = eggs.cbegin(); i != eggs.cend() && egg < 0; ++i)
	{
		const auto fits = fit.fits(GlobFit::around(town, i.key()));
		if (fits.size() > 1 && fits[0].glob != town.value(i.key()).glob)
			egg = i.value().first();
	}
	QVERIFY(egg >= 0);
	view->select(egg);
	picker->window()->show();
	QTest::qWait(400);
	const MapItem was = w.map(4).items[egg];
	const auto fits = fit.fits(GlobFit::around(town, World::squareOf(was.x, was.y)));
	QCOMPARE(picker->model()->globAt(0), fits[0].glob);
	emit picker->useRequested(fits[0].glob);
	QCOMPARE(int(w.map(4).items[egg].quality), fits[0].glob);
	QCOMPARE(int(w.map(4).items[egg].z), fits[0].height);
	undo->undo();
	QVERIFY(w.map(4).items[egg].sameRecord(was));
}

// The Glob Editor tab: a new glob filled by mouse, its items moved, copied, changed and deleted,
// placed on the map, a shared glob changed at every egg or copied for one, what a glob cannot keep
// refused, all undone, and saved. U8_GLOBEDIT_SHOT=<file> saves a picture of the window.
void Tests::globEditor()
{
	MainWindow window;
	window.resize(1500, 900);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	QVERIFY(window.openMap(3));
	const World &w = *window.world();
	const auto &items = w.map(3).items;
	GlobEditor *tab = window.globEditor();
	GlobCanvas *canvas = tab->canvas();
	QUndoStack *undo = window.editor()->undo();

	// A new one is empty and nobody's.
	window.editGlob(-1);
	const int fresh = tab->glob();
	QVERIFY(fresh > 0 && !w.globsInUse().contains(fresh) && w.globItems(fresh, MapItem()).isEmpty());
	QVERIFY(canvas->isVisible());
	QCOMPARE(undo->count(), 0);

	// Floors put down as a block, and one thing on them.
	int floor = -1, thing = -1, container = -1;
	for (int s = 1; s < w.shapes().count(); s++)
	{
		const TypeInfo &t = w.shapes().type(s);
		if (!w.shapes().frame(s, 0))
			continue;
		if (floor < 0 && t.family == FamilyGeneric && t.fixed && t.xSize == 4 && t.ySize == 4 && t.zSize == 0)
			floor = s;
		if (thing < 0 && t.family == FamilyGeneric && t.zSize >= 2 && t.xSize == 1 && t.ySize == 1 && w.shapes().frame(s, 1))
			thing = s;
		if (container < 0 && t.family == FamilyContainer)
			container = s;
	}
	QVERIFY(floor > 0 && thing > 0 && container > 0);
	canvas->setPlaceBlock(QSize(2, 2));
	canvas->setSnap(32);
	window.placeShape(floor, 0);
	QVERIFY(canvas->placing());
	QTest::mouseMove(canvas, canvas->widgetAt(300, 300, 0));
	QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, canvas->widgetAt(383, 383, 0));
	QCOMPARE(canvas->items().size(), 4);
	QCOMPARE(canvas->selection().size(), 4);
	QCOMPARE(int(canvas->items().last().x), 383);
	QCOMPARE(int(canvas->items().first().x), 383 - 128);
	QCOMPARE(w.globItems(fresh, MapItem()).size(), 4);
	QTest::keyClick(canvas, Qt::Key_Escape);
	QVERIFY(!canvas->placing());
	window.placeShape(thing, 0);
	QTest::mouseClick(canvas, Qt::LeftButton, Qt::NoModifier, canvas->widgetAt(351, 351, 0));
	QTest::keyClick(canvas, Qt::Key_Escape);
	QCOMPARE(canvas->items().size(), 5);
	QCOMPARE(canvas->selection(), QVector<int>{4});
	QCOMPARE(int(canvas->items()[4].z), 0);

	// Keys move it, no further than the region; the frame turns; a copy; gone.
	const MapItem at = canvas->items()[4];
	QTest::keyClick(canvas, Qt::Key_Right);
	QCOMPARE(int(canvas->items()[4].x), at.x + 32);
	QTest::keyClick(canvas, Qt::Key_PageUp);
	QCOMPARE(int(canvas->items()[4].z), 8);
	for (int i = 0; i < 20; i++)
		QTest::keyClick(canvas, Qt::Key_Right);
	QCOMPARE(int(canvas->items()[4].x), 511);
	QTest::keyClick(canvas, Qt::Key_BracketRight);
	QCOMPARE(int(canvas->items()[4].frame), 1);
	QTest::keyClick(canvas, Qt::Key_D, Qt::ControlModifier);
	QCOMPARE(canvas->items().size(), 6);
	QCOMPARE(int(canvas->items()[5].x), 511 - 32);
	QTest::keyClick(canvas, Qt::Key_Delete);
	QCOMPARE(canvas->items().size(), 5);

	// A drag moves what is under the pointer, as one step.
	const int steps = undo->count();
	canvas->setSelection({4});
	const MapItem was = canvas->items()[4];
	const Frame *frame = w.shapes().frame(was.shape, was.frame);
	QPoint grip;
	for (int y = 0; y < frame->height && grip.isNull(); y++)
		for (int x = 0; x < frame->width && grip.isNull(); x++)
			if (frame->hit(x + frame->left(false), y + frame->top(), false))
				grip = QPoint(x + frame->left(false), y + frame->top());
	const QPoint from = canvas->widgetAt(was.x, was.y, was.z);
	const qreal zoom = (canvas->widgetAt(512, 0, 0).x() - canvas->widgetAt(0, 0, 0).x()) / 128.0;
	const QPoint hold = from + (QPointF(grip) * zoom + QPointF(zoom, zoom) / 2).toPoint();
	const QPoint to = hold + canvas->widgetAt(was.x - 128, was.y, was.z) - from;
	QTest::mousePress(canvas, Qt::LeftButton, Qt::NoModifier, hold);
	QTest::mouseMove(canvas, (hold + to) / 2);
	QTest::mouseMove(canvas, to);
	QTest::mouseRelease(canvas, Qt::LeftButton, Qt::NoModifier, to);
	QCOMPARE(int(canvas->items()[4].x), was.x - 128);
	QCOMPARE(int(canvas->items()[4].y), int(was.y));
	QCOMPARE(undo->count(), steps + 1);
	if (const QString shot = qEnvironmentVariable("U8_GLOBEDIT_SHOT"); !shot.isEmpty())
		QVERIFY(window.grab().save(shot));

	// Eggs and containers do not go in.
	for (int bad : {w.globEggShape(), container})
	{
		QVector<MapItem> more = canvas->items();
		MapItem it;
		it.shape = uint16_t(bad);
		it.x = it.y = 1;
		more << it;
		QVERIFY(!window.editor()->editGlob(fresh, more, QString()));
	}
	QCOMPARE(w.globItems(fresh, MapItem()).size(), 5);

	// On the map: the egg puts down what was made, and what is changed later.
	emit tab->placeRequested(fresh);
	MapView *view = window.mapView();
	const QPoint middle = view->rect().center();
	QTest::mouseMove(view, middle + QPoint(3, 3));
	const size_t before = items.size();
	QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, middle);
	QTest::keyClick(view, Qt::Key_Escape);
	int egg = -1;
	for (size_t i = before; i < items.size() && egg < 0; i++)
		if (items[i].source != MapItem::Glob)
			egg = int(i);
	QVERIFY(egg >= 0);
	QCOMPARE(globItemsOf(w, 3, egg).size(), 5);
	window.editGlob(fresh, 0);
	QCOMPARE(canvas->selection(), QVector<int>{0});
	canvas->deleteSelected();
	QCOMPARE(globItemsOf(w, 3, egg).size(), 4);

	// A glob many eggs share: changed at each, or copied for one.
	const QHash<int, int> uses = w.globUses();
	int busiest = 1, shared = 0;
	for (auto u = uses.cbegin(); u != uses.cend(); ++u)
		if (u.key() > 0 && u.value() > uses.value(busiest))
			busiest = u.key();
	QHash<int, int> here;
	for (const MapItem &it : items)
		if (it.onMap() && it.source != MapItem::Glob && it.quality > 0 && w.shapes().type(it.shape).family == FamilyGlobEgg &&
			++here[it.quality] > here.value(shared))
			shared = it.quality;
	QElapsedTimer timer;
	window.editGlob(busiest);
	canvas->setSelection({0});
	timer.start();
	canvas->deleteSelected();
	qInfo("glob %d, put down by %d eggs, changed in %lld ms", busiest, uses.value(busiest), timer.elapsed());
	undo->undo();
	QVector<int> eggs;
	for (size_t i = 0; i < items.size(); i++)
		if (items[i].onMap() && items[i].source != MapItem::Glob && items[i].quality == shared &&
			w.shapes().type(items[i].shape).family == FamilyGlobEgg)
			eggs << int(i);
	QVERIFY(eggs.size() > 1);
	const int count = int(w.globItems(shared, MapItem()).size());
	const size_t places = items.size();
	window.editGlob(shared);
	canvas->setSelection({0});
	canvas->deleteSelected();
	QCOMPARE(globItemsOf(w, 3, eggs[0]).size(), count - 1);
	QCOMPARE(globItemsOf(w, 3, eggs[1]).size(), count - 1);
	undo->undo();
	QCOMPARE(globItemsOf(w, 3, eggs[1]).size(), count);
	QCOMPARE(items.size(), places);		// the same places, used again
	view->select(eggs[0]);
	const QByteArray record = w.globRecord(shared);
	emit tab->copyForEggRequested();
	const int own = tab->glob();
	QVERIFY(own != shared);
	QCOMPARE(int(items[eggs[0]].quality), own);
	QCOMPARE(w.globRecord(own), record);
	canvas->setSelection({0});
	canvas->deleteSelected();
	QCOMPARE(globItemsOf(w, 3, eggs[0]).size(), count - 1);
	QCOMPARE(globItemsOf(w, 3, eggs[1]).size(), count);

	// Saved and read again; then all of it undone.
	const QByteArray made = w.globRecord(fresh);
	const QVector<QVector<int>> down = globItemsOf(w, 3, egg);
	QVERIFY(window.save());
	{
		World again;
		QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
		QCOMPARE(again.globCount(), w.globCount());
		QCOMPARE(again.globRecord(fresh), made);
		QCOMPARE(again.globRecord(own), w.globRecord(own));
		QCOMPARE(again.globRecord(shared), record);
		int found = -1;
		const auto &a = again.map(3).items;
		for (size_t i = 0; i < a.size(); i++)
			if (a[i].onMap() && a[i].source == MapItem::Fixed && a[i].quality == fresh &&
				again.shapes().type(a[i].shape).family == FamilyGlobEgg)
				found = int(i);
		QVERIFY(found >= 0);
		QCOMPARE(globItemsOf(again, 3, found), down);
	}
	QCOMPARE(down.size(), 4);
	while (undo->canUndo())
		undo->undo();
	QVERIFY(w.globRecord(fresh).size() <= 2 && w.globRecord(own).size() <= 2);
	QCOMPARE(w.globRecord(shared), record);
	QVERIFY(items[egg].deleted);
	while (undo->canRedo())
		undo->redo();
	QCOMPARE(w.globRecord(fresh), made);
	QCOMPARE(globItemsOf(w, 3, egg), down);
	// The window goes with changes not saved, as when they are discarded.
	undo->undo();
	QVERIFY(!undo->isClean() && w.dirty());
}

// The globs as pictures, placed and given to an egg; the border around each glob egg; the player's
// view. U8_GLOB_SHOT=<file> saves pictures (file, and file with .picker before its ending).
void Tests::globViews()
{
	MainWindow window;
	window.resize(1500, 900);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	QVERIFY(window.openMap(3));
	const World &w = *window.world();
	const auto &items = w.map(3).items;
	MapView *view = window.mapView();
	GlobPicker *picker = window.globPicker();

	// Every glob that holds something is listed, but 0, which the game takes for none.
	for (int i = 0; i < window.tabs()->count(); i++)
		if (window.tabs()->tabText(i) == "Globs")
			window.tabs()->setCurrentIndex(i);
	int full = 0, busiest = 0;
	const QHash<int, int> uses = w.globUses();
	for (int g = 1; g < w.globCount(); g++)
		full += w.globRecord(g).size() > 2;
	for (auto u = uses.cbegin(); u != uses.cend(); ++u)
		if (u.key() > 0 && u.value() > uses.value(busiest))
			busiest = u.key();
	QCOMPARE(picker->model()->rowCount(), full);
	QVERIFY(w.globItems(0, MapItem()).isEmpty());
	picker->setFilter(QString::number(busiest));
	QCOMPARE(picker->model()->rowCount(), 1);
	QCOMPARE(picker->model()->globAt(0), busiest);
	const int shape = w.globItems(busiest, MapItem()).first().shape;
	picker->setFilter(QStringLiteral("shape:%1").arg(shape));
	QVERIFY(picker->model()->rowOf(busiest) >= 0 && picker->model()->rowCount() < full);
	// showGlob clears a filter that hides the glob.
	picker->setFilter(QStringLiteral("nothing has this name"));
	QCOMPARE(picker->model()->rowCount(), 0);
	picker->showGlob(busiest);
	QCOMPARE(picker->glob(), busiest);
	const QImage picture = MapRender::picture(w.shapes(), w.globItems(busiest, MapItem()), QSize(128, 128));
	QSet<QRgb> colors;
	for (int y = 0; y < 128; y++)
		for (int x = 0; x < 128; x++)
			colors << picture.pixel(x, y);
	QVERIFY(colors.size() > 5);

	// Placed: the egg has the glob and puts its items down; undo takes both away.
	view->setZoom(1);
	emit picker->placeRequested(busiest);
	const QPoint at = view->rect().center();
	QTest::mouseMove(view, at + QPoint(3, 3));
	QTest::mouseMove(view, at);
	QCOMPARE(view->placement().size(), 1);
	QCOMPARE(int(view->placement().first().quality), busiest);
	const QImage ghost = view->grabView();
	if (const QString shot = qEnvironmentVariable("U8_GLOB_SHOT"); !shot.isEmpty())
		QVERIFY(ghost.save(QString(shot).replace(QStringLiteral(".png"), QStringLiteral(".placing.png"))));
	const size_t before = items.size();
	QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, at);
	QTest::keyClick(view, Qt::Key_Escape);
	int egg = -1;
	for (size_t i = before; i < items.size() && egg < 0; i++)
		if (items[i].source != MapItem::Glob)
			egg = int(i);
	QVERIFY(egg >= 0);
	QCOMPARE(int(items[egg].quality), busiest);
	QCOMPARE(int(globItemsOf(w, 3, egg).size()), int(w.globItems(busiest, items[egg]).size()));

	// Given to an egg, also with one of the items it put down selected.
	int other = -1;
	for (int i = 0; i < picker->model()->rowCount() && other < 0; i++)
		if (picker->model()->globAt(i) != busiest)
			other = picker->model()->globAt(i);
	int part = -1;
	for (size_t i = 0; i < items.size() && part < 0; i++)
		if (!items[i].deleted && items[i].source == MapItem::Glob && items[i].parent == egg)
			part = int(i);
	QVERIFY(other > 0 && part >= 0);
	view->select(part);
	emit picker->useRequested(other);
	QCOMPARE(int(items[egg].quality), other);
	QCOMPARE(int(globItemsOf(w, 3, egg).size()), int(w.globItems(other, items[egg]).size()));
	window.editor()->undo()->undo();
	QCOMPARE(int(items[egg].quality), busiest);
	window.editor()->undo()->undo();
	QVERIFY(items[egg].deleted && globItemsOf(w, 3, egg).isEmpty());

	// Each egg has a border, and all it puts down stands inside.
	MapRender r;
	r.build(w, 3);
	int eggs = 0;
	for (size_t i = 0; i < items.size(); i++)
	{
		const bool isEgg = items[i].onMap() && items[i].source != MapItem::Glob &&
			w.shapes().type(items[i].shape).family == FamilyGlobEgg;
		if (!isEgg)
			continue;
		eggs++;
		QVERIFY(r.globBorder(int(i)).size() >= 2);
	}
	QVERIFY(eggs > 100);
	QHash<int, QRectF> boxes;
	for (const auto &e : r.entries())
		if (items[e.item].source == MapItem::Glob)
		{
			const int owner = items[e.item].parent;
			if (!boxes.contains(owner))
				boxes[owner] = r.globBorder(owner).boundingRect().adjusted(-0.01, -0.01, 0.01, 0.01);
			QVERIFY(boxes[owner].contains(QPointF(e.sx, e.sy)));
			QVERIFY(boxes[owner].contains(QPointF(e.sx - e.xd, e.sy - e.xd / 2.0 - e.zd)));
		}

	// The player's view: 320 by 200 around the place, and the regions the game runs (fifteen rows
	// of three or four, less the corners).
	QCOMPARE(MapRender::playerScreen(4096, 4096, 8), QRectF(-160, 1024 - 8 - 100, 320, 200));
	// The camera is on the middle of the Avatar's box.
	const TypeInfo &avatar = w.shapes().type(1);
	int cx = 4096, cy = 4096, cz = 8;
	MapRender::toCamera(w.shapes(), cx, cy, cz);
	QCOMPARE(cx, 4096 - avatar.xSize * 4);
	QCOMPARE(cz, 8 + avatar.zSize * 4);
	int running = 0;
	for (int x = 0; x < 64; x++)
		for (int y = 0; y < 64; y++)
			running += MapRender::regionRuns(x, y, 16384, 16384);
	int wanted = 0;
	for (int sum = -7; sum <= 7; sum++)
		for (int diff = -3; diff <= 3; diff++)
			wanted += !((sum + diff) & 1) && !(std::abs(sum) == 7 && std::abs(diff) == 3);
	QCOMPARE(running, wanted);
	int x, y, z;
	view->select(egg = -1);
	QTest::mouseMove(view, at + QPoint(5, 5));
	QVERIFY(view->standingAt(x, y, z));
	const QPointF seen = MapRender::toScreen(x, y, z);
	const QPointF under = view->visibleArea().center() + QPointF(5, 5) / view->zoom();
	QVERIFY(std::abs(seen.x() - under.x()) <= 2 && std::abs(seen.y() - under.y()) <= 2);
	int npc = -1;
	for (size_t i = 0; i < items.size() && npc < 0; i++)
		if (items[i].onMap() && items[i].source == MapItem::Npc)
			npc = int(i);
	QVERIFY(npc >= 0);
	view->showItem(npc, true);
	QVERIFY(view->standingAt(x, y, z));
	QCOMPARE(x, int(items[npc].x));
	QCOMPARE(z, int(items[npc].z));

	// Both change the picture, and only while they are on.
	view->setZoom(0.6);
	const QImage plain = view->grabView();
	LayerOptions o = view->options();
	o.globBorders = true;
	view->setOptions(o);
	const QImage borders = view->grabView();
	QVERIFY(borders != plain);
	o.playerView = true;
	view->setOptions(o);
	QVERIFY(view->grabView() != borders);
	if (const QString shot = qEnvironmentVariable("U8_GLOB_SHOT"); !shot.isEmpty())
	{
		QVERIFY(view->grabView().save(shot));
		QVERIFY(picker->grab().save(QString(shot).replace(QStringLiteral(".png"), QStringLiteral(".picker.png"))));
	}
	o.globBorders = o.playerView = false;
	view->setOptions(o);
	QCOMPARE(view->grabView(), plain);
}

// The map the game was saved on is in the saved game's item cache: a changed glob reaches it, and a
// change to a character leaves the rest of it alone.
void Tests::savedMap()
{
	QString error;
	SaveFile file;
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	QVERIFY(file.load(w.saveSource(), &error));
	ItemCacheFile before;
	QVERIFY(before.parse(file.file("ITEMCACH.DAT")));
	const int map = before.mapIn();
	QVERIFY(map > 0);

	// A character's strength of a sort: the frame. Nothing but that slot is another.
	int who = -1;
	for (int n = 2; n < 255 && who < 0; n++)
		who = npcItem(w, map, n);
	QVERIFY(who >= 0);
	const int slot = w.map(map).items[who].record;
	MapItem f = w.map(map).items[who];
	f.x = uint16_t(f.x ^ 1);
	w.setItem(map, who, f);
	QVERIFY2(w.save(&error), qPrintable(error));
	QVERIFY(file.load(w.saveSource(), &error));
	ItemCacheFile after;
	QVERIFY(after.parse(file.file("ITEMCACH.DAT")));
	int others = 0;
	for (int r = 1; r < ItemCacheFile::Slots; r++)
		others += r != slot && !after.slot(r).sameRecord(before.slot(r));
	QCOMPARE(others, 0);
	QCOMPARE(after.slot(slot).x, f.x);
	for (int ry = 0; ry < ItemCacheFile::Regions; ry++)
		for (int rx = 0; rx < ItemCacheFile::Regions; rx++)
			QVERIFY(after.chain(rx, ry) == before.chain(rx, ry));

	// In another region, it is in that region's list and in no other.
	f.x = uint16_t(f.x < 0x4000 ? f.x + 0x400 : f.x - 0x400);
	w.setItem(map, who, f);
	QVERIFY2(w.save(&error), qPrintable(error));
	QVERIFY(file.load(w.saveSource(), &error));
	QVERIFY(after.parse(file.file("ITEMCACH.DAT")));
	int lists = 0;
	for (int ry = 0; ry < ItemCacheFile::Regions; ry++)
		for (int rx = 0; rx < ItemCacheFile::Regions; rx++)
			for (int r : after.chain(rx, ry))
				if (r == slot)
				{
					lists++;
					QCOMPARE(rx, f.x >> 9);
					QCOMPARE(ry, f.y >> 9);
				}
	QCOMPARE(lists, 1);

	// The regions near the Avatar come with their globs put down. One is changed: after the save the
	// cache has none of them, so the game puts them down again from GLOB.FLX.
	{
		auto putDown = [](const ItemCacheFile &c) {
			int n = 0;
			for (int ry = 0; ry < ItemCacheFile::Regions; ry++)
				for (int rx = 0; rx < ItemCacheFile::Regions; rx++)
					for (int r : c.chain(rx, ry))
						n += r >= ItemCacheFile::Npcs && (c.slot(r).flags & FlagDisposable);
			return n;
		};
		init();		// the saved game as it came: the changes above loaded the map again
		QVERIFY(putDown(before) > 0);
		SaveFile now;
		ItemCacheFile fresh;
		QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
		int glob = 0;
		for (const MapItem &it : w.map(map).items)
			if (it.onMap() && it.source != MapItem::Glob && w.shapes().type(it.shape).family == FamilyGlobEgg
				&& w.globRecord(it.quality).size() > 8)
				glob = it.quality;
		QVERIFY(glob > 0);
		QByteArray record = w.globRecord(glob);
		record[2] = char(record[2] ^ 8);
		w.setGlobRecord(glob, record);
		QVERIFY2(w.save(&error), qPrintable(error));
		QVERIFY(now.load(w.saveSource(), &error));
		QVERIFY(fresh.parse(now.file("ITEMCACH.DAT")));
		QCOMPARE(putDown(fresh), 0);
	}
}

// A character goes to another map with what they carry, comes back when undone, and is in the saved
// game's list of the map it was saved on only while there.
void Tests::npcToAnotherMap()
{
	QString error;
	MainWindow window;
	window.show();
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	const World &w = *window.world();
	Editor *editor = window.editor();
	QStringList refused;
	connect(editor, &Editor::refused, this, [&](const QString &why) { refused << why; });
	SaveFile file;
	QVERIFY(file.load(w.saveSource(), &error));
	ItemCacheFile cache;
	QVERIFY(cache.parse(file.file("ITEMCACH.DAT")));
	const int home = cache.mapIn();
	const int away = home == 4 ? 5 : 4;
	QVERIFY(w.mapNumbers().contains(away));
	int npc = -1, held = 0;
	for (int n = 2; n < 255; n++)
	{
		const int at = npcItem(w, home, n);
		if (at < 0)
			continue;
		const int has = int(w.map(home).items[at].contents.size());
		if (npc < 0 || has > held)
		{
			npc = n;
			held = has;
		}
	}
	QVERIFY(npc > 0);
	const int at = npcItem(w, home, npc);
	const MapItem was = w.map(home).items[at];
	auto listed = [&](int slot) {
		SaveFile s;
		ItemCacheFile c;
		if (!s.load(w.saveSource(), &error) || !c.parse(s.file("ITEMCACH.DAT")))
			return -1;
		int n = 0;
		for (int ry = 0; ry < ItemCacheFile::Regions; ry++)
			for (int rx = 0; rx < ItemCacheFile::Regions; rx++)
				for (int r : c.chain(rx, ry))
					n += r == slot;
		return n;
	};
	MapItem f = was;
	f.mapNum = 250;
	QVERIFY(!w.mapNumbers().contains(250));
	QVERIFY(!editor->editItem(home, at, f, "Move"));
	const int avatar = npcItem(w, home, 1);
	if (avatar >= 0)
	{
		MapItem a = w.map(home).items[avatar];
		a.mapNum = uint8_t(away);
		QVERIFY(!editor->editItem(home, avatar, a, "Move"));
		QCOMPARE(int(refused.size()), 2);
	}
	f.mapNum = uint8_t(away);
	QVERIFY(editor->editItem(home, at, f, "Move"));
	QCOMPARE(npcItem(w, home, npc), -1);
	const int there = npcItem(w, away, npc);
	QVERIFY(there >= 0);
	QCOMPARE(int(w.map(away).items[there].contents.size()), held);
	QCOMPARE(int(w.map(away).items[there].mapNum), away);
	for (int c : w.map(away).items[there].contents)
		QCOMPARE(w.map(away).items[c].parent, there);
	// A change made there, then all of it undone and done again.
	QVERIFY(editor->moveItem(away, there, 32, 0, 0));
	editor->undo()->undo();
	editor->undo()->undo();
	QCOMPARE(npcItem(w, away, npc), -1);
	QCOMPARE(npcItem(w, home, npc), at);
	QVERIFY(w.map(home).items[at].sameRecord(was));
	QVERIFY(w.map(home).items[at].contents == was.contents);
	editor->undo()->redo();
	QCOMPARE(npcItem(w, away, npc), there);
	QVERIFY(window.save());
	QCOMPARE(listed(npc), 0);
	{
		World again;
		QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
		QCOMPARE(npcItem(again, home, npc), -1);
		const int k = npcItem(again, away, npc);
		QVERIFY(k >= 0);
		QCOMPARE(int(again.map(away).items[k].contents.size()), held);
	}
	editor->undo()->undo();
	QVERIFY(window.save());
	QCOMPARE(listed(npc), 1);
	{
		World again;
		QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
		const int k = npcItem(again, home, npc);
		QVERIFY(k >= 0);
		QCOMPARE(int(again.map(home).items[k].contents.size()), held);
		QCOMPARE(npcItem(again, away, npc), -1);
	}
}

// A scene with a mistake holds the window open until the reader says to go on without it.
void Tests::unfinishedScene()
{
	QString error;
	MainWindow window;
	window.show();
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	ScenesView *view = window.scenesView();
	QVERIFY(view->newScene() > 0);
	view->addStep(SceneStep::Code);
	SceneStep s = view->scene().steps[0];
	s.text = QStringLiteral("nonsense(1);");
	view->setStep(0, s);
	QVERIFY(!view->finish());
	// The scene itself is saved, so that only the text is in question.
	window.editor()->undo()->setClean();
	QStringList asked;
	auto answer = [&](QMessageBox::StandardButton button) {
		QTimer::singleShot(0, &window, [&asked, button] {
			auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
			if (!box)
				return;
			asked << box->text();
			box->button(button)->click();
		});
	};
	answer(QMessageBox::Cancel);
	QVERIFY(!window.close());
	QCOMPARE(asked.size(), 1);
	QVERIFY(asked[0].contains("put right"));
	QCOMPARE(view->scene().steps[0].text, QStringLiteral("nonsense(1);"));
	view->discard();
	QVERIFY(view->finish());
}

// Another program's changes to a file are not written over without asking, and are seen as they come.
void Tests::changedOutside()
{
	QString error;
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	QVERIFY(w.changedOnDisk().isEmpty());
	const QString globs = find(find(data_, "STATIC"), "GLOB.FLX"), fixed = find(find(data_, "STATIC"), "FIXED.DAT");
	auto readAll = [](const QString &path) {
		QFile f(path);
		return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
	};
	auto writeAll = [](const QString &path, const QByteArray &bytes) {
		QFile f(path);
		return f.open(QIODevice::WriteOnly) && f.write(bytes) == bytes.size();
	};
	const QByteArray before = readAll(globs);
	QByteArray other = before;
	other[other.size() - 1] = char(other[other.size() - 1] ^ 1);
	QVERIFY(writeAll(globs, other));
	QCOMPARE(w.changedOnDisk(), QStringList{globs});

	// A save of something else is not held up; one of that file is, and writes nothing at all.
	w.setFlag(100, 1, 1);
	QVERIFY2(w.save(&error), qPrintable(error));
	w.setFlag(101, 1, 1);
	w.setGlobRecord(w.freeGlob(), QByteArray("\1\0\1\1\0\1\0\0", 8));
	const QByteArray saved = readAll(w.saveSource());
	QVERIFY(!w.save(&error));
	QCOMPARE(w.inTheWay(), QStringList{globs});
	QCOMPARE(readAll(w.saveSource()), saved);
	QCOMPARE(readAll(globs), other);
	QVERIFY(w.dirty());
	// Said to go on, both are kept: the editor's in the file, the other beside it, and the original.
	QVERIFY2(w.save(&error, true), qPrintable(error));
	QVERIFY(!w.dirty());
	QVERIFY(w.changedOnDisk().isEmpty());
	QCOMPARE(readAll(globs + ".outside"), other);
	QVERIFY(readAll(globs) != other);
	QFile::remove(globs + ".outside");
	QFile::remove(globs + ".orig");
	QVERIFY(writeAll(globs, before));

	// In the window: said over the tabs, and gone when the file is as it was. Its own saves are not told.
	MainWindow window;
	window.show();
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	QVERIFY(window.notice().isEmpty());
	const QByteArray items = readAll(fixed);
	QVERIFY(writeAll(fixed, items + 'x'));
	QTRY_VERIFY_WITH_TIMEOUT(window.notice().contains("FIXED.DAT"), 5000);
	if (const QString shot = qEnvironmentVariable("U8_NOTICE_SHOT"); !shot.isEmpty())
		window.grab().save(shot);
	QVERIFY(writeAll(fixed, items));
	QTRY_VERIFY_WITH_TIMEOUT(window.notice().isEmpty(), 5000);
	window.editor()->editFlag(102, 1, 1);
	QVERIFY(window.save());
	QTest::qWait(1500);
	QVERIFY2(window.notice().isEmpty(), qPrintable(window.notice()));
	// Written over by another program, and the user says no.
	const QString save = window.world()->saveSource();
	QVERIFY(writeAll(save, readAll(save) + 'x'));
	window.editor()->editFlag(103, 1, 1);
	QString asked;
	QTimer::singleShot(0, &window, [&asked] {
		if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
		{
			asked = box->text();
			box->button(QMessageBox::Cancel)->click();
		}
	});
	QVERIFY(!window.save());
	QVERIFY(asked.contains("U8SAVE.000"));
	QVERIFY(window.world()->dirty());
}

// What was not saved when the editor ended comes back: the edits, typed text, and what the files were.
void Tests::recovery()
{
	QString error;
	auto snapshot = [&] {
		QMap<QString, QByteArray> out;
		for (const char *file : {"STATIC/FIXED.DAT", "STATIC/GLOB.FLX", "USECODE/EUSECODE.FLX", "SAVEGAME/U8SAVE.000", "U8.EXE"})
			out.insert(file, GameFiles::hashOf(QDir(data_).filePath(file)));
		return out;
	};
	const auto disk = snapshot();
	const QString root = temp_.filePath("recovery");
	const QString crashed = temp_.filePath("crashed");
	int item = -1;
	const QString typed = QStringLiteral("// not finished\nroutine");
	{
		MainWindow window;
		window.show();
		QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
		const auto &items = window.world()->map(5).items;
		for (size_t i = 0; i < items.size() && item < 0; i++)
			if (items[i].source == MapItem::Fixed && items[i].onMap())
				item = int(i);
		QVERIFY(item >= 0);
		QVERIFY(window.editor()->moveItem(5, item, 0, 0, 1));
		window.editor()->editFlag(200, 1, 1);
		window.editor()->nameMap(5, "Recovered");
		window.usecodeView()->showClass(82);
		window.usecodeView()->setSourceMode(true);
		window.usecodeView()->source()->text()->setPlainText(typed);
		window.usecodeView()->source()->text()->document()->setModified(true);
		QElapsedTimer t;
		t.start();
		window.keepWork();
		qInfo("kept in %lld ms", t.elapsed());
		QCOMPARE(snapshot(), disk);
		// As a crash leaves it; the window that goes takes its own away.
		QVERIFY(copyTree(root, crashed));
		// Its lock names a program that is gone.
		QProcess gone;
		gone.start(QCoreApplication::applicationFilePath(), {"-functions"});
		QVERIFY(gone.waitForStarted());
		const QByteArray pid = QByteArray::number(gone.processId());
		QVERIFY(gone.waitForFinished());
		int locks = 0;
		for (const QString &lock : QDir(crashed).entryList({"*.lock"}))
		{
			QFile f(QDir(crashed).filePath(lock));
			QVERIFY(f.open(QIODevice::ReadWrite));
			QByteArray text = f.readAll();
			text.replace(0, text.indexOf('\n'), pid);
			f.resize(0);
			f.seek(0);
			f.write(text);
			locks++;
		}
		QCOMPARE(locks, 1);
	}
	QVERIFY(QDir(root).entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty());
	Recovery::setFolder(crashed);

	int z = -1;
	{
		// Put off: it is there the next time.
		MainWindow window;
		int asked = 0;
		window.setLeftWork([&](const Recovery::Kept &) { asked++; return MainWindow::Left::Later; });
		QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
		QCOMPARE(asked, 1);
		QVERIFY(!window.world()->dirty());
		z = window.world()->map(5).items[item].z;
		window.editor()->editFlag(201, 1, 1);
		window.keepWork();
	}
	{
		MainWindow window;
		window.show();
		window.setLeftWork([&](const Recovery::Kept &kept) {
			return kept.typedClass == 82 ? MainWindow::Left::Recover : MainWindow::Left::Later;
		});
		QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
		const World &w = *window.world();
		QCOMPARE(int(w.map(5).items[item].z), z + 1);
		QCOMPARE(w.flag(200, 1), 1);
		QCOMPARE(w.gameNames()->toJson().contains("Recovered"), true);
		QCOMPARE(window.usecodeView()->source()->text()->toPlainText(), typed);
		QVERIFY(w.dirty());
		QVERIFY(w.changedOnDisk().isEmpty());
		QVERIFY(w.pendingFiles().contains("STATIC/FIXED.DAT"));
		QCOMPARE(snapshot(), disk);
		// Another edit on top, and all of it is saved.
		window.usecodeView()->source()->revert();
		window.editor()->editFlag(202, 1, 1);
		QVERIFY(window.save());
		QVERIFY(!window.world()->dirty());
	}
	World again;
	QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
	QCOMPARE(int(again.map(5).items[item].z), z + 1);
	QCOMPARE(again.flag(200, 1), 1);
	QCOMPARE(again.flag(202, 1), 1);
	QCOMPARE(again.flag(201, 1), 0);
	QVERIFY(QFile::exists(QDir(data_).filePath("STATIC/FIXED.DAT.orig")));
	QVERIFY(QDir(crashed).entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty());

	// Two editors on one game keep theirs apart, and a damaged one is told.
	Recovery a, b;
	bool inUse = false;
	a.open(data_, again.saveSource(), &inUse);
	QVERIFY(!inUse);
	b.open(data_, again.saveSource(), &inUse);
	QVERIFY(inUse);
	again.setFlag(203, 1, 1);
	QVERIFY(a.write(again, -1, QString(), &error));
	QVERIFY(a.has());
	QVERIFY(!b.has());
	for (const QFileInfo &d : QDir(crashed).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
		for (const QFileInfo &f : QDir(d.filePath()).entryInfoList({"0-*"}, QDir::Files))
		{
			QFile bad(f.filePath());
			QVERIFY(bad.open(QIODevice::Append));
			bad.write("x");
		}
	Recovery::Kept kept;
	QVERIFY(!a.read(&kept, &error));
	QVERIFY(error.contains("damaged"));
	a.clear();
	Recovery::setFolder(root);
}

// Game > Check the Mod: nothing is said of the game as it came; each mistake is, and leads to its place.
void Tests::checkTheMod()
{
	QString error;
	MainWindow window;
	window.show();
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	window.checkMod();
	CheckView *view = window.checkView();
	QVERIFY2(view->listed().isEmpty(), qPrintable(view->listed().isEmpty() ? QString() : view->listed()[0].text));
	const World &w = *window.world();
	{
		QMap<QString, int> kinds;
		QMap<QString, QString> example;
		static const QRegularExpression number("[0-9]+");
		for (const Problem &p : Check::find(w))
		{
			QString k = Check::severityName(p.severity) + ": " + p.text;
			k.replace(number, "N");
			k.remove(QRegularExpression("\\([A-Z_0-9N]+\\)"));
			kinds[k]++;
			example[k] = QStringLiteral("map %1: %2").arg(p.map).arg(p.text);
		}
		for (auto k = kinds.cbegin(); k != kinds.cend(); ++k)
			qInfo("%5d %s   (%s)", k.value(), qPrintable(k.key()), qPrintable(example[k.key()]));
	}

	// One of each, on an empty map.
	Editor *e = window.editor();
	const int map = w.freeMaps().first();
	QVERIFY(window.newMap(map));
	int usecodeEgg = -1, monsterEgg = -1, teleportEgg = -1, chest = -1;
	for (int s = 1; s < 1024; s++)
	{
		const TypeInfo &t = w.shapes().type(s);
		int *of = t.family == FamilyUsecodeEgg ? &usecodeEgg : t.family == FamilyMonsterEgg ? &monsterEgg
			: t.family == FamilyTeleportEgg ? &teleportEgg : t.family == FamilyContainer && !t.fixed && t.volume ? &chest : nullptr;
		if (of && *of < 0 && w.shapes().frameCount(s) && w.shapes().frameCount(s) < 200)
			*of = s;
	}
	QVERIFY(usecodeEgg > 0 && monsterEgg > 0 && teleportEgg > 0 && chest > 0);
	int at = 1024;
	auto put = [&](int shape, int frame, int quality, int npcNum = 0, int mapNum = 0) {
		MapItem it;
		it.shape = uint16_t(shape);
		it.frame = uint8_t(frame);
		it.quality = uint16_t(quality);
		it.npcNum = uint8_t(npcNum);
		it.mapNum = uint8_t(mapNum);
		it.x = uint16_t(at += 64);
		it.y = 1024;
		// The editor itself puts no range of 15 by 15 down.
		return npcNum == 0xff ? e->world()->addItem(map, it, -1) : e->addItem(map, it, -1, "put");
	};
	QMap<int, QString> expected;
	expected[put(teleportEgg, 0, 77, 0, map)] = "leads nowhere";
	int free = UsecodeEggClassBase;
	while (w.usecode().hasClass(free))
		free++;
	expected[put(usecodeEgg, 0, free - UsecodeEggClassBase)] = "runs nothing";
	expected[put(monsterEgg, 0, 500 | 1 << 11, 0)] = "makes no monsters";
	expected[put(monsterEgg, 0, 500 | 9 << 11, 1)] = "its chance is 9";
	expected[put(monsterEgg, 0, 500 | 1 << 11, 0xff)] = "15 by 15";
	expected[put(w.globEggShape(), 0, w.freeGlob())] = "is empty";
	expected[put(w.globEggShape(), 0, 5000)] = "there is no glob 5000";
	put(teleportEgg, 1, 3);
	expected[put(teleportEgg, 1, 3)] = "a second arrival egg";
	expected[put(chest, 200, 0)] = "has no frame 200";
	int number = 1;
	QSet<int> keys;
	for (int m : w.mapNumbers())
		for (const MapItem &it : w.map(m).items)
			if (!it.deleted && DoorInfo::isKey(it.shape))
				keys.insert(it.quality & 0xff);
	while (keys.contains(number))
		number++;
	const int door = put(68, 0, number | DoorInfo::Locked);
	expected[door] = "no key in the game";
	const int far = put(chest, 0, 0);
	MapItem f = w.map(map).items[far];
	f.x = 0x9000;
	QVERIFY(e->editItem(map, far, f, "far"));
	expected[far] = "off the map";

	view->run();
	QMap<int, QString> got;
	for (const Problem &p : view->listed())
	{
		QCOMPARE(p.map, map);
		got[p.item] += p.text;
	}
	for (auto x = expected.cbegin(); x != expected.cend(); ++x)
		QVERIFY2(got.value(x.key()).contains(x.value()), qPrintable(QStringLiteral("%1 %2 / %3").arg(x.key()).arg(x.value(), got.value(x.key()))));
	QCOMPARE(got.size(), expected.size());
	QCOMPARE(view->list()->topLevelItemCount(), view->listed().size());
	QVERIFY(view->listed().first().severity == Problem::Error);
	if (const QString shot = qEnvironmentVariable("U8_CHECK_SHOT"); !shot.isEmpty())
		view->window()->grab().save(shot);

	// A line leads to its item.
	window.openMap(3);
	QCOMPARE(window.mapView()->mapNumber(), 3);
	emit view->list()->itemActivated(view->list()->topLevelItem(0), 0);
	QCOMPARE(window.mapView()->mapNumber(), map);
	QCOMPARE(window.mapView()->selected(), view->listed().first().item);

	// A scene nothing starts.
	QVERIFY(window.scenesView()->newScene() > 0);
	const int made = window.scenesView()->scene().classId;
	view->run();
	int told = 0;
	for (const Problem &p : view->listed())
		told += p.scene && p.classId == made && p.text.contains("Nothing starts it yet");
	QCOMPARE(told, 1);
	e->undo()->undo();

	// Put right, it is gone; saved, the rest is still told: the original is what came with the game.
	QVERIFY(e->deleteItem(map, door));
	const int left = int(expected.size()) - 3;	// and two are left out when the map is read again
	QVERIFY(window.save());
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	window.checkMod();
	QSet<int> items;
	for (const Problem &p : view->listed())
		items.insert(p.item);
	QCOMPARE(items.size(), left);
	view->all()->setChecked(true);
	QVERIFY(view->listed().size() > left);
}

// What a port that will not start says is told; one that runs is left running.
void Tests::startingThePort()
{
#ifndef Q_OS_WIN
	const QDir d(temp_.path());
	auto script = [&](const QString &name, const QByteArray &text) {
		QFile f(d.filePath(name));
		if (!f.open(QIODevice::WriteOnly))
			return QString();
		f.write("#!/bin/sh\n" + text);
		f.close();
		f.setPermissions(f.permissions() | QFileDevice::ExeOwner);
		return f.fileName();
	};
	QString error;
	const QString log = d.filePath("port.log");
	QVERIFY(!MainWindow::startPort(script("bad", "echo no such option >&2\nexit 2\n"), {}, log, &error));
	QVERIFY2(error.contains("no such option"), qPrintable(error));
	QVERIFY(!MainWindow::startPort(d.filePath("missing"), {}, log, &error));
	QVERIFY(MainWindow::startPort(script("good", "sleep 3\n"), {}, log, &error));
#endif
}

// Fixed items made into globs, one a region: the eggs put down the same items, the originals go,
// identical layouts share a glob, what a glob cannot keep is left, and it survives undo, a break
// apart and remaking, and a save.
void Tests::makeGlobs()
{
	MainWindow window;
	window.resize(1000, 700);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	QVERIFY(window.openMap(3));
	World &w = const_cast<World &>(*window.world());
	const auto &items = w.map(3).items;
	Editor *editor = window.editor();

	// A glob egg broken apart, then made into a glob again: the same items come back.
	int egg = -1;
	for (size_t i = 0; i < items.size() && egg < 0; i++)
	{
		if (items[i].deleted || items[i].source != MapItem::Fixed || w.shapes().type(items[i].shape).family != FamilyGlobEgg)
			continue;
		const QVector<QVector<int>> g = globItemsOf(w, 3, int(i));
		bool fixedOnly = g.size() > 3;
		for (const auto &v : g)
			fixedOnly &= w.shapes().type(v[3]).fixed && w.shapes().type(v[3]).family == FamilyGeneric;
		if (fixedOnly)
			egg = int(i);
	}
	QVERIFY(egg >= 0);
	const QVector<QVector<int>> original = globItemsOf(w, 3, egg);
	const QVector<int> parts = editor->breakApartGlob(3, egg);
	QCOMPARE(parts.size(), original.size());
	Editor::GlobPlan plan = editor->planGlobs(3, parts);
	QVERIFY2(plan.error.isEmpty(), qPrintable(plan.error));
	QCOMPARE(plan.globs.size(), 1);
	QCOMPARE(plan.moved, 0);
	QVERIFY(plan.left.isEmpty());
	const QSet<int> usedBefore = w.globsInUse();
	const int globsBefore = w.globCount();
	QVector<int> eggs = editor->makeGlobs(3, plan);
	QCOMPARE(eggs.size(), 1);
	for (int i : parts)
		QVERIFY(items[i].deleted);
	QCOMPARE(globItemsOf(w, 3, eggs.first()), original);
	const int glob = items[eggs.first()].quality;
	QVERIFY(glob > 0);
	if (!plan.globs.first().reused)
		QVERIFY(!usedBefore.contains(glob));
	QCOMPARE(w.globCount(), globsBefore);

	// Undo puts the items back and empties a new glob; redo makes it again.
	const QByteArray record = w.globRecord(glob);
	editor->undo()->undo();
	QVERIFY(items[eggs.first()].deleted);
	for (int i : parts)
		QVERIFY(!items[i].deleted);
	if (!plan.globs.first().reused)
		QVERIFY(w.globRecord(glob).size() <= 2);
	editor->undo()->redo();
	QCOMPARE(w.globRecord(glob), record);
	QCOMPARE(globItemsOf(w, 3, eggs.first()), original);

	// Saved, it reads back from FIXED.DAT and GLOB.FLX the same.
	QVERIFY(window.save());
	{
		World again;
		QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
		int found = -1;
		const auto &a = again.map(3).items;
		for (size_t i = 0; i < a.size(); i++)
			if (!a[i].deleted && a[i].source == MapItem::Fixed && a[i].quality == glob &&
				again.shapes().type(a[i].shape).family == FamilyGlobEgg && a[i].x == items[eggs.first()].x &&
				a[i].y == items[eggs.first()].y)
				found = int(i);
		QVERIFY(found >= 0);
		QCOMPARE(globItemsOf(again, 3, found), original);
		QCOMPARE(again.globRecord(glob), record);
	}

	// Hand-placed items: two copies of one layout in two regions share a glob; a unit off the
	// grid moves by one; a flipped item and an egg are left as they are.
	const int floor = 3;	// a floor tile
	QVERIFY(w.shapes().type(floor).fixed && w.shapes().type(floor).family == FamilyGeneric);
	QVector<MapItem> layout;
	for (int k = 0; k < 4; k++)
	{
		MapItem it;
		it.shape = floor;
		it.x = uint16_t(30 * 512 + 100 + 64 * k);
		it.y = uint16_t(30 * 512 + 301);
		it.z = uint8_t(8 * k);
		layout << it;
	}
	QVector<MapItem> placed = layout;
	for (const MapItem &it : layout)
	{
		MapItem other = it;
		other.x = uint16_t(other.x + 1024);
		placed << other;
	}
	MapItem flipped = layout.first();
	flipped.y = uint16_t(flipped.y - 64);
	flipped.flags = FlagFlipped;
	placed << flipped;
	MapItem teleport;
	teleport.shape = 0;
	for (int s = 1; s < w.shapes().count(); s++)
		if (w.shapes().type(s).family == FamilyTeleportEgg)
		{
			teleport.shape = uint16_t(s);
			break;
		}
	teleport.x = layout.first().x;
	teleport.y = uint16_t(layout.first().y - 128);
	placed << teleport;
	const QVector<int> added = editor->addItems(3, placed, QStringLiteral("test"));
	QCOMPARE(added.size(), placed.size());
	plan = editor->planGlobs(3, added);
	QVERIFY2(plan.error.isEmpty(), qPrintable(plan.error));
	QCOMPARE(plan.globs.size(), 2);
	QVERIFY(plan.globs[1].reused);
	QCOMPARE(plan.globs[0].egg.quality, plan.globs[1].egg.quality);
	QCOMPARE(plan.moved, 8);	// x = region + 100 is even from the corner + 1
	int left = 0;
	for (int n : plan.left)
		left += n;
	QCOMPARE(left, 2);
	eggs = editor->makeGlobs(3, plan);
	QCOMPARE(eggs.size(), 2);
	QVERIFY(!items[added[8]].deleted);
	QVERIFY(!items[added[9]].deleted);
	const QVector<QVector<int>> a = globItemsOf(w, 3, eggs[0]), b = globItemsOf(w, 3, eggs[1]);
	QCOMPARE(a.size(), 4);
	QCOMPARE(b.size(), 4);
	for (int k = 0; k < 4; k++)
	{
		QVERIFY(std::abs(a[k][0] - int(layout[k].x)) <= 1);
		QCOMPARE(a[k][1], int(layout[k].y));
		QCOMPARE(a[k][2], int(layout[k].z));
		QCOMPARE(b[k][0], a[k][0] + 1024);
	}
	// Back as the game was: the second globs, the items placed, the first glob, the break apart.
	for (int k = 0; k < 4; k++)
		editor->undo()->undo();
	QVERIFY(window.save());
}

// The names of maps, shapes and flags: each a step to undo and a change to save, kept in a file beside the
// game; those from the editor's settings are taken over once, and a file that cannot be read is not lost.
void Tests::gameNames()
{
	const QString path = QDir(data_).filePath("u8edit-names.json");
	{
		QSettings s;
		s.setValue("mapNames/3", "Old Town");
		s.setValue("flags/252.1/notes", "an old note");
	}
	MainWindow window;
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	const World *w = window.world();
	QUndoStack *undo = window.editor()->undo();
	QCOMPARE(Names::mapName(3), QStringLiteral("Old Town"));
	QVERIFY(!w->dirty() && !QFile::exists(path));

	// A map in the list, a flag's name and notes in the table.
	QTreeWidgetItem *row = nullptr;
	for (QTreeWidget *tree : window.findChildren<QTreeWidget *>())
		for (int i = 0; i < tree->topLevelItemCount(); i++)
			if (tree->topLevelItem(i)->text(1) == "Old Town")
				row = tree->topLevelItem(i);
	QVERIFY(row);
	row->setText(1, "New Town");
	QCOMPARE(Names::mapName(3), QStringLiteral("New Town"));
	QVERIFY(w->dirty());
	QCOMPARE(w->pendingFiles(), QStringList{"u8edit-names.json"});
	undo->undo();
	QCOMPARE(row->text(1), QStringLiteral("Old Town"));
	QVERIFY(!w->dirty());
	undo->redo();
	QTableWidget *table = window.findChild<FlagsView *>()->findChild<QTableWidget *>();
	int flag = -1;
	for (int i = 0; i < table->rowCount(); i++)
		if (table->item(i, 0)->text() == "252" && table->item(i, 1)->text() == "1")
			flag = i;
	QVERIFY(flag >= 0);
	const QString known = FlagsView::defaultName(252, 1);
	QCOMPARE(table->item(flag, 3)->text(), known);
	QCOMPARE(table->item(flag, 6)->text(), QStringLiteral("an old note"));
	table->item(flag, 6)->setText("a new note");
	QVERIFY(Names::flag(252, 1).name.isEmpty());	// the editor's own name is not the user's
	table->item(flag, 3)->setText("asked Devon");
	QCOMPARE(FlagsView::flagName(252, 1), QStringLiteral("asked Devon"));
	table->item(flag, 3)->setText("");
	QCOMPARE(table->item(flag, 3)->text(), known);
	undo->undo();
	QCOMPARE(table->item(flag, 3)->text(), QStringLiteral("asked Devon"));
	window.editor()->nameShape(82, " the key ");
	QCOMPARE(Names::shapeName(82), QStringLiteral("the key"));
	const int steps = undo->count();
	window.editor()->nameShape(82, "the key");
	QCOMPARE(undo->count(), steps);

	QVERIFY(window.save());
	QVERIFY(!w->dirty() && QFile::exists(path));
	{
		// The file and not the settings; and another window's game has its own.
		World again;
		QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
		QVERIFY(*again.gameNames() == *w->gameNames());
		QCOMPARE(again.gameNames()->maps.value(3), QStringLiteral("New Town"));
		QCOMPARE(again.gameNames()->flags.value({252, 1}).notes, QStringLiteral("a new note"));
	}

	// The text file: read as one step.
	const QString text = QDir(temp_.path()).filePath("names.txt");
	QVERIFY(Names::write(text, &error));
	GameNames read;
	int count = 0;
	QVERIFY(Names::read(text, &read, &count, &error));
	QCOMPARE(count, 2);
	QVERIFY(read.maps == w->gameNames()->maps && read.shapes == w->gameNames()->shapes);

	// Damaged: said, left alone until there is something to save, then put aside.
	{
		QFile f(path);
		QVERIFY(f.open(QIODevice::WriteOnly));
		f.write("{ half");
	}
	QVERIFY(window.loadWorld(data_, QString(), &error));
	QVERIFY(window.world()->notes().contains("u8edit-names.json"));
	QVERIFY(window.world()->gameNames()->empty() && !window.world()->dirty());
	window.editor()->nameMap(5, "Five");
	QVERIFY(window.save());
	QFile aside(path + ".unread");
	QVERIFY(aside.open(QIODevice::ReadOnly));
	QCOMPARE(aside.readAll(), QByteArray("{ half"));
	{
		QSettings s;
		s.remove("mapNames");
		s.remove("flags");
	}
}

// A game made of a socket: only the one with the token is heard, its messages arriving in pieces; the map
// follows it, the items not where the map has them and its flags are shown and nothing is changed; the
// Avatar is sent somewhere only when the player has control; and its end clears it all.
// The pieces a mod is made of: what differs, and two changes of a map's items in one.
void Tests::modDifferences()
{
	QRandomGenerator random(8);
	auto noise = [&](int n) {
		QByteArray b(n, 0);
		for (char &c : b)
			c = char(random.bounded(256));
		return b;
	};
	for (int t = 0; t < 300; t++)
	{
		const QByteArray from = t % 3 ? noise(random.bounded(4000)) : QByteArray(random.bounded(4000), 'a');
		QByteArray to = from;
		int put = 0;
		for (int k = random.bounded(6); k > 0; k--)
		{
			const QByteArray in = noise(random.bounded(40));
			put += int(in.size());
			to.replace(random.bounded(int(to.size()) + 1), random.bounded(40), in);
		}
		const QVector<Mod::Edit> edits = Mod::difference(from, to);
		bool ok = false;
		QCOMPARE(Mod::edited(from, edits, &ok), to);
		QVERIFY(ok);
		int carried = 0;
		for (const Mod::Edit &e : edits)
			carried += int(e.put.size());
		if (t % 3)		// little more than what was put in
			QVERIFY2(carried <= put + 60, qPrintable(QStringLiteral("%1 for %2").arg(carried).arg(put)));
	}
	bool ok = true;
	for (const Mod::Edit &bad : {Mod::Edit{-1, 0, "x"}, Mod::Edit{2, 9, "x"}, Mod::Edit{0, -1, "x"}, Mod::Edit{INT_MAX, INT_MAX, "x"}})
	{
		Mod::edited("abc", {bad}, &ok);
		QVERIFY(!ok);
	}

	// Items as letters: a capital is on the map, a small one in what is before it.
	auto items = [](const QByteArray &names) {
		QByteArray out;
		for (char c : names)
		{
			QByteArray r(16, 0);
			r[5] = c;
			r[8] = c >= 'a' ? char(FlagContained) : 0;
			out += r;
		}
		return out;
	};
	auto letters = [](const QByteArray &records) {
		QByteArray out;
		for (int i = 0; i < records.size(); i += 16)
			out += records[i + 5];
		return out;
	};
	struct Case
	{
		const char *base, *one, *other, *both;	// null: refused
	};
	for (const Case &c : {
		Case{"ABC", "ABCD", "XABC", "XABCD"},
		Case{"ABC", "ABCD", "ABCE", "ABCDE"},		// both at the end
		Case{"ABC", "AC", "ABCD", "ACD"},
		Case{"ABC", "AC", "AC", "AC"},			// the same thing done twice
		Case{"ABC", "ADC", "AEC", nullptr},
		Case{"AbC", "AbdC", "AbCE", "AbdCE"},
		Case{"AbC", "C", "AbdC", nullptr},		// its container is gone
		Case{"AC", "AbC", "AXC", "AbXC"},		// in A, and after it
		Case{"AC", "AXC", "AbC", "AbXC"},
		Case{"AC", "AbC", "AdC", nullptr},
		Case{"AC", "C", "AbC", nullptr},
		Case{"AbcD", "AcD", "AbcDE", "AcDE"},
		Case{"", "A", "B", nullptr},			// two worlds of their own on an empty map
		Case{"", "AB", "A", "AB"},
		Case{"A", "", "AB", "B"},
	})
	{
		const QByteArray got = Mod::mergeItems(items(c.base), items(c.one), items(c.other));
		QVERIFY2(got.isNull() == !c.both && letters(got) == c.both, qPrintable(QStringLiteral("%1 %2 %3: %4").arg(c.base, c.one, c.other,
			QString::fromLatin1(letters(got)))));
	}
	// One moved an item, the other the next one.
	QByteArray one = items("AB"), other = items("AB");
	one[0] = 1;
	other[16] = 2;
	const QByteArray both = Mod::mergeItems(items("AB"), one, other);
	QVERIFY(both.size() == 32 && both[0] == 1 && both[16] == 2);
}

namespace
{

QByteArray fileBytes(const QString &path)
{
	QFile f(path);
	return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// A copy of the game as the tests' copy came: only what a mod can change and what loading needs.
bool cleanCopy(const QString &data, const QString &to)
{
	QDir(to).removeRecursively();	// what another test left there
	for (const char *part : {"STATIC", "USECODE", "SAVEGAME"})
		if (!copyTree(find(data, part), QDir(to).filePath(part)))
			return false;
	if (const QString sound = find(data, "SOUND"); !sound.isEmpty() && !copyTree(sound, QDir(to).filePath("SOUND")))
		return false;
	const QString exe = QDir(to).filePath("U8.EXE");
	return QFile::copy(find(data, "U8.EXE"), exe) && QFile::setPermissions(exe, QFile::permissions(exe) | QFileDevice::WriteOwner);
}

// The class's usecode with the first string of a lifted routine (from the from'th on) longer; empty when there is none.
QByteArray longerString(const Usecode &u, int k, const QString &more)
{
	QString error, text = Ucdecomp::classText(u.record(k), k, &u, &error);
	for (const QByteArray &s : Language::usecodeStrings(u.file(), &error).value(k))
	{
		const QString quoted = Ucast::fmt(Ucast::str(s));
		if (s.size() < 4 || text.count(quoted) != 1)
			continue;
		const QString before = text.left(text.indexOf(quoted));
		if (before.lastIndexOf(QStringLiteral("\nasm routine ")) > before.lastIndexOf(QStringLiteral("\nroutine ")))
			continue;
		text.replace(quoted, quoted.left(quoted.size() - 1) + more + '"');
		Uclink::Result r;
		QVector<Uclink::Problem> problems;
		if (Uclink::apply(u, k, text, &r, &problems))
			return r.file;
	}
	return QByteArray();
}

// Loads dir with the mod put on it and nothing saved.
bool withMod(const QString &dir, const QByteArray &mod, World *out, Mod::Applied *made, QString *error)
{
	World w;
	if (!w.load(dir, QString(), error) || !Mod::apply(w, mod, made, error))
		return false;
	*error = made->clashes.join('\n');
	World::Recovered work;
	work.files = made->files;
	for (auto i = made->files.cbegin(); i != made->files.cend(); ++i)
		work.madeFrom.insert(i.key(), GameFiles::hashOf(i.key()));
	return error->isEmpty() && out->load(dir, QString(), error, work);
}

QString listed(const QVector<Change> &changes)
{
	QStringList out;
	for (const Change &c : changes)
		out << QStringLiteral("%1: %2: %3: %4").arg(c.group, Changes::kindName(c.kind), c.what, c.text);
	return out.join('\n');
}

// The first item of the map, from one on, that is on it and from this file, and is not an egg or full.
int plainItem(const World &w, int map, MapItem::Source source, int from = 0)
{
	const auto &items = w.map(map).items;
	for (size_t i = size_t(from); i < items.size(); i++)
		if (items[i].onMap() && items[i].source == source && items[i].contents.empty() && !w.shapes().type(items[i].shape).isEgg())
			return int(i);
	return -1;
}

}

// Items copied, cut and pasted: between maps, with what they hold, and to another copy of the game.
void Tests::copyPaste()
{
	QString error;
	MainWindow window;
	window.resize(1200, 800);
	window.show();
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	const World &w = *window.world();
	Editor *e = window.editor();
	MapView *view = window.mapView();
	auto action = [&](const QKeySequence &key) -> QAction * {
		for (QAction *a : window.findChildren<QAction *>())
			if (a->shortcut() == key)
				return a;
		return nullptr;
	};
	QAction *copy = action(QKeySequence::Copy), *cut = action(QKeySequence::Cut), *paste = action(QKeySequence::Paste);
	QAction *same = action(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V));
	QVERIFY(copy && cut && paste && same);
	// Everything an item says of itself and of what it holds, but not where it is.
	std::function<QString(const World &, int, int)> tree = [&](const World &in, int map, int i) {
		const MapItem &it = in.map(map).items[i];
		QString s = QStringLiteral("%1:%2 q%3 n%4 m%5 f%6").arg(it.shape).arg(it.frame).arg(it.contents.empty() ? it.quality : 0).arg(it.npcNum)
			.arg(it.mapNum).arg(it.flags & ~FlagGumpOpen & ~FlagHasGump & ~FlagInDisplayList & ~FlagFastArea);
		for (int c : it.contents)
			if (!in.map(map).items[c].deleted)
				s += " (" + tree(in, map, c) + ")";
		return s;
	};

	// A container with something in it, a fixed item and a movable one.
	window.openMap(5);
	int chest = -1;
	for (size_t i = 0; i < w.map(5).items.size() && chest < 0; i++)
		if (const MapItem &it = w.map(5).items[i]; it.source == MapItem::NonFixed && it.onMap() && w.holds(it) && !it.contents.empty())
			chest = int(i);
	QVERIFY(chest >= 0);
	QVERIFY(e->putInside(5, chest, DoorInfo::KeyShape, 3) >= 0);
	const QVector<int> three{chest, plainItem(w, 5, MapItem::Fixed), plainItem(w, 5, MapItem::NonFixed)};
	QStringList were;
	for (int i : three)
		were << tree(w, 5, i);
	QVERIFY(were[0].contains("82:3"));
	QCOMPARE(e->undo()->count(), 1);
	view->setSelection(three, chest);
	copy->trigger();

	// By its coordinates, on a new map.
	const int map = w.freeMaps().first();
	QVERIFY(window.newMap(map));
	const int steps = e->undo()->count();
	same->trigger();
	QCOMPARE(e->undo()->count(), steps + 1);
	QVector<int> got = view->selection();
	QCOMPARE(got.size(), 3);
	for (int k = 0; k < 3; k++)
	{
		const MapItem &a = w.map(5).items[three[k]], &b = w.map(map).items[got[k]];
		QCOMPARE(tree(w, map, got[k]), were[k]);
		QVERIFY(a.x == b.x && a.y == b.y && a.z == b.z && a.source == b.source);
	}
	e->undo()->undo();
	QCOMPARE(w.savedItemCount(map), 0);
	e->undo()->redo();
	QCOMPARE(tree(w, map, got[0]), were[0]);
	const int held = w.savedItemCount(map);

	// Under the pointer: they keep their places to each other, and one click is one paste.
	view->centerOn(MapRender::toScreen(8191, 8191, 0));
	view->setZoom(1);
	paste->trigger();
	QVERIFY(view->placing());
	mouseMove(view, view->rect().center(), Qt::NoButton);
	int dx = 0, dy = 0, dz = 0;
	QVERIFY(view->pasteMove(dx, dy, dz));
	if (const QString shot = qEnvironmentVariable("U8_PASTE_SHOT"); !shot.isEmpty())
		view->grab().save(shot);
	QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, view->rect().center());
	QVERIFY(!view->placing());
	QCOMPARE(w.savedItemCount(map), 2 * held);
	got = view->selection();
	QCOMPARE(got.size(), 3);
	for (int k = 0; k < 3; k++)
	{
		const MapItem &a = w.map(5).items[three[k]], &b = w.map(map).items[got[k]];
		QVERIFY(b.x - a.x == dx && b.y - a.y == dy && b.z - a.z == dz);
	}
	paste->trigger();
	QVERIFY(view->placing());
	QTest::keyClick(view, Qt::Key_Escape);
	QVERIFY(!view->placing());
	QCOMPARE(w.savedItemCount(map), 2 * held);

	// Copied beside itself, a container keeps what is in it too.
	const QVector<int> twin = e->duplicateItems(5, {chest}, 32, 0);
	QCOMPARE(twin.size(), 1);
	QCOMPARE(tree(w, 5, twin[0]), were[0]);
	e->undo()->undo();

	// Glob eggs: whole regions, so that each glob's items stay where they are to the egg.
	window.openMap(5);
	QVector<int> eggs;
	for (size_t i = 0; i < w.map(5).items.size() && eggs.size() < 2; i++)
		if (w.map(5).items[i].onMap() && w.shapes().type(w.map(5).items[i].shape).family == FamilyGlobEgg && !w.globItems(w.map(5).items[i].quality,
			w.map(5).items[i]).isEmpty())
			eggs << int(i);
	QCOMPARE(eggs.size(), 2);
	int part = -1;
	for (size_t i = 0; i < w.map(5).items.size() && part < 0; i++)
		if (w.map(5).items[i].source == MapItem::Glob && w.map(5).items[i].parent == eggs[0])
			part = int(i);
	QVERIFY(part >= 0);
	view->setSelection({eggs[0], part, eggs[1]}, eggs[0]);	// the item goes with its egg
	copy->trigger();
	window.openMap(map);
	view->centerOn(MapRender::toScreen(8000, 9000, 0));
	view->setZoom(1);
	paste->trigger();
	mouseMove(view, view->rect().center() + QPoint(13, 7), Qt::NoButton);
	QVERIFY(view->pasteMove(dx, dy, dz));
	QVERIFY(dx % 512 == 0 && dy % 512 == 0);
	QTest::mouseClick(view, Qt::LeftButton, Qt::NoModifier, view->rect().center() + QPoint(13, 7));
	got = view->selection();
	QCOMPARE(got.size(), 2);
	for (int k = 0; k < 2; k++)
	{
		const MapItem &a = w.map(5).items[eggs[k]], &b = w.map(map).items[got[k]];
		const QVector<MapItem> from = w.globItems(a.quality, a), to = w.globItems(b.quality, b);
		QCOMPARE(from.size(), to.size());
		for (int n = 0; n < from.size(); n++)
			QVERIFY(to[n].x - from[n].x == b.x - a.x && to[n].y - from[n].y == b.y - a.y && to[n].shape == from[n].shape);
	}

	// Neither a character nor a lone item of a glob; one of a character's things is, to lie on the ground.
	QString left;
	QVERIFY(Clip::of(w, 5, {part}, &left).empty() && left.contains("glob"));
	const int devon = npcItem(w, 3, 2);
	QVERIFY(Clip::of(w, 3, {devon}, &left).empty() && left.contains("character"));
	const int thing = e->putInside(3, devon, DoorInfo::KeyShape, 1);
	QVERIFY(thing >= 0);
	const Clip one = Clip::of(w, 3, {devon, thing}, &left);
	QVERIFY(one.items.size() == 1 && one.items[0].onMap() && !World::worn(one.items[0]));
	e->undo()->undo();

	// Cut and put on another map.
	window.openMap(5);
	view->setSelection({chest}, chest);
	cut->trigger();
	QVERIFY(w.map(5).items[chest].deleted);
	window.openMap(map);
	same->trigger();
	QCOMPARE(tree(w, map, view->selected()), were[0]);

	// Saved and loaded.
	const int count = w.savedItemCount(map);
	QVERIFY(window.save());
	World again;
	QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
	QCOMPARE(again.savedItemCount(map), count);
	int chests = 0;
	for (size_t i = 0; i < again.map(map).items.size(); i++)
		chests += again.map(map).items[i].onMap() && tree(again, map, int(i)) == were[0];
	QCOMPARE(chests, 3);

	// To another copy of the game, where the egg's glob is another one, and then one nobody has.
	const QString other = temp_.filePath("clean");
	QVERIFY(cleanCopy(data_, other));
	World far;
	QVERIFY2(far.load(other, QString(), &error), qPrintable(error));
	Editor there;
	there.setWorld(&far);
	Clip clip = Clip::of(w, 5, {eggs[0]}, nullptr), read;
	QVERIFY(read.fromJson(clip.toJson()));
	QCOMPARE(read.toJson(), clip.toJson());
	const int glob = clip.items[0].quality;
	got = there.paste(5, read, 512, 0, 0);
	QCOMPARE(int(far.map(5).items[got[0]].quality), glob);
	far.setGlobRecord(glob, QByteArray("\1\0\1\1\0\1\0\0", 8));
	got = there.paste(5, read, 1024, 0, 0);
	const int fresh = far.map(5).items[got[0]].quality;
	QVERIFY(fresh != glob);
	QCOMPARE(far.globRecord(fresh), w.globRecord(glob));
	there.undo()->undo();
	if (w.findGlob(w.globRecord(glob)) == glob)
		QVERIFY(far.globRecord(fresh).size() < 8);

	// Not items, or none the game could have.
	for (const char *bad : {"", "{}", "hello", R"({"u8items":1,"items":[]})", R"({"u8items":1,"items":[[0,1,1,1,1,1,1,1,1,1]]})",
		R"({"u8items":1,"items":[[-1,1,1,1,4000,1,1,1,1,1]]})", R"({"u8items":1,"items":[[-1,1,1,1,0,1,1,1,1,1]]})",
		R"({"u8items":1,"items":[[-1,-1,1,1,5,1,1,1,1,1]]})"})
		QVERIFY2(!read.fromJson(bad), bad);
	// More than the game can load on a map.
	Clip many;
	many.game = far.dataDir();
	many.items.fill(clip.items[0], World::mapItemLimit() + 1);
	QSignalSpy refused(&there, &Editor::refused);
	QVERIFY(there.paste(map, many, 0, 0, 0).isEmpty());
	QCOMPARE(refused.size(), 1);

	// The keys are the map's only while it is in front.
	window.tabs()->setCurrentWidget(window.usecodeView());
	QVERIFY(!copy->isEnabled() && !paste->isEnabled());
	window.tabs()->setCurrentWidget(view);
	QVERIFY(copy->isEnabled());
}

// A map from another copy of the game, with what it needs; and one whose numbers are taken here.
void Tests::importMap()
{
	QString error;
	const QString other = temp_.filePath("clean");
	QVERIFY(cleanCopy(data_, other));
	const int shape = 900, spare = 901, egg = 200, map = 5;	// numbers the game has free
	const int scene = UsecodeEggClassBase + egg;
	// A class of the game's own that is called from elsewhere, copied: its calls go to other classes.
	auto copyClass = [&](World &w, int from, int to) {
		const Usecode &u = w.usecode();
		QByteArray file = u.file(), record = u.record(from);
		for (const Uclink::Reference &r : Uclink::references(record))
			if (r.classId == from)
			{
				record[r.at] = char(to & 0xff);
				record[r.at + 1] = char(to >> 8);
			}
		const int rows = int(read32(file.constData() + 0x80 + 8));
		file.replace(rows + to * 13, 13, file.mid(rows + from * 13, 13));
		return w.setUsecodeFile(Language::replaceUsecodeClasses(file, {{to, record}}, &error), &error);
	};
	auto addShape = [&](World &w, int from, int to) {
		Flex f;
		f.setData(w.shapes().shapeFile(), QString(), nullptr);
		w.setShapeType(to, w.shapes().type(from));
		return w.setShapeRecords({{to, f.record(from)}});
	};
	int usecodeEgg = -1, calling = -1;
	int at = 0, eggs = 0;
	World there;
	QVERIFY2(there.load(other, QString(), &error), qPrintable(error));
	for (int s = 1; s < 1024 && usecodeEgg < 0; s++)
		if (there.shapes().type(s).family == FamilyUsecodeEgg)
			usecodeEgg = s;
	for (int c = UsecodeEggClassBase; c < there.usecode().classCount() && calling < 0; c++)
		for (const Uclink::Reference &r : Uclink::references(there.usecode().record(c)))
			if (r.classId != c && r.offset > 0x80 && there.usecode().hasClass(r.classId))
				calling = c;
	QVERIFY(usecodeEgg > 0 && calling > 0);
	Editor te;
	te.setWorld(&there);
	QVERIFY(addShape(there, 115, shape) && addShape(there, 115, spare));	// a barrel by other numbers
	QVERIFY2(copyClass(there, DoorInfo::KeyShape, shape), qPrintable(error));
	QVERIFY2(copyClass(there, calling, scene), qPrintable(error));
	const int glob = there.freeGlob();
	QByteArray record("\1\0\1\1\0\0\0\0", 8);
	record[5] = char(spare & 0xff);
	record[6] = char(spare >> 8);
	there.setGlobRecord(glob, record);
	auto put = [&](int s, int quality, int frame = 0, int mapNum = 0) {
		MapItem it;
		it.shape = uint16_t(s);
		it.quality = uint16_t(quality);
		it.frame = uint8_t(frame);
		it.mapNum = uint8_t(mapNum);
		it.x = uint16_t(2048 + 64 * at++);
		it.y = 2048;
		eggs++;
		return te.addItem(map, it, -1, "put");
	};
	int teleport = -1;
	for (int s = 1; s < 1024 && teleport < 0; s++)
		if (there.shapes().type(s).family == FamilyTeleportEgg)
			teleport = s;
	put(shape, 3);
	put(usecodeEgg, egg);
	put(there.globEggShape(), glob);
	put(teleport, 7, 0, map);
	put(teleport, 7, 0, 3);
	GameNames n;
	n.setMap(map, "Their city");
	n.setShape(shape, "their barrel");
	there.setGameNames(n);
	QVERIFY2(there.save(&error), qPrintable(error));

	// Onto the game as it came: what is missing keeps its number.
	World here;
	QVERIFY2(here.load(data_, QString(), &error), qPrintable(error));
	const QVector<int> free = MapImport::freeNumbers(here);
	QVERIFY(!free.contains(map) && !free.isEmpty());
	const int to = free.last();
	QVERIFY(!MapImport::plan(here, there, map, map).error.isEmpty());
	QVERIFY(!MapImport::plan(here, there, free.first(), to).error.isEmpty());
	const MapImport plain = MapImport::plan(here, there, map, to);
	QVERIFY2(plain.error.isEmpty(), qPrintable(plain.error));
	qInfo("%s", qPrintable((plain.brings + plain.notes).join('\n')));
	QCOMPARE(QStringList(plain.brings + plain.notes).filter("otherwise there").size(), 0);
	QCOMPARE(plain.shapeNumbers.value(shape), shape);
	QCOMPARE(plain.classNumbers.value(scene), scene);
	QCOMPARE(plain.globs.size(), 1);
	const QByteArray usecodeBefore = here.usecode().file(), shapesBefore = here.shapes().shapeFile(), typesBefore = here.shapes().typeFile();
	Editor he;
	he.setWorld(&here);
	QVERIFY(he.importMap(plain));
	QCOMPARE(he.undo()->count(), 1);
	QCOMPARE(here.savedItemCount(to), int(plain.clip.items.size()));
	QCOMPARE(here.gameNames()->maps.value(to), QStringLiteral("Their city"));
	QCOMPARE(here.usecode().record(scene), there.usecode().record(scene));
	QCOMPARE(here.usecode().className(shape), there.usecode().className(shape));
	QCOMPARE(here.usecode().events(scene), there.usecode().events(scene));
	auto find = [](const World &w, int m, const std::function<bool(const MapItem &)> &is) {
		int count = 0;
		for (const MapItem &i : w.map(m).items)
			count += !i.deleted && is(i);
		return count;
	};
	QCOMPARE(find(here, to, [&](const MapItem &i) { return i.shape == teleport && i.frame == 0 && i.quality == 7 && i.mapNum == to; }), 1);
	QCOMPARE(find(here, to, [&](const MapItem &i) { return i.source == MapItem::Glob && i.shape == spare; }), 1);
	QCOMPARE(find(here, to, [](const MapItem &i) { return i.source == MapItem::Npc; }), 0);
	he.undo()->undo();
	QVERIFY(here.map(to).empty() && !here.mapNumbers().contains(to));
	QVERIFY(here.usecode().file() == usecodeBefore && here.shapes().shapeFile() == shapesBefore && here.shapes().typeFile() == typesBefore);
	QVERIFY(here.gameNames()->empty());
	he.undo()->redo();
	QVERIFY2(here.save(&error), qPrintable(error));
	World again;
	QVERIFY2(again.load(data_, QString(), &error), qPrintable(error));
	QCOMPARE(again.savedItemCount(to), int(plain.clip.items.size()));
	QCOMPARE(find(again, to, [&](const MapItem &i) { return i.source == MapItem::Glob && i.shape == spare; }), 1);

	// Onto a copy with a mod that took the same numbers for other things, and moved what is called.
	init();
	World taken;
	QVERIFY2(taken.load(data_, QString(), &error), qPrintable(error));
	QVERIFY(addShape(taken, 68, shape) && addShape(taken, 68, spare));
	QVERIFY(copyClass(taken, 68, shape));
	QVERIFY(copyClass(taken, 1409, scene));
	taken.setGlobRecord(glob, QByteArray("\1\0\1\1\0\1\0\0", 8));
	Editor ke;
	ke.setWorld(&taken);
	MapItem uses;
	uses.shape = uint16_t(taken.globEggShape());
	uses.quality = uint16_t(glob);
	uses.x = uses.y = 5000;
	QVERIFY(ke.addItem(3, uses, -1, "egg") >= 0);
	int moved = -1;
	for (const Uclink::Reference &r : Uclink::references(there.usecode().record(calling)))
		if (r.classId != calling && r.offset > 0x80 && moved < 0)
			if (const QByteArray file = longerString(taken.usecode(), r.classId, " and more"); !file.isEmpty())
			{
				moved = r.classId;
				QVERIFY(taken.setUsecodeFile(file, &error));
			}
	QVERIFY2(taken.save(&error), qPrintable(error));	// so that the original is known
	const MapImport other2 = MapImport::plan(taken, there, map, to);
	QVERIFY2(other2.error.isEmpty(), qPrintable(other2.error));
	qInfo("class %d calls %d, moved %d\n%s", scene, calling, moved, qPrintable((other2.brings + other2.notes).join('\n')));
	const int s2 = other2.shapeNumbers.value(shape), spare2 = other2.shapeNumbers.value(spare), c2 = other2.classNumbers.value(scene);
	QVERIFY(s2 != shape && spare2 != spare && s2 != spare2 && c2 != scene && s2 < 1024);
	QCOMPARE(other2.classNumbers.value(shape), s2);
	QVERIFY(ke.importMap(other2));
	QVERIFY(taken.usecode().hasClass(s2) && taken.usecode().hasClass(c2));
	QCOMPARE(find(taken, to, [&](const MapItem &i) { return i.shape == s2 && i.quality == 3; }), 1);
	QCOMPARE(find(taken, to, [&](const MapItem &i) { return i.shape == usecodeEgg && i.quality == c2 - UsecodeEggClassBase; }), 1);
	QCOMPARE(find(taken, to, [&](const MapItem &i) { return i.source == MapItem::Glob && i.shape == spare2; }), 1);
	QCOMPARE(find(taken, to, [&](const MapItem &i) { return i.source == MapItem::Glob && i.shape == spare; }), 0);
	// Every call goes to the routine it went to there, wherever that is here.
	for (const auto &pair : {qMakePair(scene, c2), qMakePair(shape, s2)})
	{
		const auto was = Uclink::references(there.usecode().record(pair.first)), is = Uclink::references(taken.usecode().record(pair.second));
		QCOMPARE(is.size(), was.size());
		for (int i = 0; i < is.size(); i++)
		{
			QCOMPARE(is[i].classId, other2.classNumbers.value(was[i].classId, was[i].classId));
			QCOMPARE(Uclink::routines(taken.usecode().record(is[i].classId)).indexOf(is[i].offset),
				Uclink::routines(there.usecode().record(was[i].classId)).indexOf(was[i].offset));
			if (was[i].classId == moved)
				QVERIFY(other2.notes.filter("usecode class").size() == 1);
		}
	}
	QCOMPARE(taken.globRecord(glob), QByteArray("\1\0\1\1\0\1\0\0", 8));	// theirs is still theirs

	// The window.
	init();
	MainWindow window;
	window.show();
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	auto load = std::make_unique<World>();
	QVERIFY(load->load(other, QString(), &error));
	ImportDialog dialog(*window.world(), std::move(load));
	dialog.from()->setCurrentIndex(dialog.from()->findData(map));
	QCOMPARE(dialog.to()->findData(map), -1);
	QVERIFY2(dialog.plan().error.isEmpty(), qPrintable(dialog.plan().error));
	if (const QString shot = qEnvironmentVariable("U8_IMPORT_SHOT"); !shot.isEmpty())
	{
		dialog.show();
		dialog.grab().save(shot);
	}
	QVERIFY(window.importMap(dialog.plan()));
	QCOMPARE(window.mapView()->mapNumber(), dialog.plan().to);
	QVERIFY(window.save());
}

// A change of every kind made into a mod, and put on a clean copy: the same game.
void Tests::modFile()
{
	QString error;
	const QString other = temp_.filePath("clean");
	QVERIFY(cleanCopy(data_, other));
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	QVERIFY(Mod::make(w, {}, &error).isNull());
	QVERIFY(error.contains("no mod"));
	QVector<Change> changes;
	QVERIFY2(Changes::find(w, &changes, &error), qPrintable(error));
	QVERIFY2(changes.isEmpty(), qPrintable(listed(changes)));

	Editor e;
	e.setWorld(&w);
	int expected = 0;
	for (int m : {3, 5})	// the map the starting game is on, which is in its item cache too, and another
	{
		for (MapItem::Source source : {MapItem::Fixed, MapItem::NonFixed})
		{
			const int i = plainItem(w, m, source);
			QVERIFY(i >= 0);
			QVERIFY(e.moveItem(m, i, 64, 0, 8));
			const int next = plainItem(w, m, source, i + 1);
			MapItem copy = w.map(m).items[next];
			copy.x = copy.y = 30000;	// far from any it could be taken for
			QVERIFY(e.addItem(m, copy, -1, "add") >= 0);
			QVERIFY(e.deleteItem(m, plainItem(w, m, source, next + 1)));
			expected += 3;
		}
	}
	int chest = -1;
	for (size_t i = 0; i < w.map(5).items.size() && chest < 0; i++)
		if (w.map(5).items[i].source == MapItem::NonFixed && w.map(5).items[i].onMap() && w.holds(w.map(5).items[i]))
			chest = int(i);
	QVERIFY(chest >= 0);
	QVERIFY(e.putInside(5, chest, DoorInfo::KeyShape, 0) >= 0);
	const int devon = npcItem(w, 3, 2);
	NpcStats stats = w.npcStats(2);
	stats.str += 3;
	e.editNpc(2, stats);
	QVERIFY(e.moveItem(3, devon, 32, 0, 0));
	const int glob = w.freeGlob();
	w.setGlobRecord(glob, QByteArray("\1\0\1\1\0\1\0\0", 8));
	TypeInfo type = w.shapes().type(115);
	type.weight ^= 1;
	w.setShapeType(115, type);
	QVector<Frame> frames = w.shapes().frames(115);
	frames.removeLast();
	QVERIFY2(w.setShapeFrames(115, frames, &error), qPrintable(error));
	w.exeTables().weapons[0].baseDamage++;
	w.exeTables().monsters[2].maxHp++;
	w.setFlag(100, 1, 1);
	const QByteArray usecode = longerString(w.usecode(), 1049, " and more");
	QVERIFY(!usecode.isEmpty());
	QVERIFY(w.setUsecodeFile(usecode, &error));
	UcNotes notes = w.ucNotes();
	notes.setRoutineName(1049, w.usecode().routineStarts(1049).last(), "chatter");
	w.setUcNotes(notes);
	GameNames names;
	names.setMap(5, "Tenebrae");
	w.setGameNames(names);
	expected += 1 /* key */ + 1 /* Devon */ + 1 /* glob */ + 1 /* shape */ + 2 /* tables */ + 1 /* flag */ + 1 /* usecode */ + 2 /* names */;

	QVERIFY2(Changes::find(w, &changes, &error), qPrintable(error));
	QVERIFY2(changes.size() == expected, qPrintable(QStringLiteral("%1 expected:\n%2").arg(expected).arg(listed(changes))));
	qInfo("%s", qPrintable(listed(changes)));

	// The same mod before the changes are saved and after.
	const QByteArray mod = Mod::make(w, {"Test", "Somebody", "What it is"}, &error);
	QVERIFY2(!mod.isNull(), qPrintable(error));
	QVERIFY2(w.save(&error), qPrintable(error));
	World saved;
	QVERIFY2(saved.load(data_, QString(), &error), qPrintable(error));
	QVERIFY(Mod::make(saved, {"Test", "Somebody", "What it is"}, &error) == mod);
	Mod::Info info;
	QVERIFY(Mod::read(mod, &info, &error));
	QCOMPARE(info.author, QStringLiteral("Somebody"));
	qInfo("%d bytes", int(mod.size()));
	if (qEnvironmentVariableIsSet("U8_MOD_OUT"))
	{
		QFile f(qEnvironmentVariable("U8_MOD_OUT"));
		QVERIFY(f.open(QIODevice::WriteOnly) && f.write(mod) == mod.size());
	}

	// On a clean copy: the game's files byte for byte, but for the order of what is on the loaded map.
	World with;
	Mod::Applied made;
	QVERIFY2(withMod(other, mod, &with, &made, &error), qPrintable(error));
	QVERIFY(with.dirty() && made.there.isEmpty());
	QVERIFY2(with.save(&error), qPrintable(error));
	for (const char *file : {"STATIC/FIXED.DAT", "STATIC/GLOB.FLX", "STATIC/TYPEFLAG.DAT", "STATIC/U8SHAPES.FLX", "USECODE/EUSECODE.FLX", "U8.EXE",
			"u8edit-names.json", "USECODE/EUSECODE.notes.json"})
	{
		QVERIFY2(fileBytes(World::filePath(other, file)) == fileBytes(World::filePath(data_, file)), file);
		QVERIFY2(!fileBytes(World::filePath(data_, file)).isEmpty(), file);
	}
	SaveFile a, b;
	QVERIFY(a.load(saved.saveSource(), &error) && b.load(with.saveSource(), &error));
	for (const auto &f : a.files())
		if (f.first == "NONFIXED.DAT")
		{
			Flex x, y;
			QVERIFY(x.setData(f.second, f.first, &error) && y.setData(b.file(f.first), f.first, &error));
			for (int m = 0; m < x.count(); m++)
				QVERIFY2(m == 3 ? x.size(m) == y.size(m) : x.record(m) == y.record(m), qPrintable(QString::number(m)));
		}
		else if (f.first != "ITEMCACH.DAT")
			QVERIFY2(b.file(f.first) == f.second, qPrintable(f.first));
	World again;
	QVERIFY2(again.load(other, QString(), &error), qPrintable(error));
	const QVector<Change> left = Changes::between(saved, again);
	QVERIFY2(left.isEmpty(), qPrintable(listed(left)));
	QVERIFY(QFile::exists(World::filePath(other, "U8.EXE") + ".orig"));

	// A second time there is nothing to do.
	QVERIFY(Mod::apply(again, mod, &made, &error));
	QVERIFY2(made.clashes.isEmpty() && made.done.isEmpty() && made.files.isEmpty(), qPrintable((made.clashes + made.done).join('\n')));

	// Damaged, foreign, or meant for somewhere else.
	QVERIFY(!Mod::apply(again, "{}", &made, &error));
	QVERIFY(!Mod::apply(again, "PK", &made, &error));
	QVERIFY(!Mod::apply(again, R"({"u8mod": 3, "files": []})", &made, &error) && error.contains("newer"));
	QVERIFY(!Mod::apply(again, R"({"u8mod": 1, "files": [{"path": "../../etc/x", "whole": {"a": 1}}]})", &made, &error));
	QVERIFY(error.contains("does not know"));
	const QString third = temp_.filePath("third");
	QVERIFY(cleanCopy(other, third));
	for (const char *file : {"STATIC/FIXED.DAT", "SAVEGAME/U8SAVE.000"})
		QVERIFY(QFile::remove(World::filePath(third, file)) && QFile::rename(World::filePath(third, file) + ".orig", World::filePath(third, file)));
	QByteArray hurt = mod;
	const int in = int(hurt.indexOf("\"edits\"", hurt.indexOf("FIXED.DAT") - 4000));
	QVERIFY(in > 0);
	hurt.replace(hurt.indexOf('"', hurt.indexOf('[', in)) + 1, 4, "AAAA");
	World half;
	QVERIFY2(half.load(third, QString(), &error), qPrintable(error));
	QVERIFY2(Mod::apply(half, hurt, &made, &error), qPrintable(error));
	QVERIFY(!made.clashes.isEmpty() && made.files.isEmpty());
	QVERIFY2(made.clashes.join('\n').contains("damaged"), qPrintable(made.clashes.join('\n')));
}

// Two mods on one copy, in either order; and two that change the same thing.
void Tests::modsTogether()
{
	QString error;
	const QString one = temp_.filePath("one"), two = temp_.filePath("two");
	QVERIFY(cleanCopy(data_, one) && cleanCopy(data_, two));
	int moved = -1;
	auto makeMod = [&](const std::function<void(World &, Editor &)> &change) {
		World w;
		if (!w.load(data_, QString(), &error))
			return QByteArray();
		Editor e;
		e.setWorld(&w);
		change(w, e);
		return Mod::make(w, {}, &error);
	};
	auto addTo = [](World &w, Editor &e, int m, MapItem::Source source, int x) {
		MapItem copy = w.map(m).items[plainItem(w, m, source)];
		copy.x = uint16_t(x);
		return e.addItem(m, copy, -1, "add") >= 0;
	};
	const QByteArray a = makeMod([&](World &w, Editor &e) {
		moved = plainItem(w, 3, MapItem::Fixed);
		QVERIFY(e.moveItem(3, moved, 64, 0, 0));
		for (int m : {3, 5})
			QVERIFY(addTo(w, e, m, MapItem::Fixed, 1024) && addTo(w, e, m, MapItem::NonFixed, 1024));
		w.exeTables().weapons[0].baseDamage++;
		w.setFlag(100, 1, 1);
		GameNames n;
		n.setMap(5, "Five");
		w.setGameNames(n);
	});
	const QByteArray b = makeMod([&](World &w, Editor &e) {
		QVERIFY(e.moveItem(3, plainItem(w, 3, MapItem::Fixed, moved + 1), 64, 0, 0));
		for (int m : {3, 5})
			QVERIFY(addTo(w, e, m, MapItem::Fixed, 2048) && addTo(w, e, m, MapItem::NonFixed, 2048));
		QVERIFY(e.putInside(3, npcItem(w, 3, 2), DoorInfo::KeyShape, 0) >= 0);
		w.exeTables().weapons[1].baseDamage++;
		w.setFlag(140, 1, 1);
		GameNames n;
		n.setMap(5, "Cinco");
		n.setMap(6, "Six");
		w.setGameNames(n);
	});
	QVERIFY2(!a.isNull() && !b.isNull(), qPrintable(error));
	auto putOn = [&](const QString &dir, const QByteArray &mod) {
		World w;
		Mod::Applied made;
		return withMod(dir, mod, &w, &made, &error) && w.save(&error);
	};
	QVERIFY2(putOn(one, a), qPrintable(error));
	QVERIFY2(putOn(one, b), qPrintable(error));
	QVERIFY2(putOn(two, b), qPrintable(error));
	QVERIFY2(putOn(two, a), qPrintable(error));
	World x, y, sold;
	QVERIFY(x.load(one, QString(), &error) && y.load(two, QString(), &error) && sold.load(data_, QString(), &error));
	const QVector<Change> all = Changes::between(sold, x);
	QVERIFY2(all.size() == 2 + 8 + 1 + 2 + 2 + 1, qPrintable(listed(all)));
	QCOMPARE(x.gameNames()->maps.value(5), QStringLiteral("Five"));	// what this copy had stays
	QCOMPARE(y.gameNames()->maps.value(5), QStringLiteral("Cinco"));
	QCOMPARE(x.gameNames()->maps.value(6), QStringLiteral("Six"));
	y.setGameNames(*x.gameNames());
	const QVector<Change> left = Changes::between(x, y);
	QVERIFY2(left.isEmpty(), qPrintable(listed(left)));

	// The same item, elsewhere.
	const QByteArray c = makeMod([&](World &w, Editor &e) {
		QVERIFY(e.moveItem(3, moved, 0, 64, 0));
		w.exeTables().weapons[0].baseDamage += 2;
		w.setFlag(120, 1, 1);
	});
	Mod::Applied made;
	QVERIFY(Mod::apply(x, c, &made, &error));
	QCOMPARE(made.clashes.size(), 2);
	QVERIFY(made.clashes[0].contains("map 3's fixed items"));
	QVERIFY(made.files.isEmpty());
	// Without the original to go by the item is looked for, and it is not there as it was.
	QVERIFY(QFile::remove(World::filePath(one, "STATIC/FIXED.DAT") + ".orig"));
	QVERIFY(Mod::apply(x, c, &made, &error));
	QVERIFY(made.clashes[0].contains("map 3's fixed items"));
	QVERIFY(made.files.isEmpty());
}

// Usecode of two mods: apart, in one class, and where one moved a routine the other calls.
void Tests::modUsecode()
{
	QString error;
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const Usecode &u = w.usecode();
	// A class whose string made longer moves a routine that others call, and one of those.
	int called = -1, caller = -1, apart = -1;
	QByteArray first, second, third;
	for (int k = 0; k < u.classCount() && (caller < 0 || apart < 0); k++)
	{
		if (!u.hasClass(k))
			continue;
		const QByteArray file = longerString(u, k, " and more");
		if (file.isEmpty())
			continue;
		Usecode after;
		QVERIFY(after.setData(file, &error));
		if (called < 0)
		{
			int n = 0;
			for (int o = 0; o < u.classCount() && n < 40; o++)
				if (o != k && u.hasClass(o) && u.record(o) != after.record(o))
				{
					n++;
					const QByteArray changed = longerString(u, o, " as well");
					if (!changed.isEmpty())
					{
						called = k;
						caller = o;
						first = file;
						second = changed;
						break;
					}
				}
			continue;
		}
		Usecode one;
		QVERIFY(one.setData(first, &error));
		// Neither calls the other, nor changes another class both change.
		bool free = k != caller;
		for (int o = 0; o < u.classCount() && free; o++)
			free = !u.hasClass(o) || one.record(o) == u.record(o) || after.record(o) == u.record(o);
		if (free && one.record(k) == u.record(k) && after.record(called) == u.record(called))
		{
			apart = k;
			third = file;
		}
	}
	QVERIFY(called >= 0 && caller >= 0 && apart >= 0);
	auto modOf = [&](const QByteArray &file) {
		World m;
		return m.load(data_, QString(), &error) && m.setUsecodeFile(file, &error) ? Mod::make(m, {}, &error) : QByteArray();
	};
	const QByteArray a = modOf(first), b = modOf(second), c = modOf(third);
	QVERIFY2(!a.isNull() && !b.isNull() && !c.isNull(), qPrintable(error));
	QVERIFY(w.setUsecodeFile(first, &error) && w.save(&error));
	World on;
	QVERIFY(on.load(data_, QString(), &error));
	Mod::Applied made;
	auto put = [&](const World &at, const QByteArray &mod) {
		Usecode out;
		const bool good = Mod::apply(at, mod, &made, &error) && made.clashes.isEmpty() && made.done.size() == 1
			&& out.setData(made.files.value(World::filePath(data_, "USECODE/EUSECODE.FLX")), &error);
		if (!good)
			qWarning("%s", qPrintable(error + made.clashes.join('\n')));
		return good ? out : Usecode();
	};
	// The caller follows the routine that was moved: as if the one had been edited after the other.
	const QByteArray inTurn = [&] {
		Usecode x;
		return x.setData(first, &error) ? longerString(x, caller, " as well") : QByteArray();
	}();
	Usecode wanted;
	QVERIFY(wanted.setData(inTurn, &error));
	qInfo("%d and its caller %d", called, caller);
	QVERIFY(put(on, b).file() == wanted.file());
	QVERIFY(Mod::apply(on, c, &made, &error));
	QVERIFY2(made.clashes.isEmpty(), qPrintable(made.clashes.join('\n')));
	Usecode both, x, y;
	QVERIFY(both.setData(made.files.value(World::filePath(data_, "USECODE/EUSECODE.FLX")), &error));
	QVERIFY(x.setData(first, &error) && y.setData(third, &error));
	QCOMPARE(both.record(called), x.record(called));
	QCOMPARE(both.record(apart), y.record(apart));
}

namespace
{

// The class's text with the first of these parts for the second, compiled; empty when it cannot be.
QByteArray withText(const QByteArray &file, int k, const QVector<QPair<QString, QString>> &parts)
{
	Usecode u;
	QString error;
	if (!u.setData(file, &error))
		return QByteArray();
	QString text = Ucdecomp::classText(u.record(k), k, &u, &error);
	for (const auto &p : parts)
	{
		if (text.count(p.first) != 1)
		{
			qWarning("%d times: %s", int(text.count(p.first)), qPrintable(p.first));
			return QByteArray();
		}
		text.replace(p.first, p.second);
	}
	Uclink::Result r;
	QVector<Uclink::Problem> problems;
	if (Uclink::apply(u, k, text, &r, &problems))
		return r.file;
	for (const Uclink::Problem &p : problems)
		qWarning("%d: %s", p.line, qPrintable(p.text));
	return QByteArray();
}

}

// A mod's usecode follows the code: into a translation, a class and a routine another mod changed, and the
// other languages' files. Where both change the same, neither is lost in silence.
void Tests::modFollows()
{
	enum { Stalegg = 1181, Spitter = 795 };
	QString error;
	World sold;
	QVERIFY2(sold.load(data_, QString(), &error), qPrintable(error));
	const QByteArray original = sold.usecode().file();
	const QString path = World::filePath(data_, "USECODE/EUSECODE.FLX");
	auto modOf = [&](const QByteArray &file) {
		World m;
		return !file.isEmpty() && m.load(data_, QString(), &error) && m.setUsecodeFile(file, &error) ? Mod::make(m, {}, &error) : QByteArray();
	};
	Mod::Applied made;
	// The usecode with the mod on, or nothing when it cannot be put on (made says why).
	auto on = [&](const QByteArray &file, const QByteArray &mod) {
		World w;
		World::Recovered work;
		if (file != original)
			work.files.insert(path, file);
		if (!w.load(data_, QString(), &error, work) || !Mod::apply(w, mod, &made, &error) || !made.clashes.isEmpty())
			return QByteArray();
		return made.files.value(path, file);
	};
	const QString quake = "    Camera::startQuake(1);\n", stop = "    Camera::stopQuake();\n", fire = "    temp = spawn 795::00de(arg_6);\n",
		bark = "(ptr)\"spitter \"";
	const QVector<QPair<QString, QString>> noQuake = {{quake, ""}}, longer = {{"spawn 1409::1c19(0, 60)", "spawn 1409::1c19(0, 90)"}},
		branch = {{stop, stop + "    if (Item::getQuality(arg_6) == 7) {\n        return;\n    }\n"}};
	const QByteArray a = modOf(withText(original, Stalegg, noQuake)), b = modOf(withText(original, Stalegg, longer)),
		c = modOf(withText(original, Stalegg, branch));
	QVERIFY2(!a.isEmpty() && !b.isEmpty() && !c.isEmpty(), qPrintable(error));
	QVERIFY(!a.contains("\"records\""));

	// Three changes of one routine, in any order, are the three made by hand.
	const QByteArray all = withText(original, Stalegg, noQuake + longer + branch);
	QVERIFY(!all.isEmpty());
	QVector<QByteArray> mods = {a, b, c};
	std::sort(mods.begin(), mods.end());
	do
	{
		QByteArray file = original;
		for (const QByteArray &m : mods)
			file = on(file, m);
		QVERIFY2(file == all, qPrintable(made.clashes.join('\n')));
		for (const QByteArray &m : mods)
			QVERIFY(on(file, m) == file && made.done.isEmpty() && made.there.size() == 1);
	} while (std::next_permutation(mods.begin(), mods.end()));

	// The same place changed otherwise.
	const QByteArray other = withText(original, Stalegg, {{"spawn 1409::1c19(0, 60)", "spawn 1409::1c19(0, 10)"}});
	QVERIFY(on(other, b).isEmpty());
	QVERIFY2(made.clashes.size() == 1 && made.clashes[0].contains("same place") && made.files.isEmpty(), qPrintable(made.clashes.join('\n')));
	QVERIFY(on(other, a) == withText(other, Stalegg, noQuake));

	// A translation: code goes in, and a text that is another one there is left. (The .orig is the translation.)
	QHash<int, QVector<QByteArray>> strings = Language::usecodeStrings(original, &error);
	for (QVector<QByteArray> &of : strings)
		for (QByteArray &s : of)
			if (s.size() > 3)
				s = "Zzz" + s;
	const QByteArray translated = Language::rebuildUsecode(original, strings, &error);
	QVERIFY2(!translated.isEmpty(), qPrintable(error));
	const QByteArray fireOff = modOf(withText(original, Spitter, {{fire, ""}})), text = modOf(withText(original, Spitter, {{bark, "(ptr)\"fire spitter \""}})),
		both = modOf(withText(original, Spitter, {{fire, ""}, {bark, "(ptr)\"fire spitter \""}}));
	{
		QFile f(path);
		QFile::setPermissions(path, QFile::permissions(path) | QFileDevice::WriteOwner);
		QVERIFY(f.open(QIODevice::WriteOnly) && f.write(translated) == translated.size());
	}
	Usecode zzz;
	QVERIFY(zzz.setData(translated, &error));
	QString there = Ucdecomp::classText(zzz.record(Spitter), Spitter, &zzz, &error);
	const QString moved = there.mid(there.indexOf("    temp = spawn 795::"), fire.size());
	const QByteArray quiet = withText(translated, Spitter, {{moved, ""}});
	QVERIFY(!quiet.isEmpty());
	QVERIFY(on(translated, fireOff) == quiet && made.left.isEmpty());
	QVERIFY(on(translated, both) == quiet);
	QCOMPARE(made.left.size(), 1);
	QVERIFY(on(translated, text) == translated && made.done.isEmpty());
	QCOMPARE(made.left.size(), 1);
	// But a text another mod changed is in the way, not left.
	QFile f(path);
	QVERIFY(f.open(QIODevice::WriteOnly) && f.write(original) == original.size());
	f.close();
	QVERIFY(on(withText(original, Spitter, {{bark, "(ptr)\"spitting thing \""}}), text).isEmpty());
	QVERIFY(made.clashes.size() == 1);

	// The French and German usecode beside it.
	const QString german = QFileInfo(path).dir().filePath("GUSECODE.FLX");
	QFile g(german);
	QVERIFY(g.open(QIODevice::WriteOnly) && g.write(translated) == translated.size());
	g.close();
	QVERIFY(!on(original, both).isEmpty());
	QVERIFY(made.files.value(german) == quiet);
	QCOMPARE(made.left.size(), 1);
	QVERIFY(QFile::remove(german));

	// Routines two mods add to one class, one of them for an event, and one called from another class.
	const QByteArray one = withText(original, Stalegg, {{"class 1181 STALEGG\n", "class 1181 STALEGG\n\nroutine use {\n    long arg_6;\n    Item::setQuality(arg_6, 3);\n}\n"}});
	const QByteArray two = withText(original, Stalegg, {{"class 1181 STALEGG\n", "class 1181 STALEGG\n\nroutine calm {\n    long arg_6;\n    Item::setQuality(arg_6, 5);\n}\n"},
		{quake, "    1181::calm(arg_6);\n"}});
	QVERIFY(!one.isEmpty() && !two.isEmpty());
	const QByteArray m1 = modOf(one), m2 = modOf(two);
	const QByteArray x = on(on(original, m1), m2), y = on(on(original, m2), m1);
	QVERIFY2(!x.isEmpty() && !y.isEmpty(), qPrintable(error + made.clashes.join('\n')));
	for (const QByteArray &file : {x, y})
	{
		Usecode u;
		QVERIFY(u.setData(file, &error));
		QCOMPARE(u.routineStarts(Stalegg).size() >= 4, true);
		QVERIFY(u.events(Stalegg) & 1u << Ucode::EventUse);
		const QString t = Ucdecomp::classText(u.record(Stalegg), Stalegg, &u, &error);
		const int calm = int(t.indexOf("Item::setQuality(arg_6, 5)"));
		const QString start = t.mid(t.lastIndexOf("{    // ", calm) + 8, 4);
		QVERIFY2(calm > 0 && t.contains("1181::" + start + "(arg_6);"), qPrintable(t));
		QVERIFY(on(file, m1) == file && on(file, m2) == file);
	}
}

// Without the original to compare with, a map's change is made by what the items are; and two mods may each
// change a flag of one shape.
void Tests::modByContent()
{
	QString error;
	const QString one = temp_.filePath("one"), fixed = "STATIC/FIXED.DAT";
	QVERIFY(cleanCopy(data_, one));
	auto makeMod = [&](const std::function<void(World &, Editor &)> &change) {
		World w;
		if (!w.load(data_, QString(), &error))
			return QByteArray();
		Editor e;
		e.setWorld(&w);
		change(w, e);
		return Mod::make(w, {}, &error);
	};
	int item = -1;
	auto type = [](World &w, bool solid) {
		TypeInfo t = w.shapes().type(115);
		(solid ? t.solid : t.sea) ^= 1;
		w.setShapeType(115, t);
	};
	const QByteArray a = makeMod([&](World &w, Editor &e) {
		item = plainItem(w, 5, MapItem::Fixed);
		QVERIFY(e.moveItem(5, item, 64, 0, 0));
		type(w, true);
	});
	const QByteArray b = makeMod([&](World &w, Editor &e) {
		QVERIFY(e.deleteItem(5, plainItem(w, 5, MapItem::Fixed, item + 1)));
		type(w, false);
	});
	QVERIFY(!a.isNull() && !b.isNull());
	auto put = [&](const QByteArray &mod, Mod::Applied *made) {
		World w;
		return withMod(one, mod, &w, made, &error) && w.save(&error);
	};
	Mod::Applied made;
	QVERIFY2(put(b, &made), qPrintable(error));
	QVERIFY(QFile::remove(World::filePath(one, fixed) + ".orig") && QFile::remove(World::filePath(one, "STATIC/TYPEFLAG.DAT") + ".orig"));
	QVERIFY2(put(a, &made), qPrintable(error + made.clashes.join('\n')));
	QCOMPARE(made.done.size(), 2);
	QVERIFY(QFile::remove(World::filePath(one, fixed) + ".orig"));
	World sold, x;
	QVERIFY(sold.load(data_, QString(), &error) && x.load(one, QString(), &error));
	QCOMPARE(x.shapes().type(115).solid, !sold.shapes().type(115).solid);
	QCOMPARE(x.shapes().type(115).sea, !sold.shapes().type(115).sea);
	const QVector<Change> all = Changes::between(sold, x);
	QVERIFY2(all.size() == 3, qPrintable(listed(all)));
	QVERIFY(Mod::apply(x, a, &made, &error));
	QVERIFY2(made.done.isEmpty() && made.clashes.isEmpty(), qPrintable((made.done + made.clashes).join('\n')));
}

// The window: the list leads to its places, the mod is written, and put on a copy as work to save.
void Tests::modWindow()
{
	QString error;
	const QString other = temp_.filePath("clean"), file = temp_.filePath("test.u8mod");
	QVERIFY(cleanCopy(data_, other));
	MainWindow window;
	window.show();
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	window.showChanges();
	ChangesView *view = window.changesView();
	QCOMPARE(view->list()->topLevelItemCount(), 0);
	Editor *e = window.editor();
	const int item = plainItem(*window.world(), 5, MapItem::Fixed), gone = plainItem(*window.world(), 5, MapItem::Fixed, item + 1);
	QVERIFY(e->moveItem(5, item, 64, 0, 0) && e->deleteItem(5, gone));
	e->editFlag(100, 1, 1);
	window.showChanges();
	QCOMPARE(view->changes().size(), 3);
	QCOMPARE(view->list()->topLevelItemCount(), 2);
	window.openMap(3);
	QTreeWidgetItem *map = view->list()->topLevelItem(0);
	QCOMPARE(map->childCount(), 2);
	for (int i = 0; i < 2; i++)
	{
		window.openMap(3);
		emit view->list()->itemActivated(map->child(i), 0);
		QCOMPARE(window.mapView()->mapNumber(), 5);
	}
	if (const QString shot = qEnvironmentVariable("U8_CHANGES_SHOT"); !shot.isEmpty())
		view->window()->grab().save(shot);
	QVERIFY(window.exportMod(file, {"Test", QString(), QString()}));
	QVERIFY(window.save());

	// Put on the copy, over a change of its own not saved yet.
	QVERIFY2(window.loadWorld(other, QString(), &error), qPrintable(error));
	e->editFlag(140, 1, 1);
	QVERIFY(window.applyMod(file, false));
	QVERIFY(window.world()->dirty());
	QCOMPARE(window.world()->flag(100, 1), 1);
	QCOMPARE(window.world()->flag(140, 1), 1);
	QVERIFY(!QFile::exists(World::filePath(other, "STATIC/FIXED.DAT") + ".orig"));
	QVERIFY(window.save());
	World ours, theirs;
	QVERIFY(ours.load(data_, QString(), &error) && theirs.load(other, QString(), &error));
	const QVector<Change> left = Changes::between(ours, theirs);
	QVERIFY2(left.size() == 1 && left[0].flag == 140, qPrintable(listed(left)));

	// With a saved game of the player's open: what new games start from is still where it goes.
	const QString mine = QDir(other).filePath("SAVEGAME/U8SAVE.001");
	QVERIFY(QFile::copy(World::filePath(other, "SAVEGAME/U8SAVE.000"), mine));
	QVERIFY(cleanCopy(other, temp_.filePath("third")));
	const QString third = temp_.filePath("third");
	const QString start = World::filePath(third, "SAVEGAME/U8SAVE.000");
	QVERIFY(QFile::remove(start) && QFile::rename(start + ".orig", start));
	const QByteArray before = fileBytes(QDir(third).filePath("SAVEGAME/U8SAVE.001"));
	QVERIFY2(window.loadWorld(third, QDir(third).filePath("SAVEGAME/U8SAVE.001"), &error), qPrintable(error));
	QVERIFY(window.applyMod(file, false));
	QVERIFY(window.world()->pendingFiles().join(' ').contains("U8SAVE.000"));
	QVERIFY(window.save());
	QCOMPARE(fileBytes(QDir(third).filePath("SAVEGAME/U8SAVE.001")), before);
	World fresh;
	QVERIFY(fresh.load(third, QString(), &error));
	QCOMPARE(fresh.flag(100, 1), 1);

	// One in the way is told, and nothing changes.
	QVERIFY2(window.loadWorld(other, QString(), &error), qPrintable(error));
	QVERIFY(e->moveItem(5, plainItem(*window.world(), 5, MapItem::Fixed), 0, 32, 0));
	QString asked;
	QTimer::singleShot(0, &window, [&asked] {
		if (auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget()))
		{
			asked = box->text() + box->informativeText();
			box->button(QMessageBox::Ok)->click();
		}
	});
	QVERIFY(!window.applyMod(file, false));
	QVERIFY2(asked.contains("map 5's fixed items"), qPrintable(asked));
}

void Tests::liveLink()
{
	MainWindow window;
	window.resize(1200, 800);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	const World *w = window.world();
	window.openMap(w->mapNumbers().contains(5) ? 5 : w->mapNumbers().last());
	QVERIFY(window.mapView()->mapNumber() != 3);
	LiveLink *live = window.live();
	QSignalSpy started(live, &LiveLink::started), ended(live, &LiveLink::ended), arrived(live, &LiveLink::arrived);
	live->wantState(true);
	QVERIFY(live->listen());
	auto frame = [](char kind, const QByteArray &data) {
		QByteArray f(4, 0);
		qToLittleEndian(quint32(data.size()), f.data());
		return f + kind + data;
	};
	QByteArray heard;
	auto hears = [&](QTcpSocket &game, const QByteArray &line) {
		return QTest::qWaitFor([&] {
			heard += game.readAll();
			return heard.contains(line);
		}, 3000);
	};

	QTcpSocket stranger;
	stranger.connectToHost(QHostAddress::LocalHost, quint16(live->port()));
	QVERIFY(stranger.waitForConnected());
	stranger.write(frame('T', "guess"));
	QTRY_COMPARE(stranger.state(), QAbstractSocket::UnconnectedState);
	QVERIFY(!live->connected());

	QTcpSocket game;
	game.connectToHost(QHostAddress::LocalHost, quint16(live->port()));
	QVERIFY(game.waitForConnected());
	const QByteArray hello = frame('T', live->token().toUtf8()) + frame('H', "version 1\ngame u8\nmode play\ndata /d\nhome /a b/c\n");
	game.write(hello.left(7));
	game.flush();
	QTest::qWait(50);
	QCOMPARE(started.size(), 0);
	game.write(hello.mid(7));
	QTRY_COMPARE(live->home(), QStringLiteral("/a b/c"));
	QCOMPARE(started.size(), 1);
	QVERIFY(hears(game, "state 1\n"));

	// The introduction: no control yet, so the Avatar is not sent.
	live->goTo(4, 100, 200, 8);
	game.write(frame('B', "") + frame('W', "3 14303 4823 8 14295 4815 28 155 0"));
	QTRY_COMPARE(window.mapView()->mapNumber(), 3);
	QCOMPARE(window.mapView()->live().x, 14303);
	const QPointF at = MapRender::toScreen(14303, 4823, 8);
	// The game's camera until then, as in any scene.
	QVERIFY(QLineF(window.mapView()->center(), MapRender::toScreen(14295, 4815, 28)).length() < 2);
	QTest::qWait(50);
	heard += game.readAll();
	QVERIFY(!heard.contains("goto"));
	game.write(frame('W', "3 14303 4823 8 14295 4815 28 156 1"));
	QVERIFY(hears(game, "goto 4 100 200 8\n"));
	game.write(frame('A', "refused goto the game is paused"));
	QTest::qWait(50);
	QVERIFY(live->going());
	game.write(frame('A', "done goto"));
	QTRY_COMPARE(arrived.size(), 1);
	QVERIFY(!live->going());

	// Another map stays open: following pauses, but only for now, and Play from Here goes on with it.
	const int other = w->mapNumbers().contains(5) ? 5 : w->mapNumbers().last();
	QAction *follow = nullptr;
	for (QAction *a : window.findChildren<QAction *>())
		if (a->shortcut() == QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A))
			follow = a;
	QVERIFY(follow && follow->isChecked());
	game.write(frame('W', "4 100 200 8 92 192 28 156 1"));
	QTRY_COMPARE(window.mapView()->mapNumber(), 4);
	game.write(frame('W', "3 14303 4823 8 14295 4815 28 157 1"));	// the player walks onto another map
	QTRY_COMPARE(window.mapView()->mapNumber(), 3);
	window.openMap(other);
	game.write(frame('W', "3 14335 4823 8 14327 4815 28 158 1"));
	QTRY_VERIFY(!follow->isChecked());
	QCOMPARE(window.mapView()->mapNumber(), other);
	QVERIFY(QSettings().value("live/follow", true).toBool());
	game.write(frame('W', "4 14367 4823 8 14359 4815 28 159 1"));
	QTRY_COMPARE(live->where().map, 4);
	QCOMPARE(window.mapView()->mapNumber(), other);
	live->goTo(3, 14303, 4823, 8);
	game.write(frame('A', "done goto"));
	QTRY_COMPARE(window.mapView()->mapNumber(), 3);
	QVERIFY(follow->isChecked());
	// Turned off by hand, it stays off.
	follow->trigger();
	window.openMap(other);
	live->goTo(3, 14303, 4823, 8);
	game.write(frame('A', "done goto"));
	QTRY_VERIFY(!live->going());
	QCOMPARE(window.mapView()->mapNumber(), other);
	follow->trigger();
	QTRY_COMPARE(window.mapView()->mapNumber(), 3);

	// A dead Avatar is nowhere: the view stays where they fell, and the state is told.
	game.write(frame('W', "3 0 0 0 14295 4815 28 160 0 1"));
	QTRY_VERIFY(live->where().dead);
	QCOMPARE(live->where().x, 14303);
	QCOMPARE(window.mapView()->live().x, 14303);
	QVERIFY(QLineF(window.mapView()->center(), at).length() < 2);
	live->goTo(3, 14303, 4823, 8);
	QTest::qWait(50);
	bool told = false;
	for (const QLabel *l : window.findChildren<QLabel *>())
		told |= l->text().contains("Avatar is dead");
	QVERIFY(told);
	QVERIFY(live->going());
	game.write(frame('W', "3 14303 4823 8 14295 4815 28 161 1 0"));	// a saved game was read
	QTRY_VERIFY(!live->where().dead);
	game.write(frame('A', "done goto"));
	QTRY_VERIFY(!live->going());

	// The memory: the Avatar, an item as the map has it, and the same one moved.
	const MapItem *fixed = nullptr;
	for (const MapItem &i : w->map(3).items)
		if (i.onMap() && i.source == MapItem::Fixed)
			fixed = &i;
	QVERIFY(fixed);
	QByteArray memory(ItemCacheFile::memorySize(), 0);
	const int count = ItemCacheFile::Slots;
	auto put = [&](int column, int slot, int v, int bytes) {
		for (int b = 0; b < bytes; b++)
			memory[column * count + slot * bytes + b] = char(v >> 8 * b);
	};
	auto item = [&](int slot, int shape, int x, int y, int z, int next) {
		put(0, slot, x, 2);
		put(2, slot, y, 2);
		put(4, slot, z, 1);
		put(5, slot, shape, 2);
		put(14, slot, next, 2);
	};
	item(1, 1, 14303, 4823, 8, 300);
	item(300, fixed->shape, fixed->x, fixed->y, fixed->z, 301);
	item(301, fixed->shape, fixed->x ^ 32, fixed->y, fixed->z, 0);
	memory[count * 16] = 3;			// the map
	memory[count * 16 + 10] = 1;	// region 0, 0 begins with the Avatar
	QByteArray flags(1024, 0);
	flags[31] = char(0x10);			// flag 252
	const QByteArray before = w->flagBytes();
	game.write(frame('S', memory + flags));
	QTRY_COMPARE(window.mapView()->live().items.size(), 2);
	QCOMPARE(window.mapView()->live().items[0].source, MapItem::Npc);
	QCOMPARE(window.mapView()->live().items[1].record, 301);
	QVERIFY(!w->dirty());
	QCOMPARE(w->flagBytes(), before);
	QTableWidget *table = window.findChild<FlagsView *>()->findChild<QTableWidget *>();
	QVERIFY(!table->isColumnHidden(7));
	bool seen = false;
	for (int i = 0; i < table->rowCount(); i++)
		if (table->item(i, 0)->text() == "252" && table->item(i, 1)->text() == "1")
		{
			QCOMPARE(table->item(i, 7)->text(), QStringLiteral("1"));
			seen = true;
		}
	QVERIFY(seen);

	game.disconnectFromHost();
	QTRY_COMPARE(ended.size(), 1);
	QCOMPARE(window.mapView()->live().map, -1);
	QVERIFY(table->isColumnHidden(7));

	// The last save is the newest but the one the game started from.
	QTemporaryDir home;
	QVERIFY(QDir(home.path()).mkpath("SAVEGAME"));
	QVERIFY(MainWindow::lastSave(home.path()).isEmpty());
	int age = 30;
	for (const char *name : {"U8SAVE.002", "U8SAVE.001", "U8SAVE.000"})
	{
		QFile f(home.filePath(QStringLiteral("SAVEGAME/") + name));
		QVERIFY(f.open(QIODevice::WriteOnly));
		QVERIFY(f.setFileTime(QDateTime::currentDateTime().addSecs(-(age -= 10)), QFileDevice::FileModificationTime));
	}
	QVERIFY(MainWindow::lastSave(home.path()).endsWith("U8SAVE.001"));
}

// The real port, when U8_PORT names it, on a recorded walk (U8_REPLAY, a session that starts from a new game):
// the map goes along to where it ends, and the port refuses to change what it replays.
// The running game's items beside the edited map's, and changed from here: a stand-in for the game has the saved game's
// own item slots.
// A scene played by the editor itself, of every kind of step, then all the game's own.
void Tests::scenePreview()
{
	QString error;
	MainWindow window;
	window.resize(1400, 900);
	window.show();
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	const World &w = *window.world();
	ScenesView *view = window.scenesView();
	ScenePreview *preview = window.scenePreview();
	preview->setSound(false);
	QVERIFY(window.openMap(3));

	// Devon, on the shore where the game begins.
	const MapItem *devon = nullptr;
	for (const MapItem &it : w.map(3).items)
		if (it.source == MapItem::Npc && it.record == 2)
			devon = &it;
	QVERIFY(devon);
	const MapItem before = *devon;
	auto step = [](SceneStep::Kind kind, int who, int a = 0, int b = 0) {
		SceneStep s;
		s.kind = kind;
		s.who = who;
		s.a = a;
		s.b = b;
		return s;
	};
	Scene scene;
	scene.name = "TRY";
	SceneStep walk = step(SceneStep::Walk, 2);
	walk.x = before.x - 128;
	walk.y = before.y;
	walk.z = before.z;
	SceneStep say = step(SceneStep::Say, 2);
	say.text = QStringLiteral("One two three four five six seven.");
	SceneStep unknown = step(SceneStep::Animate, -1, 0, 1);
	unknown.by = "arg_6";
	SceneStep code = step(SceneStep::Code, 1);
	code.text = "temp = 1;";
	SceneStep look = step(SceneStep::CameraTo, 1, 5);
	look.x = before.x + 512;
	look.y = before.y;
	look.z = 0;
	scene.steps = {walk, step(SceneStep::Turn, 2, 0), say, step(SceneStep::Wait, 1, 10), unknown, code, look, step(SceneStep::FadeOut, 1),
		step(SceneStep::FadeIn, 1), step(SceneStep::Music, 1, 3), step(SceneStep::Sound, 1, 4), step(SceneStep::Animate, 2, 0, 2)};
	{
		ScenePlay play(w, scene, 0, 3);
		QVERIFY2(play.problem().isEmpty(), qPrintable(play.problem()));
		QMap<int, int> began;
		bool moved = false, heardTune = false;
		QSet<int> frames;
		int most = 0;
		while (play.tick() && play.ticks() < 3000)
		{
			if (!began.contains(play.step()))
				began.insert(play.step(), play.ticks());
			const auto &a = play.actors()[2];
			if (play.step() == 0)
			{
				moved |= a.now.x != before.x && a.now.x != walk.x;
				frames << a.now.frame;
			}
			if (play.step() == 2)
				QCOMPARE(play.said().value(0).text, say.text);
			most = std::max(most, int(play.faded() * 100));
			for (const auto &h : play.takeHeard())
				heardTune |= h.music && h.number == 3;
		}
		QVERIFY(play.over());
		QVERIFY(moved && frames.size() > 3 && heardTune);
		QCOMPARE(most, 100);
		QCOMPARE(play.faded(), 0.0);
		QCOMPARE(play.cameraX(), look.x);
		QCOMPARE(began[4 + 2] - began[3], 30);		// a second; the two between are passed over
		QCOMPARE(QList<int>(play.skipped().keys()), (QList<int>{4, 5}));
		QVERIFY(play.skippedText().contains("arg_6"));
	}
	{
		// From the third: Devon is where the first took them.
		ScenePlay play(w, scene, 2, 3);
		QCOMPARE(int(play.actors()[2].now.x), walk.x);
		QCOMPARE(play.actors()[2].dir, 0);
		play.tick();
		QCOMPARE(play.step(), 2);
		QCOMPARE(play.said().size(), 1);
	}

	// Of an if and its else, one is played.
	{
		Scene both;
		both.name = "BOTH";
		auto line = [&](const char *text) { SceneStep s = step(SceneStep::Code, 1); s.text = text; return s; };
		SceneStep one = step(SceneStep::Wait, 1, 10), two = step(SceneStep::Wait, 1, 100);
		one.depth = two.depth = 1;
		both.steps = {line("if (flag[3]) {"), one, line("} else {"), two, line("}"), step(SceneStep::Wait, 1, 10)};
		ScenePlay play(w, both, 0, 3);
		while (play.tick() && play.ticks() < 3000)
			;
		QVERIFY2(play.ticks() > 55 && play.ticks() < 75, qPrintable(QString::number(play.ticks())));
		QVERIFY(play.skipped().contains(3) && !play.skipped().contains(1));
	}

	// Every scene of the game comes to its end, and the world stays as it is.
	const QByteArray usecode = w.usecode().file();
	int played = 0;
	for (int c = 0; c < w.usecode().classCount(); c++)
		for (const auto &p : Scenes::played(w.usecode(), c))
		{
			Scene s;
			QVERIFY(Scenes::open(w.usecode(), c, p.start, &s, &error));
			ScenePlay play(w, s, 0, 3);
			QVERIFY(play.problem().isEmpty());
			while (play.tick() && play.ticks() < 100000)
				;
			QVERIFY2(play.over(), qPrintable(QStringLiteral("%1 %2 at step %3").arg(c).arg(p.start).arg(play.step())));
			played++;
		}
	QVERIFY(played > 50);

	// In the window: the execution at the docks, with its buttons.
	view->showPlayed(1155, w.usecode().eventOffset(1155, 7));
	const QImage quiet = window.mapView()->grabView();
	emit view->playAsked(34);
	QVERIFY(preview->active() && preview->isVisible());
	QCOMPARE(window.mapView()->mapNumber(), 3);
	preview->setPaused(true);
	preview->advance(3);
	QCOMPARE(preview->play()->step(), 34);
	QCOMPARE(window.mapView()->live().said.size(), 1);
	QVERIFY(window.mapView()->live().said[0].text.startsWith("Toran, you have been accused"));
	QVERIFY(preview->text().contains("step 35 of 184"));
	QVERIFY(window.mapView()->grabView() != quiet);
	if (const QString to = qEnvironmentVariable("U8EDIT_SHOTS"); !to.isEmpty())
		window.grab().save(to + "/preview.png");
	// Another map ends it.
	QVERIFY(window.openMap(5));
	QVERIFY(!preview->active() && !preview->isVisible());
	QVERIFY(!window.mapView()->live().preview);
	// An unfinished one, never put in the usecode, plays; what is changed meanwhile ends it.
	const int c = view->newScene();
	QVERIFY(c > 0);
	QVERIFY(window.openMap(3));
	view->addStep(SceneStep::Say);
	emit view->playAsked(0);
	QVERIFY(preview->active());
	preview->stop();
	while (window.editor()->undo()->canUndo())
		window.editor()->undo()->undo();
	QVERIFY(w.usecode().file() == usecode);
	for (const MapItem &it : w.map(3).items)
		if (it.source == MapItem::Npc && it.record == 2)
			QVERIFY(it.sameRecord(before));
}

// Where each line of every class's text has its code.
void Tests::usecodePlaces()
{
	QString error;
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const Usecode &u = w.usecode();
	int routines = 0, inexact = 0, statements = 0;
	for (int c = 0; c < u.classCount(); c++)
	{
		if (!u.hasClass(c))
			continue;
		const UcPlaces p(u, c, w.ucNotes(), nullptr);
		QVERIFY2(p.valid(), qPrintable(QString::number(c)));
		for (const UcPlaces::Routine &r : p.routines())
		{
			routines++;
			inexact += !r.exact;
			QVERIFY(p.text(r.first).contains("routine ") && p.text(r.first).contains(QStringLiteral("// %1").arg(r.start, 4, 16, QLatin1Char('0'))));
			QVERIFY(p.text(r.last).startsWith("}"));
			for (int at = r.start; at < r.end;)
			{
				const int line = p.lineOf(at);
				const auto [from, to] = p.range(at);
				QVERIFY2(line >= r.first && line < r.last && from <= at && at < to && to <= r.end, qPrintable(QStringLiteral("%1:%2").arg(c).arg(at, 0, 16)));
				QCOMPARE(p.lineOf(from), line);
				if (line > r.first)
				{
					// Back again: a line may have more than one place (none has here), the first is taken.
					QCOMPARE(p.lineOf(p.offsetOf(line)), line);
					statements++;
				}
				at = to;
			}
		}
	}
	qInfo("%d routines, %d not exact, %d places", routines, inexact, statements);
	QVERIFY(routines > 1000 && statements > 5000);
	QVERIFY(inexact * 100 < routines);
}

// The running game's scripts in the Usecode tab, told by a stand-in for the game.
void Tests::usecodeRunning()
{
	MainWindow window;
	window.resize(1200, 800);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	UsecodeView *view = window.usecodeView();
	window.tabs()->setCurrentWidget(view);
	const int key = DoorInfo::KeyShape;
	const UcPlaces p(window.world()->usecode(), key, window.world()->ucNotes(), &FlagsView::flagName);
	const UcPlaces::Routine r = p.routines().first();
	const auto [first, next] = p.range(r.start);
	const int line = p.lineOf(next);
	QVERIFY(line > r.first);

	LiveLink *live = window.live();
	live->wantState(true);
	QVERIFY(live->listen());
	auto frame = [](char kind, const QByteArray &data) {
		QByteArray f(4, 0);
		qToLittleEndian(quint32(data.size()), f.data());
		return f + kind + data;
	};
	QTcpSocket game;
	game.connectToHost(QHostAddress::LocalHost, quint16(live->port()));
	QVERIFY(game.waitForConnected());
	game.write(frame('T', live->token().toUtf8()));
	QTRY_VERIFY(live->connected());
	QTreeWidget *list = view->scripts()->list();
	const QByteArray at = QByteArray::number(key) + ' ' + QByteArray::number(next + 1) + " 1 9\n";
	game.write(frame('U', "1155 200 0 7\n" + at));
	QTRY_COMPARE(list->topLevelItemCount(), 2);
	QTreeWidgetItem *row = list->topLevelItem(1);
	QVERIFY2(row->text(1).contains(p.text(line).trimmed()), qPrintable(row->text(1)));
	emit list->itemActivated(row, 0);
	QCOMPARE(view->currentClass(), key);
	QCOMPARE(view->source()->text()->textCursor().blockNumber() + 1, line);
	QCOMPARE(view->source()->text()->marks().value(line), int(CodeText::Waits));
	QCOMPARE(view->source()->text()->marks().size(), 1);

	// The row stays the script's while others end; typing takes the marks away, since the lines move.
	game.write(frame('U', at));
	QTRY_COMPARE(list->topLevelItemCount(), 1);
	QCOMPARE(list->topLevelItem(0), row);
	view->source()->text()->insertPlainText("\n");
	QVERIFY(view->source()->text()->marks().isEmpty());
	view->source()->revert();
	game.write(frame('U', at + "1155 200 0 8\n"));
	QTRY_COMPARE(view->source()->text()->marks().value(line), int(CodeText::Waits));

	// A class changed since the game was started has other lines: none is marked, and the list still tells the game's.
	QTextCursor c = view->source()->text()->document()->find("key blank ");
	QVERIFY(!c.isNull());
	c.insertText("key of a longer name ");
	QVERIFY(view->source()->apply());
	QTRY_VERIFY(view->source()->text()->marks().isEmpty());
	QVERIFY(list->topLevelItem(0)->text(1).contains(p.text(line).trimmed()));
	window.editor()->undo()->undo();
	QTRY_COMPARE(view->source()->text()->marks().value(line), int(CodeText::Waits));
	game.disconnectFromHost();
	QTRY_COMPARE(list->topLevelItemCount(), 0);
	QVERIFY(view->source()->text()->marks().isEmpty());
}

// The running game stopped in a script, by a stand-in for it: breakpoints set and moved, the calls and the variables.
// A class made for trying the debugger: a key whose look is tests/data/debuglook.txt.
static QByteArray debugUsecode(const World &w, QString *error)
{
	const int key = DoorInfo::KeyShape;
	QFile f(QStringLiteral(TESTS_DATA "/debuglook.txt"));
	if (!f.open(QIODevice::ReadOnly))
	{
		*error = f.errorString();
		return QByteArray();
	}
	QString text = Ucdecomp::classText(w.usecode().record(key), key, &w.usecode(), error);
	const int from = int(text.indexOf(QChar('\n'), text.indexOf(QStringLiteral("routine look {")))) + 1;
	const int to = int(text.indexOf(QStringLiteral("\n}\n"), from)) + 1;
	text.replace(from, to - from, QString::fromUtf8(f.readAll()));
	Uclink::Result r;
	QVector<Uclink::Problem> problems;
	if (!Uclink::apply(w.usecode(), key, text, &r, &problems))
		*error = QStringLiteral("line %1: %2").arg(problems.value(0).line).arg(problems.value(0).text);
	return r.file;
}

void Tests::usecodeTrace()
{
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	const QByteArray file = debugUsecode(w, &error);
	QVERIFY2(!file.isEmpty(), qPrintable(error));
	QTemporaryDir dir;
	QFile f(dir.filePath("EUSECODE.FLX"));
	QVERIFY(f.open(QIODevice::WriteOnly) && f.write(file) == file.size());
	f.close();
	Usecode code;
	QVERIFY2(code.load(f.fileName(), &error), qPrintable(error));
	const int key = DoorInfo::KeyShape, look = code.eventOffset(key, Ucode::EventLook);
	// What tools/livedebug.py puts in the game is this text compiled.
	QFile hex(QStringLiteral(TESTS_DATA "/debuglook.hex"));
	QVERIFY(hex.open(QIODevice::ReadOnly));
	const QByteArray compiled = QByteArray::fromHex(hex.readAll().trimmed());
	QVERIFY(!compiled.isEmpty());
	QCOMPARE(code.code(key).mid(look, compiled.size()).toHex(), compiled.toHex());

	// Each instruction in the editor's own machine: where, and what every variable holds, as the Variables list tells it.
	class Host : public UcVm::Host
	{
	public:
		QStringList barks;
		bool intrinsic(UcVm &vm, int number, const char *args, int, uint32_t *result, QString *) override
		{
			*result = 0;
			if (QByteArray(Ucode::intrinsic(number)->name).startsWith("Item::bark"))
				barks << QString::fromLatin1(vm.stringAt(uint32_t(UcVm::dword(args, 4))));
			return true;
		}
	};
	const UcPlaces places(code, key, UcNotes(), &FlagsView::flagName);
	const UcPlaces::Routine *routine = places.routineAt(look);
	QVERIFY(routine && routine->exact);
	QCOMPARE(routine->variables.size(), 5);
	using Row = QPair<int, QStringList>;
	auto told = [&](const StoppedScript &s) {
		Row row(s.frames[0].offset, {});
		for (const StoppedScript::Value &v : s.values(0, routine->variables))
			if (!v.name.startsWith(QLatin1String("arg")))
				row.second << v.name + '=' + v.text;
		return row;
	};
	QVector<Row> here;
	UcVm vm(code);
	vm.setFlags(QByteArray(1024, 0));
	vm.setTrace([&](const UcVm::Step &at) {
		StoppedScript s;
		if (at.offset != look && s.read("stopped step 1 300\nstack 0 0\nat " + QByteArray::number(at.classId) + ' ' + QByteArray::number(at.offset) + ' '
			+ QByteArray::number(at.bp) + "\n\n" + at.stack + at.heap))
			here << told(s);
	});
	Host host;
	QVERIFY2(vm.runEvent(300, key, Ucode::EventLook, 0, host, &error), qPrintable(error));
	QCOMPARE(host.barks, QStringList{"one two"});
	QVERIFY(here.size() > 100);
	QVERIFY2(here.last().second.contains("local_2=10") && here.last().second.contains("local_4=52") && here.last().second.contains("local_10=70000"),
		qPrintable(here.last().second.join(' ')));
	const QString port = qEnvironmentVariable("U8_PORT");
	if (port.isEmpty())
		QSKIP("Set U8_PORT to u8port to compare with the running game.");

	// The same in the real game, stepped through it, from the bytes it sent.
	QProcess game;
	const QString kept = dir.filePath("trace");
	game.setProcessChannelMode(QProcess::MergedChannels);
	game.start("python3", {QStringLiteral(TESTS_DATA "/../../../../tools/livedebug.py"), "--data", qEnvironmentVariable("U8_DATA"), "--port", port, "--trace", kept});
	QVERIFY(game.waitForFinished(100000));
	QVERIFY2(game.exitCode() == 0, game.readAll().constData());
	QFile bytes(kept);
	QVERIFY(bytes.open(QIODevice::ReadOnly));
	QVector<Row> there;
	while (!bytes.atEnd())
	{
		const QByteArray size = bytes.read(4);
		QCOMPARE(size.size(), 4);
		StoppedScript s;
		QVERIFY(s.read(bytes.read(qFromLittleEndian<quint32>(size.constData()))));
		there << told(s);
	}
	QCOMPARE(there.size(), here.size());
	for (int k = 0; k < here.size(); k++)
		QVERIFY2(here[k].first - here[0].first == there[k].first - there[0].first && here[k].second == there[k].second, qPrintable(QStringLiteral("%1: %2 %3; in the game %4 %5").arg(k).arg(here[k].first).arg(here[k].second.join(' '))
			.arg(there[k].first).arg(there[k].second.join(' '))));
}

// Conditions and lists of values as they are written, and what is wrong with them.
void Tests::debugWords()
{
	UcPlaces::Routine r;
	r.variables = {{"local_2", "count", "int", -2}, {"local_6", "local_6", "own string", -6}, {"local_10", "local_10", "long", -10}, {"local_12", "local_12", "strings", -12},
		{"local_13", "local_13", "byte", -13}};
	QByteArray out;
	QString why;
	const struct { const char *text; const char *line; } good[] = {
		{"", ""}, {"count == 3", "local -2 2 == 3"}, {"local_2=3", "local -2 2 == 3"}, {" count<=-0x10 ", "local -2 2 <= -16"},
		{"local_10 > 70000", "local -10 4 > 70000"}, {"local_13 != 1", "local -13 1 != 1"}, {"count", "local -2 2 != 0"},
		{"local_6 == \"a \\\"b\\\" = c\"", "string -6 0 == a \"b\" = c"}, {"local_6", "string -6 0 != "},
		{"flag[12] == 0", "flag 12 1 == 0"}, {"flag[ 12 : 3 ] >= 2", "flag 12 3 >= 2"}, {"item.quality < 5", "item 0 6 < 5"}, {"item[300].frame != 1", "item 300 4 != 1"},
	};
	for (const auto &g : good)
	{
		QVERIFY2(DebugPoint::condition(g.text, &r, &out, &why), qPrintable(QString(g.text) + ": " + why));
		QCOMPARE(out, QByteArray(g.line));
	}
	for (const char *bad : {"nothing == 3", "count == x", "count ==", "== 3", "local_6 == 3", "local_12 == 3", "flag[8191:2]", "flag[1:17]", "item.colour", "item[0].x", "item[9216].x",
		"local_6 == \"\u4e2d\"", "count == 99999999999", "count == 1 == 2"})
	{
		why.clear();
		QVERIFY2(!DebugPoint::condition(QString::fromUtf8(bad), &r, &out, &why), bad);
		QVERIFY2(!why.isEmpty(), bad);
	}
	QVERIFY(!DebugPoint::condition("count == 3", nullptr, &out, &why));
	QList<QByteArray> lines;
	QStringList names;
	QVERIFY(DebugPoint::list("count, flag[3],item.x", &r, &lines, &names, &why));
	QCOMPARE(lines, (QList<QByteArray>{"local -2 2", "flag 3 1", "item 0 0"}));
	QVERIFY(!DebugPoint::list("count,", &r, &lines, &names, &why));
	QVERIFY(!DebugPoint::list("count,count,count,count,count,count,count,count,count", &r, &lines, &names, &why));
}

// Conditions, watches, values written down and changed, and the lines run before: what the editor asks, with a stand-in for the game.
void Tests::usecodePoints()
{
	MainWindow window;
	window.resize(1200, 800);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	UsecodeView *view = window.usecodeView();
	const World *w = window.world();
	const int devon = NpcClassBase + 2;
	const UcPlaces d(w->usecode(), devon, w->ucNotes(), &FlagsView::flagName);
	const UcPlaces::Routine *use = d.routineAt(w->usecode().eventOffset(devon, Ucode::EventUse));
	QVERIFY(use);
	UcPlaces::Variable number;
	for (const UcPlaces::Variable &v : use->variables)
		if (v.type == "int" && v.offset < 0 && number.name.isEmpty())
			number = v;
	QVERIFY(!number.name.isEmpty());
	window.tabs()->setCurrentWidget(view);
	view->showClass(devon);
	view->setSourceMode(true);
	const int inside = d.range(use->start).second;
	QVERIFY(view->toggleBreak(d.lineOf(inside)));

	LiveLink *live = window.live();
	QVERIFY(live->listen());
	auto frame = [](char kind, const QByteArray &data) {
		QByteArray f(4, 0);
		qToLittleEndian(quint32(data.size()), f.data());
		return f + kind + data;
	};
	QTcpSocket game;
	QByteArray heard;
	auto hears = [&](const QByteArray &line) {
		return QTest::qWaitFor([&] {
			heard += game.readAll();
			return heard.contains(line);
		}, 3000);
	};
	game.connectToHost(QHostAddress::LocalHost, quint16(live->port()));
	QVERIFY(game.waitForConnected());
	game.write(frame('T', live->token().toUtf8()));
	const QByteArray id = QByteArray::number(view->breaks()[0].id), place = "local " + QByteArray::number(number.offset) + " 2";
	QVERIFY(hears("point " + id + " at " + QByteArray::number(devon) + ' ' + QByteArray::number(view->breaks()[0].offset) + "\narm " + id + '\n'));

	// A condition, a count, and what it writes down.
	heard.clear();
	BreakDialog::Answer set;
	set.when = number.name + " == 3";
	set.count = 2;
	set.quiet = true;
	set.log = number.name + ", item.frame";
	QCOMPARE(view->changeBreak(0, set), QString());
	QVERIFY(hears("unpoint " + id + "\npoint " + id + " at"));
	QVERIFY(hears("when " + id + ' ' + place + " == 3\ncount " + id + " 2\nlog " + id + ' ' + place + "\nlog " + id + " item 0 4\nquiet " + id + "\narm " + id + '\n'));
	set.when = "nonsense == 3";
	QVERIFY(!view->changeBreak(0, set).isEmpty());
	QCOMPARE(view->breaks()[0].set.when, number.name + " == 3");
	QTreeWidget *list = view->breakList();
	QVERIFY(list->topLevelItem(0)->text(2).contains("== 3") && list->topLevelItem(0)->text(3).contains("item.frame"));
	game.write(frame('L', id + " 9 2 " + QByteArray::number(devon) + ' ' + QByteArray::number(inside) + QByteArray("\0003\0007", 4)));
	QTRY_COMPARE(view->logList()->topLevelItemCount(), 1);
	QCOMPARE(view->logList()->topLevelItem(0)->text(0), number.name + " = 3, item.frame = 7");
	heard.clear();
	list->topLevelItem(0)->setCheckState(0, Qt::Unchecked);
	QVERIFY(hears("unpoint " + id + '\n'));
	QTRY_VERIFY(!view->breaks()[0].on);
	QTest::qWait(10);
	list->topLevelItem(0)->setCheckState(0, Qt::Checked);
	QVERIFY(hears("\narm " + id + '\n'));

	// Other things to stop at, from the dialog.
	auto last = [&] { return QByteArray::number(view->breaks().last().id); };
	QVERIFY(!view->addBreak(BreakDialog::Watch, {}).isEmpty());
	{
		BreakDialog dialog(BreakDialog::Function, "x", {}, [&](const BreakDialog::Answer &a) { return view->addBreak(BreakDialog::Function, a); });
		auto *box = dialog.findChild<QComboBox *>();
		box->setCurrentText("Item::setFrame(unsigned short)");
		dialog.accept();
		QCOMPARE(dialog.result(), int(QDialog::Accepted));
		QVERIFY(hears("point " + last() + " call 16\n"));
		box->setCurrentText("no such");
		dialog.accept();
		QVERIFY(!dialog.wrong().isEmpty());
	}
	BreakDialog::Answer other;
	other.number = 2;
	emit view->scripts()->itemAsked(2);
	QVERIFY(hears("point " + last() + " item 2\n"));
	QCOMPARE(view->addBreak(BreakDialog::Event, other), QString());
	QVERIFY(hears("point " + last() + " event 2\n"));
	other.watch = "flag[12:3]";
	QCOMPARE(view->addBreak(BreakDialog::Watch, other), QString());
	QVERIFY(hears("point " + last() + " watch 0 flag 12 3\n"));
	const QByteArray flagWatch = last();
	other.watch = "item.frame";		// of which?
	QVERIFY(!view->addBreak(BreakDialog::Watch, other).isEmpty());

	// Stopped by the watch: the values, who changed it, what ran before.
	QByteArray stack(200, 0), heap(20000, 0), flags(1024, 0), ran;
	qToLittleEndian(quint16(-7), stack.data() + 150 + number.offset);
	auto run = [&](int offset) {
		for (int v : {devon, offset, 9, 150})
		{
			char two[2];
			qToLittleEndian(quint16(v), two);
			ran.append(two, 2);
		}
	};
	run(use->start);
	run(inside);
	run(inside);
	const QByteArray in = QByteArray::number(devon) + ' ' + QByteArray::number(inside);
	auto stopped = [&](const QByteArray &head) {
		return frame('D', "stopped " + head + "stack 1000 140\nat " + in + " 150\nitem 1 2 3 1026 4 5 6 7 8\n\n" + stack + heap + flags);
	};
	game.write(frame('R', ran) + stopped("watch 9 2\npoint " + flagWatch + "\nold 1\nnew 4\nby " + in + " 9\n"));
	QTRY_VERIFY(live->stopped());
	const QString said = view->scripts()->said();
	QVERIFY2(said.contains("flag[12:3]") && said.contains("1") && said.contains("4") && said.contains(d.text(d.lineOf(inside)).trimmed()), qPrintable(said));
	auto *refs = qobject_cast<QTabWidget *>(view->historyList()->parentWidget()->parentWidget());
	QVERIFY(refs);
	refs->setCurrentWidget(view->historyList());
	QCOMPARE(view->historyList()->topLevelItemCount(), 2);		// one line's instructions are one row
	refs->setCurrentWidget(view->scripts());

	// Another value: a variable, the item's quality; not its place.
	QTreeWidget *variables = view->scripts()->variables();
	auto row = [&](const QString &name) -> QTreeWidgetItem * {
		for (int k = 0; k < variables->topLevelItemCount(); k++)
			if (variables->topLevelItem(k)->text(0) == name)
				return variables->topLevelItem(k);
		return nullptr;
	};
	QVERIFY(row(number.name) && row("item.quality") && row("item.x"));
	QCOMPARE(row(number.name)->text(1), QStringLiteral("-7"));
	QCOMPARE(row("item.quality")->text(1), QStringLiteral("6"));
	QVERIFY(!(row("item.x")->flags() & Qt::ItemIsEditable));
	row(number.name)->setText(1, "12");
	QVERIFY(hears("set 150 " + place + " 12\n"));
	qToLittleEndian(quint16(12), stack.data() + 150 + number.offset);
	game.write(stopped("set 9 2\n"));
	QTRY_COMPARE(row(number.name)->text(1), QStringLiteral("12"));
	QCOMPARE(view->scripts()->said(), said);		// why it stopped stands
	row("item.quality")->setText(1, "99999");
	QVERIFY(hears("set 150 item 0 6 99999\n"));
	game.write(frame('A', "refused set 150 item 0 6 99999: the number does not fit"));
	QTRY_COMPARE(view->scripts()->said(), QStringLiteral("the number does not fit"));
	QCOMPARE(row("item.quality")->text(1), QStringLiteral("6"));
	heard.clear();
	row(number.name)->setText(1, "twelve");		// not sent
	QTRY_COMPARE(row(number.name)->text(1), QStringLiteral("12"));
	QTest::qWait(30);
	heard += game.readAll();
	QVERIFY(!heard.contains("set "));

	// A variable watched to the end of its call; an item's field, of that item from now on.
	const int before = int(view->breaks().size());
	for (const StoppedScript::Value &v : live->stopped()->values(0, use->variables))
		if (v.name == number.name)
			emit view->scripts()->watchAsked(v);
	QCOMPARE(view->breaks().size(), before + 1);
	QVERIFY(hears("point " + last() + " watch 150 " + place + '\n'));
	const QByteArray local = last();
	emit view->scripts()->watchAsked(live->stopped()->itemFields()[6]);
	QVERIFY(hears("point " + last() + " watch 0 item 2 6\n"));
	game.write(frame('D', "running\n"));
	QTRY_VERIFY(!live->stopped());
	QVERIFY(!view->changeBreak(before, set).isEmpty());		// only while it is stopped
	game.write(frame('E', "ended " + local));
	QTRY_COMPARE(view->breaks().size(), before + 1);
	QVERIFY(view->breaks().last().variable.kind == DebugPlace::None);

	// The game ends: the rest is there for the next one.
	game.disconnectFromHost();
	QTRY_VERIFY(!live->connected());
	QCOMPARE(view->breaks().size(), before + 1);
	view->clearBreaks();
	QCOMPARE(list->topLevelItemCount(), 0);
}

void Tests::usecodeStopped()
{
	MainWindow window;
	window.resize(1200, 800);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	UsecodeView *view = window.usecodeView();
	const World *w = window.world();
	const int key = DoorInfo::KeyShape, devon = NpcClassBase + 2;
	const UcPlaces p(w->usecode(), key, w->ucNotes(), &FlagsView::flagName);
	const UcPlaces::Routine r = p.routines().first();
	const int first = p.lineOf(p.range(r.start).second);

	// Before any game: a breakpoint from the margin, from the keyboard, and at a line with no code of its own.
	window.tabs()->setCurrentWidget(view);
	view->showClass(key);
	view->setSourceMode(true);
	CodeText *text = view->source()->text();
	emit text->marginClicked(first);
	QCOMPARE(view->breaks().size(), 1);
	QCOMPARE(p.lineOf(view->breaks()[0].offset), first);
	QCOMPARE(text->marks().value(first), int(CodeText::Break));
	QCOMPARE(view->breakList()->topLevelItemCount(), 1);
	view->source()->goToLine(r.first);
	view->breakAction()->trigger();
	QCOMPARE(view->breaks().size(), 2);
	QCOMPARE(view->breaks()[1].offset, r.start);
	view->breakAction()->trigger();
	QCOMPARE(view->breaks().size(), 1);
	QVERIFY(!view->toggleBreak(1));		// over the first routine
	QCOMPARE(view->breaks().size(), 1);

	LiveLink *live = window.live();
	QVERIFY(live->listen());
	auto frame = [](char kind, const QByteArray &data) {
		QByteArray f(4, 0);
		qToLittleEndian(quint32(data.size()), f.data());
		return f + kind + data;
	};
	QTcpSocket game;
	QByteArray heard;
	auto hears = [&](const QByteArray &line) {
		return QTest::qWaitFor([&] {
			heard += game.readAll();
			return heard.contains(line);
		}, 3000);
	};
	game.connectToHost(QHostAddress::LocalHost, quint16(live->port()));
	QVERIFY(game.waitForConnected());
	game.write(frame('T', live->token().toUtf8()));
	const QByteArray at = QByteArray::number(key) + ' ' + QByteArray::number(view->breaks()[0].offset);
	QVERIFY(hears("point " + QByteArray::number(view->breaks()[0].id) + " at " + at + "\n"));

	// Stopped: the line, the calls, and each kind of variable, from a stack and a heap made here.
	const UcPlaces d(w->usecode(), devon, w->ucNotes(), &FlagsView::flagName);
	const UcPlaces::Routine *use = d.routineAt(w->usecode().eventOffset(devon, Ucode::EventUse));
	QVERIFY(use && use->variables.size() > 5);
	QByteArray stack(200, 0), heap(20000, 0);
	const quint32 base = 0x00b70010;
	const int bp = 150;
	auto word = [](QByteArray &to, int where, int v) { qToLittleEndian(quint16(v), to.data() + where); };
	heap.replace(100, 6, QByteArray("a \"b\"\0", 6));
	heap.replace(120, 3, QByteArray("no\0", 3));
	word(heap, 200, 210);		// a list: its first link is to the second
	word(heap, 202, 100);
	word(heap, 212, 120);
	word(heap, 300, 0);
	word(heap, 302, 0xfffb);
	word(stack, 198, 2);
	qToLittleEndian(quint32(base + 198), stack.data() + bp + 6);
	QHash<QString, QString> expected{{QStringLiteral("arg_6"), QString()}};
	QSet<int> used;
	for (const UcPlaces::Variable &v : use->variables)
	{
		if (v.offset > 0 || bp + v.offset < 0 || expected.values().contains(v.type))
			continue;
		if (v.type == "int")
		{
			word(stack, bp + v.offset, 0xfff9);
			expected[v.place] = "-7";
		}
		else if (v.type == "string")
		{
			word(stack, bp + v.offset, 100);
			expected[v.place] = "\"a \\\"b\\\"\"";
		}
		else if (v.type == "strings")
		{
			word(stack, bp + v.offset, 200);
			expected[v.place] = "[\"a \\\"b\\\"\", \"no\"]";
		}
	}
	QVERIFY(expected.size() >= 4);
	const int inside = d.range(use->start).second;
	auto stopped = [&](const QByteArray &why, const QByteArray &calls) {
		return frame('D', "stopped " + why + " 9 2\nstack " + QByteArray::number(base) + " 140\n" + calls + "\n" + stack + heap);
	};
	const QByteArray in = QByteArray::number(devon) + ' ' + QByteArray::number(inside) + ' ' + QByteArray::number(bp);
	game.write(frame('U', at + " 2 9\n"));
	window.tabs()->setCurrentIndex(0);
	game.write(stopped("break", "at " + at + " 120\nat " + in + '\n'));
	QTRY_VERIFY(live->stopped());
	QCOMPARE(window.tabs()->currentWidget(), view);
	QCOMPARE(view->currentClass(), key);
	QCOMPARE(text->marks().value(first), int(CodeText::Break | CodeText::Stopped));
	QTreeWidget *calls = view->scripts()->calls(), *variables = view->scripts()->variables();
	QVERIFY(calls->isVisible() && variables->isVisible());
	QCOMPARE(text->marks().size(), 1);		// not as one that waits, too
	QVERIFY(view->scripts()->list()->topLevelItem(0)->text(1).contains(p.text(first).trimmed()));
	QCOMPARE(calls->topLevelItemCount(), 2);
	QVERIFY(calls->topLevelItem(0)->text(1).contains(p.text(first).trimmed()));
	calls->setCurrentItem(calls->topLevelItem(1));
	QCOMPARE(view->currentClass(), devon);
	QCOMPARE(text->marks().value(d.lineOf(inside - 1)), int(CodeText::Called));
	QHash<QString, QString> shown;
	for (int k = 0; k < variables->topLevelItemCount(); k++)
		shown[variables->topLevelItem(k)->text(0)] = variables->topLevelItem(k)->text(1);
	QVERIFY(shown.size() > use->variables.size());		// and flags
	QVERIFY2(shown.value("arg_6").endsWith(" 2"), qPrintable(shown.value("arg_6")));
	for (auto e = expected.cbegin(); e != expected.cend(); ++e)
		if (!e->isEmpty())
			QCOMPARE(shown.value(e.key()), e.value());

	// Steps: of the line the innermost call is at, whichever is looked at.
	const auto line = p.range(p.offsetOf(first));
	const QByteArray range = ' ' + QByteArray::number(line.first) + ' ' + QByteArray::number(line.second) + '\n';
	view->scripts()->stepAction(ScriptsView::Over)->trigger();
	QVERIFY(hears("step over" + range));
	const int next = p.range(line.second).first;
	game.write(frame('D', "running\n"));
	QTRY_VERIFY(!live->stopped());
	heard.clear();
	view->scripts()->stepAction(ScriptsView::Over)->trigger();		// too soon: not sent
	QTest::qWait(30);
	QVERIFY(calls->isVisible());		// nothing blinks
	game.write(stopped("step", "at " + QByteArray::number(key) + ' ' + QByteArray::number(next) + " 120\n"));
	QTRY_VERIFY(live->stopped());
	QCOMPARE(view->currentClass(), key);
	QCOMPARE(text->marks().value(p.lineOf(next)) & CodeText::Stopped, int(CodeText::Stopped));
	view->scripts()->stepAction(ScriptsView::Into)->trigger();
	QVERIFY(hears("step into " + QByteArray::number(next) + ' '));
	QVERIFY(!heard.contains("over"));
	game.write(frame('D', "running\n") + stopped("step", "at " + at + " 120\n"));
	QTest::qWait(200);
	QVERIFY(live->stopped() && calls->isVisible());
	view->scripts()->stepAction(ScriptsView::Out)->trigger();
	QVERIFY(hears("step out 0 0\n"));
	game.write(frame('D', "running\n"));		// it waits for something
	QTRY_VERIFY(!calls->isVisible());
	QVERIFY(!view->scripts()->said().isEmpty() && !view->scripts()->stepAction(ScriptsView::Out)->isEnabled());
	game.write(stopped("break", "at " + at + " 120\n"));
	QTRY_VERIFY(live->stopped());

	// Going on.
	QAction *pause = view->scripts()->pauseAction();
	pause->trigger();
	QVERIFY(hears("continue\n"));
	game.write(frame('D', "running\n"));
	QTRY_VERIFY(!live->stopped());
	QVERIFY(!calls->isVisible());
	QVERIFY(!text->marks().values().contains(int(CodeText::Called)));
	pause->trigger();
	QVERIFY(hears("pause\n"));
	game.write(frame('A', "refused pause: a session being recorded or replayed is not stopped"));
	QTRY_VERIFY(view->scripts()->said().contains("recorded"));

	// The class changed while the game runs: its breakpoint goes to the line's new place, and out of the game, which has the old code.
	view->showClass(key);
	const auto type = [&](const QString &from, const QString &to) {
		QTextCursor c = text->document()->find(from);
		QVERIFY(!c.isNull());
		c.insertText(to);
	};
	const int before = view->breaks()[0].offset;
	type("key blank ", "key of a longer name ");
	QVERIFY(!view->toggleBreak(first));		// not while typing
	QVERIFY(view->source()->apply());
	QCOMPARE(view->breaks().size(), 1);
	const UcPlaces now(w->usecode(), key, w->ucNotes(), &FlagsView::flagName);
	QCOMPARE(now.text(now.lineOf(view->breaks()[0].offset)), p.text(p.lineOf(before)));
	QVERIFY(hears("unpoint " + QByteArray::number(view->breaks()[0].id) + "\n"));
	QCOMPARE(text->marks().value(first), int(CodeText::BreakIdle));
	heard.clear();
	window.editor()->undo()->undo();
	QVERIFY(hears("point " + QByteArray::number(view->breaks()[0].id) + " at " + at + "\n"));
	QCOMPARE(text->marks().value(first), int(CodeText::Break));

	// A garbled frame is no stop; and the game's end is the end of one.
	game.write(frame('D', "stopped break 9 2\n\nshort"));
	QTest::qWait(50);
	QVERIFY(!live->stopped());
	game.write(stopped("pause", "at " + at + " 120\n"));
	QTRY_VERIFY(live->stopped());
	game.disconnectFromHost();
	QTRY_VERIFY(!live->connected());
	QVERIFY(!live->stopped() && !calls->isVisible());
	QCOMPARE(text->marks().value(first), int(CodeText::Break));
	view->clearBreaks();
	QVERIFY(view->breaks().isEmpty() && text->marks().isEmpty());
}

// A game that the player started: it finds the editor by the file, and is not the editor's to end.
void Tests::joinedGame()
{
	const QString home = temp_.filePath("joined-home"), offer = home + "/u8edit.link";
	auto told = [&] {
		QFile f(offer);
		return f.open(QIODevice::ReadOnly) ? QString::fromLatin1(f.readAll()) : QString();
	};
	auto frame = [](char kind, const QByteArray &data) {
		QByteArray f(4, 0);
		qToLittleEndian(quint32(data.size()), f.data());
		return f + kind + data;
	};
	{
		MainWindow window;
		QString error;
		QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
		LiveLink *live = window.live();
		live->offer(home);
		QCOMPARE(told(), QStringLiteral("%1 %2\n").arg(live->port()).arg(live->token()));
		QCOMPARE(QFile::permissions(offer) & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther), QFile::Permissions());

		QTcpSocket game;
		game.connectToHost(QHostAddress::LocalHost, quint16(live->port()));
		QVERIFY(game.waitForConnected());
		QSignalSpy joined(live, &LiveLink::joinedIn), mods(live, &LiveLink::modsAsked);
		game.write(frame('T', live->token().toUtf8()) + frame('H', "version 1\ngame u8\nmode play\ndata " + data_.toLocal8Bit() + "\nhome /h\njoined 1\n"));
		QTRY_COMPARE(joined.size(), 1);
		QVERIFY(live->joined());
		QCOMPARE(live->dataDir(), data_);
		live->quitGame();
		QTest::qWait(100);
		QVERIFY(!game.readAll().contains("quit"));

		// A game of the editor's own lets go of it, and says anew where it listens.
		const QString before = told();
		QVERIFY(live->listen());
		QVERIFY(!live->joined());
		QTRY_COMPARE(game.state(), QAbstractSocket::UnconnectedState);
		QVERIFY(told() != before && told().contains(live->token()));
		QCOMPARE(mods.size(), 0);

		// Of a game that the editor started nothing is joined.
		QTcpSocket own;
		own.connectToHost(QHostAddress::LocalHost, quint16(live->port()));
		QVERIFY(own.waitForConnected());
		own.write(frame('T', live->token().toUtf8()) + frame('H', "version 1\ngame u8\nmode play\ndata /d\nhome /h\n"));
		QTRY_COMPARE(live->dataDir(), QStringLiteral("/d"));
		QVERIFY(!live->joined());
		QCOMPARE(joined.size(), 1);
	}
	QVERIFY(!QFile::exists(offer));

	// One that another editor wrote stays.
	{
		LiveLink live;
		live.offer(home);
		QFile f(offer);
		QVERIFY(f.open(QIODevice::WriteOnly) && f.write("1 other\n") > 0);
	}
	QCOMPARE(told(), QStringLiteral("1 other\n"));
}

// The mods that come with the editor: all go on, and are then shown as on.
void Tests::modList()
{
	const QString folder = QFINDTESTDATA("../mods");
	QVERIFY(!folder.isEmpty());
	QVERIFY(!MainWindow::modsFolder().isEmpty());
	MainWindow window;
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	{
		ModList list(*window.world(), folder, &window);
		QCOMPARE(list.findChildren<QCheckBox *>().size(), QDir(folder).entryList({"*.u8mod"}).size());
		QVERIFY(list.chosen().isEmpty());
		auto *stones = list.findChild<QCheckBox *>("no-sinking-stones.u8mod");
		QVERIFY(stones && stones->isEnabled());
		stones->setChecked(true);
		QCOMPARE(list.chosen(), QStringList{QDir(folder).filePath("no-sinking-stones.u8mod")});
		QVERIFY(window.applyMod(list.chosen().first(), false));
	}
	ModList list(*window.world(), folder, &window);
	auto *stones = list.findChild<QCheckBox *>("no-sinking-stones.u8mod");
	QVERIFY(stones && stones->isChecked() && !stones->isEnabled());
	QVERIFY(list.chosen().isEmpty());
	for (QCheckBox *box : list.findChildren<QCheckBox *>())
		if (box->isEnabled())
			box->setChecked(true);
	QCOMPARE(list.chosen().size(), list.findChildren<QCheckBox *>().size() - 1);
	for (const QString &path : list.chosen())
		QVERIFY(window.applyMod(path, false));
	ModList after(*window.world(), folder, &window);
	for (QCheckBox *box : after.findChildren<QCheckBox *>())
		QVERIFY2(box->isChecked() && !box->isEnabled(), qPrintable(box->text()));
}

void Tests::liveItems()
{
	MainWindow window;
	window.resize(1400, 900);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	const World *w = window.world();
	const int map = w->openMap();
	QVERIFY(map > 0 && window.openMap(map));
	SaveFile save;
	QVERIFY(save.load(w->saveSource(), &error));
	Flex flex;
	const QByteArray cache = save.file("ITEMCACH.DAT");
	QVERIFY(flex.setData(cache, "ITEMCACH.DAT", nullptr));
	ItemCacheFile game;
	QVERIFY(game.setMemory((flex.record(0).left(ItemCacheFile::Slots * 16) + flex.record(1)).left(ItemCacheFile::memorySize())));

	LiveLink *live = window.live();
	live->wantState(true);
	QVERIFY(live->listen());
	QTcpSocket socket;
	socket.connectToHost(QHostAddress::LocalHost, quint16(live->port()));
	QVERIFY(socket.waitForConnected());
	auto frame = [&](char kind, const QByteArray &data) {
		QByteArray f(4, 0);
		qToLittleEndian(quint32(data.size()), f.data());
		socket.write(f + kind + data);
	};
	QByteArray heard;
	auto hears = [&](const QByteArray &line) {
		heard.clear();
		return QTest::qWaitFor([&] { heard += socket.readAll(); return heard.contains(line) && heard.endsWith('\n'); }, 3000);
	};
	QByteArray people(14, 0);
	const uint16_t avatar[7] = {1, 14303, 4823, 8, 1, 261, 1};
	for (int k = 0; k < 7; k++)
		qToLittleEndian(avatar[k], people.data() + k * 2);
	auto state = [&] {
		frame('N', people);
		frame('W', QByteArray::number(map) + " 14303 4823 8 14295 4815 28 155 1 0");
		frame('S', game.bytes() + QByteArray(1024, 0));
	};
	frame('T', live->token().toUtf8());
	frame('H', "version 1\ngame u8\nmode play\ndata /d\nhome /h\n");
	QVERIFY(hears("state 1\n"));
	state();
	QTRY_VERIFY(live->items().valid());
	QCOMPARE(int(live->items().slot(1).frame), 261);
	QCOMPARE(live->people().size(), 1);

	// Every item of the saved game is found, and nothing is thought gone.
	const LiveMatch &match = live->match(*w, map);
	for (int i : match.missing())
		QVERIFY2(w->map(map).items[i].source == MapItem::Fixed, qPrintable(w->describe(w->map(map).items[i])));
	QVERIFY2(match.missing().size() < 5, qPrintable(QString::number(match.missing().size())));

	// Two pieces of ground of one shape change slots, as when their glob is put down again: nothing changed.
	{
		LiveMatch again;
		again.update(*w, map, game);
		const int missing = int(again.missing().size()), changed = int(again.changed().size());
		ItemCacheFile other = game;
		int one = 0, two = 0;
		QHash<QString, int> seen;	// by shape, frame and region
		for (size_t i = 0; i < w->map(map).items.size() && !two; i++)
		{
			const int slot = again.slot(int(i));
			if (w->map(map).items[i].source != MapItem::Glob || !slot)
				continue;
			const MapItem it = game.slot(slot);
			const QString key = QStringLiteral("%1 %2 %3 %4").arg(it.shape).arg(it.frame).arg(it.x >> 9).arg(it.y >> 9);
			if (seen.contains(key))
			{
				one = seen.value(key);
				two = slot;
			}
			seen.insert(key, slot);
		}
		QVERIFY(one && two);
		const MapItem a = game.slot(one), b = game.slot(two);
		other.setSlot(one, b, false);
		other.setSlot(two, a, false);
		again.update(*w, map, other);
		QCOMPARE(int(again.missing().size()), missing);
		QCOMPARE(int(again.changed().size()), changed);
	}

	// Karl's barrel: something is taken out of it in the game, and the editor shows it gone.
	int barrel = -1;
	for (size_t i = 0; i < w->map(map).items.size(); i++)
		if (const MapItem &it = w->map(map).items[i]; it.onMap() && it.source == MapItem::NonFixed && it.contents.size() >= 2)
			barrel = int(i);
	QVERIFY(barrel >= 0);
	const int slot = match.slot(barrel);
	QVERIFY(slot > 0);
	window.showDetails(map, barrel);
	auto *box = window.findChild<QGroupBox *>("inGame");
	QVERIFY(box && box->isVisible());
	auto *list = box->findChild<QTreeWidget *>();
	auto *says = box->findChild<QLabel *>();
	const int held = int(game.contents(slot, w->shapes()).size());
	QCOMPARE(list->topLevelItemCount(), held);
	QCOMPARE(says->text(), QStringLiteral("Where it is here."));
	const int taken = game.contents(slot, w->shapes()).front();
	int takenItem = -1;
	for (int c : w->map(map).items[barrel].contents)
		if (match.slot(c) == taken)
			takenItem = c;
	QVERIFY(takenItem >= 0);
	game.detach(taken);
	game.attachTo(taken, 1);
	state();
	QTRY_COMPARE_WITH_TIMEOUT(list->topLevelItemCount(), held - 1, 1000);
	QVERIFY(!w->dirty());
	window.showDetails(map, takenItem);
	QCOMPARE(says->text(), QStringLiteral("The Avatar has it."));
	window.showDetails(map, barrel);

	// The switch: the map is the game itself.
	QToolButton *edited = nullptr, *running = nullptr;
	for (QToolButton *b : window.findChildren<QToolButton *>())
		if (b->text() == "Edited Save")
			edited = b;
		else if (b->text() == "Running Game")
			running = b;
	QVERIFY(edited && running && edited->isVisible() && edited->isChecked());
	window.mapView()->select(barrel);
	running->click();
	QVERIFY(window.showsRunning() && running->isChecked());
	QCOMPARE(window.mapView()->selected(), slot);
	QCOMPARE(window.itemPanel()->item(), slot);
	QVERIFY(!box->isVisible());
	QCOMPARE(int(window.shown()->map(map).items[slot].contents.size()), held - 1);
	// The item list has the running game's too, and choosing there stays with it.
	emit window.findChild<ItemList *>()->itemChosen(slot);
	QVERIFY(window.showsRunning());
	QCOMPARE(window.itemPanel()->item(), slot);

	// A move the game refuses is not on the stack; one it does is, and can be taken back.
	QUndoStack *undo = window.liveEdits()->undo();
	const MapItem there = game.slot(slot);
	auto number = [&] { return heard.mid(heard.lastIndexOf("item ") + 5).split(' ').first(); };
	auto line = [](const char *verb, std::initializer_list<int> values) {
		QByteArray out = QByteArray(" ") + verb;
		for (int v : values)
			out += ' ' + QByteArray::number(v);
		return out + '\n';
	};
	emit window.mapView()->moveRequested(32, 0, 0);
	QVERIFY2(hears(line("move", {slot, there.shape, there.x + 32, there.y, there.z})), heard.constData());
	frame('A', "item " + number() + " refused the game is paused");
	QTest::qWait(50);
	QCOMPARE(undo->count(), 0);
	emit window.mapView()->moveRequested(32, 0, 0);
	QVERIFY(hears(line("move", {slot, there.shape, there.x + 32, there.y, there.z})));
	frame('A', "item " + number() + " done " + QByteArray::number(slot));
	QTRY_COMPARE(undo->count(), 1);
	QAction *undoAction = nullptr;
	for (QAction *a : window.findChildren<QAction *>())
		if (a->shortcut() == QKeySequence(QKeySequence::Undo))
			undoAction = a;
	QVERIFY(undoAction && undoAction->isEnabled());
	undoAction->trigger();
	QVERIFY(hears(line("move", {slot, there.shape, there.x, there.y, there.z})));
	frame('A', "item " + number() + " done " + QByteArray::number(slot));
	QCOMPARE(undo->index(), 0);

	// Taken away with what is in it, and made again whole, in other slots.
	QTest::keyClick(window.mapView(), Qt::Key_Delete);
	QVERIFY(hears(line("remove", {slot, there.shape})));
	frame('A', "item " + number() + " done " + QByteArray::number(slot));
	QTRY_COMPARE(undo->index(), 1);
	undoAction->trigger();
	const MapItem barrelNow = window.shown()->map(map).items[slot];
	QVERIFY2(hears(" make " + QByteArray::number(there.shape) + ' '), heard.constData());
	QVERIFY(heard.endsWith(line("", {there.x, there.y, there.z}).mid(1)));
	frame('A', "item " + number() + " done 9000");
	for (size_t c = barrelNow.contents.size(); c-- > 0;)
	{
		const MapItem &in = window.shown()->map(map).items[barrelNow.contents[c]];
		QVERIFY2(hears(" makein " + QByteArray::number(in.shape) + ' ' + QByteArray::number(in.frame) + ' '), heard.constData());
		QVERIFY(heard.endsWith(line("", {9000, there.shape}).mid(1)));
		frame('A', "item " + number() + " done " + QByteArray::number(9001 + int(c)));
	}
	QVERIFY(!w->dirty());
	QCOMPARE(window.editor()->undo()->count(), 0);

	// A cutscene, of the game's own: its step is marked, and what is said is over who says it.
	const auto scenes = Scenes::played(w->usecode(), 1155);
	QVERIFY(!scenes.isEmpty());
	Scene opening;
	QVERIFY(Scenes::open(w->usecode(), 1155, scenes.first().start, &opening, &error));
	QVector<int> starts;
	int end = 0;
	QVERIFY(Scenes::places(w->usecode(), opening, &starts, &end));
	const int third = starts[2] + 1;
	frame('U', "1026 100 2\n1155 " + QByteArray::number(third) + " 4038\n");
	frame('K', QByteArray("1 Hello there.\0", 15));
	QTRY_VERIFY(!window.scenesView()->runningText().isEmpty());
	const int step = Scenes::stepAt(starts, third);
	QVERIFY2(window.scenesView()->runningText().contains(QStringLiteral("step %1 of %2").arg(step + 1).arg(opening.steps.size())),
		qPrintable(window.scenesView()->runningText()));
	state();
	QTRY_COMPARE(window.mapView()->live().said.size(), 1);
	QCOMPARE(window.mapView()->live().said[0].text, QStringLiteral("Hello there."));
	QVERIFY(!window.mapView()->live().caption.isEmpty());
	window.scenesView()->showPlayed(1155, scenes.first().start);
	QCOMPARE(window.scenesView()->runningStep(), step);
	frame('U', "");
	frame('K', "");
	QTRY_VERIFY(window.scenesView()->runningText().isEmpty());
	QCOMPARE(window.scenesView()->runningStep(), -1);

	// Back to the edited save, where the undo is that one's again; and by itself when the game ends.
	edited->click();
	QVERIFY(!window.showsRunning() && !undoAction->isEnabled());
	QCOMPARE(window.mapView()->selected(), barrel);
	QTest::qWait(1600);
	running->click();
	QVERIFY(!window.showsRunning() && edited->isChecked());		// silent as in a menu
	state();
	QTRY_VERIFY(live->playing());
	running->click();
	QVERIFY(window.showsRunning());
	live->wantState(false);
	QVERIFY(!window.showsRunning());
	live->wantState(true);
	state();
	QTRY_VERIFY(live->items().valid() && live->playing());
	running->click();
	QVERIFY(window.showsRunning());
	socket.disconnectFromHost();
	QTRY_VERIFY(!window.showsRunning());
	QVERIFY(!edited->isVisible());
	QCOMPARE(window.shown(), w);
	QVERIFY(!w->dirty());
}

void Tests::liveGame()
{
	const QString port = qEnvironmentVariable("U8_PORT"), replay = qEnvironmentVariable("U8_REPLAY");
	if (port.isEmpty() || replay.isEmpty())
		QSKIP("Set U8_PORT to u8port and U8_REPLAY to a recording.");
	MainWindow window;
	window.resize(1200, 800);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(qEnvironmentVariable("U8_DATA"), QString(), &error), qPrintable(error));
	LiveLink *live = window.live();
	QSignalSpy started(live, &LiveLink::started), ended(live, &LiveLink::ended), arrived(live, &LiveLink::arrived);
	QTemporaryDir home;
	QVERIFY(live->listen());
	QVERIFY2(MainWindow::startPort(port, {"--data", QDir(qEnvironmentVariable("U8_DATA")).absolutePath(), "--home",
		home.path(), "--hidden", "--no-audio", "--replay", replay, "--link", QString::number(live->port())},
		home.filePath("log"), &error, live->token()), qPrintable(error));
	QTRY_COMPARE_WITH_TIMEOUT(started.size(), 1, 5000);
	QTRY_VERIFY_WITH_TIMEOUT(live->playing() && live->items().valid() && live->where().free, 60000);
	live->goTo(4, 100, 100, 0);
	QTest::qWait(1500);
	QCOMPARE(live->mode(), QStringLiteral("replay"));
	QVERIFY(live->going() && arrived.isEmpty());
	QCOMPARE(window.mapView()->mapNumber(), live->where().map);
	// Right after a change of map, what is on the new one has not been sent yet.
	QTRY_VERIFY_WITH_TIMEOUT(!window.mapView()->live().items.isEmpty(), 10000);
	QVERIFY(window.mapView()->live().items.size() < 1000);
	if (qEnvironmentVariableIsSet("U8_MAP_SHOT"))
		window.grab().save(qEnvironmentVariable("U8_MAP_SHOT") + "-live.png");
	qInfo("%d items not as the map has them", int(window.mapView()->live().items.size()));
	QTRY_COMPARE_WITH_TIMEOUT(ended.size(), 1, 60000);
	QVERIFY(!window.world()->dirty());
}

// No two actions have one key (then it does nothing), and what can be undone does not push the toolbar's
// last buttons out of the window.
void Tests::keysAndToolbar()
{
	MainWindow window;
	window.resize(1580, 800);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	QHash<QKeySequence, QString> keys;
	for (const QAction *a : window.findChildren<QAction *>())
		for (const QKeySequence &k : a->shortcuts())
		{
			QVERIFY2(!keys.contains(k), qPrintable(QStringLiteral("%1: %2 and %3").arg(k.toString(), a->text(), keys[k])));
			keys.insert(k, a->text());
		}
	const QToolBar *bar = window.findChild<QToolBar *>("layers");
	QVERIFY(bar);
	const int before = bar->sizeHint().width();
	GameNames names = *window.world()->gameNames();
	names.maps[5] = "x";
	window.editor()->editNames(names, QString(200, QChar('W')));
	QCoreApplication::processEvents();
	QCOMPARE(bar->sizeHint().width(), before);
	window.editor()->undo()->undo();
}

// A tone as a WAV: 16 bits, two channels.
static QByteArray tone(double seconds, int rate, double pitch)
{
	QByteArray data, out;
	QDataStream d(&data, QIODevice::WriteOnly);
	d.setByteOrder(QDataStream::LittleEndian);
	for (int i = 0; i < int(seconds * rate); i++)
		d << qint16(12000 * std::sin(2 * M_PI * pitch * i / rate)) << qint16(12000 * std::sin(2 * M_PI * pitch * i / rate));
	QDataStream o(&out, QIODevice::WriteOnly);
	o.setByteOrder(QDataStream::LittleEndian);
	o.writeRawData("RIFF", 4);
	o << quint32(36 + data.size());
	o.writeRawData("WAVEfmt ", 8);
	o << quint32(16) << quint16(1) << quint16(2) << quint32(rate) << quint32(rate * 4) << quint16(4) << quint16(16);
	o.writeRawData("data", 4);
	o << quint32(data.size());
	return out + data;
}

void Tests::voiceSounds()
{
	// Every recording of the game read, packed again, and read again: the same samples.
	World w;
	QString error;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	if (w.voiceFiles().isEmpty())
		QSKIP("The game has no recordings.");
	int count = 0;
	for (const QString &name : w.voiceFiles())
	{
		QVector<Voices::Phrase> all, again;
		QVERIFY2(Voices::read(w.voiceFile(name), &all, &error), qPrintable(error));
		QVERIFY(Voices::read(Voices::build(all), &again, &error));
		QVERIFY(again == all);
		for (const Voices::Phrase &p : all)
		{
			QByteArray samples, back;
			int rate = 0;
			QVERIFY2(Voices::decode(p.sound, &samples, &rate, &error), p.text.constData());
			QVERIFY(rate == Voices::Rate || rate == 11025);
			QVERIFY(Voices::decode(Voices::encode(samples), &back, &rate, &error));
			QVERIFY(back == samples);
			count++;
		}
	}
	qInfo("%d recordings", count);

	// Noise, the worst there is, about the lengths where the way it is kept changes.
	for (int size : {1, 1023, int(Voices::FirstChunk), int(Voices::FirstChunk) + 1, 3 * int(Voices::NextChunk), int(Voices::MaxSamples), int(Voices::MaxSamples) + 9})
	{
		QByteArray noise(size, '\0'), back;
		QRandomGenerator random(7);
		for (char &c : noise)
			c = char(random.bounded(256));
		const QByteArray record = Voices::encode(noise);
		QVERIFY2(Voices::decode(record, &back, nullptr, &error), qPrintable(error));
		QVERIFY(back.size() >= std::min(size, int(Voices::MaxSamples)) - 1024 && back.size() <= size + 1024);
		if (back.size() > Voices::FirstChunk)
		{
			// The pieces have room, begin where the game asks for them, and the last has something in it.
			QVERIFY(back.size() % Voices::NextChunk);
			auto place = [&](int i) { return int(read32(record.constData() + 32 + i * 8)) - 32; };
			auto offset = [&](int i) { return int(read32(record.constData() + 36 + i * 8)); };
			int i = 0;
			for (int at = 0; at < back.size(); at = place(++i))
			{
				QCOMPARE(place(i), at);
				QVERIFY(offset(i + 1) - offset(i) <= (i ? Voices::NextChunk : Voices::FirstChunk));
			}
			QCOMPARE(place(i), int(back.size()));
			QCOMPARE(offset(i), int(record.size()));
		}
	}
	QByteArray damaged = Voices::encode(QByteArray(5000, char(0x90))), none;
	damaged[60] = char(damaged[60] ^ 4);
	QVERIFY(!Voices::decode(damaged, &none, nullptr, &error));
	QVERIFY(!Voices::decode(QByteArray(40, '\0'), &none, nullptr, &error));

	// WAVs: another rate gives as long a sound, a tone too high for the game's is gone, and what is no WAV is refused.
	QByteArray a, b;
	QVERIFY2(Voices::readWav(tone(1, 44100, 440), false, &a, &error), qPrintable(error));
	QVERIFY(std::abs(int(a.size()) - Voices::Rate) < 3);
	auto loud = [](const QByteArray &s) {
		double sum = 0;
		for (int i = 200; i < s.size() - 200; i++)
			sum += std::pow(int(uint8_t(s[i])) - 128, 2);
		return std::sqrt(sum / (s.size() - 400));
	};
	QVERIFY(std::fabs(loud(a) - 12000 / 256.0 / std::sqrt(2)) < 1);
	QVERIFY(Voices::readWav(tone(1, 44100, 9000), false, &b, &error));
	QVERIFY(loud(b) < 1);
	QVERIFY(Voices::readWav(Voices::writeWav(a, Voices::Rate), false, &b, &error));
	QVERIFY(a == b);
	QVERIFY(!Voices::readWav("OggS", false, &b, &error));
	QVERIFY(!Voices::readWav(tone(1, 44100, 440).left(44), false, &b, &error));
	QVERIFY(!Voices::readWav(tone(100, 8000, 440), false, &b, &error) && error.contains("93"));

	// How a line is looked up.
	QVector<Voices::Phrase> p;
	const QByteArray sound = Voices::encode(QByteArray(100, char(0x80)));
	Voices::put(&p, {"Who dares? ", sound});
	Voices::put(&p, {"Go away. ", sound});
	QCOMPARE(Voices::put(&p, {"Who dares? You! ", sound}), 0);	// else the shorter would be found first
	QCOMPARE(Voices::put(&p, {"Go away.", sound}), 2);
	QCOMPARE(p.size(), 3);
	QCOMPARE(Voices::hear(p, "  Who dares?  Go away. ").phrases, (QVector<int>{1, 2}));
	QVERIFY(Voices::hear(p, "Who dares?  Go away. ").lost.isEmpty());
	QCOMPARE(Voices::hear(p, "Who dares? Go home. ").lost, QByteArray("Go home. "));
	QVERIFY(Voices::hear(p, "Hello. Who dares? ").phrases.isEmpty());
	QVERIFY(!Voices::whyNot("").isEmpty() && !Voices::whyNot(" a").isEmpty() && !Voices::whyNot(QByteArray(256, 'a')).isEmpty());
	QVERIFY(Voices::whyNot(QByteArray(255, 'a')).isEmpty());
	QCOMPARE(Voices::nameOf("x/SOUND/e80.flx"), QStringLiteral("E80"));
	QVERIFY(Voices::nameOf("SOUND/SOUND.FLX").isEmpty() && Voices::nameOf("E80.FLX.orig").isEmpty());
}

// The films play as FlicPlayer plays them: timed by its ticks, a picture over the last.
void Tests::films()
{
	MainWindow window;
	window.resize(1500, 900);
	window.show();
	QString error;
	QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
	FilmView &v = *window.filmView();
	if (v.films().isEmpty())
		QSKIP("no films in U8_DATA");
	for (const QString &name : v.films())
	{
		QVERIFY2(v.showFilm(name), qPrintable(v.problem()));
		const Film &f = v.film();
		qInfo("%s: %d pictures, %.1f s", qPrintable(name), f.pictures(), f.length() / 1000.0);
		QVERIFY(f.pictures() > 200 && f.length() > 20000 && f.length() < 10 * 60000);
		int said = 0, was = 0;
		for (const FilmMoment &m : f.moments())
		{
			QVERIFY(m.ms >= was);
			was = m.ms;
			if (m.what != FilmMoment::Say)
				continue;
			said++;
			int rate = 0, jumps = 0;
			const QByteArray samples = f.speech(m.value, &rate);
			QVERIFY(samples.size() > 1000 && rate > 10000 && rate < 12000);
			for (int i = 1; i < samples.size(); i++)
				jumps += std::abs(int(uint8_t(samples[i])) - int(uint8_t(samples[i - 1]))) > 128;
			QVERIFY(jumps < samples.size() / 1000);	// read with the wrong sign it is all jumps
		}
		QVERIFY(said > 0);
	}
	const QString intro = v.films().contains("EINTRO.SKF") ? "EINTRO.SKF" : v.films().first();
	QVERIFY(v.showFilm(intro));
	auto black = [](const QImage &i) {
		for (int y = 0; y < i.height(); y++)
			for (int x = 0; x < i.width(); x++)
				if (qGray(i.pixel(x, y)) > 8)
					return false;
		return true;
	};
	Film f = v.film();
	QCOMPARE(f.at(0).size(), QSize(Film::Width, Film::Height));
	QVERIFY(black(f.at(0)));
	// Back and forth is the same as straight there.
	const int middle = f.length() / 2;
	const QImage once = f.at(middle);
	QVERIFY(!black(once));
	QVERIFY(f.at(f.length()) != once);
	QCOMPARE(f.at(middle), once);
	// The slider, the buttons and the files.
	v.seek(middle);
	QCOMPARE(v.time(), middle);
	v.step(1);
	const int next = v.time();
	QVERIFY(next > middle);
	v.step(1);
	QVERIFY(v.time() > next);
	v.step(-1);
	QCOMPARE(v.time(), next);
	const QString png = temp_.filePath("film.png"), wav = temp_.filePath("film.wav");
	QVERIFY2(v.savePicture(png, &error), qPrintable(error));
	QCOMPARE(QImage(png).size(), QSize(Film::Width, Film::Height));
	QVERIFY2(v.saveSpeech(wav, &error), qPrintable(error));
	QVERIFY(QFileInfo(wav).size() > 5000);
	window.tabs()->setCurrentWidget(&v);
	if (const QString shot = qEnvironmentVariable("U8_FILM_SHOT"); !shot.isEmpty())
	{
		QTest::qWait(100);
		QVERIFY(window.grab().save(shot));
	}
	// Playing keeps the clock's time, and stops when the tab is left.
	v.seek(0);
	v.findChild<QCheckBox *>()->setChecked(false);
	v.play();
	QTRY_VERIFY_WITH_TIMEOUT(v.time() > 300, 3000);
	QVERIFY(v.playing());
	window.tabs()->setCurrentIndex(0);
	QVERIFY(!v.playing());
	// A film cut short is refused or ends early, and nothing worse.
	QFile file(World::filePath(data_, "STATIC/" + intro));
	QVERIFY(file.open(QIODevice::ReadOnly));
	const QByteArray whole = file.readAll();
	Film bad;
	QVERIFY(!bad.load(QByteArray(), &error) && !bad.load(whole.left(100), &error));
	for (int seed = 0; seed < 20; seed++)
	{
		QByteArray b = whole;
		for (int k = 0; k < 400; k++)
			b[int((seed * 7919LL + k * 104729LL * (seed + 3)) % b.size())] = char(k * 37 + seed);
		if (bad.load(b, &error))
			bad.at(std::min(bad.length(), 60000));
	}
}

void Tests::voices()
{
	QString error;
	const QString wav = QDir(data_).filePath("tone.wav"), sound = find(data_, "SOUND");
	auto put = [&](double seconds) {
		QFile f(wav);
		return f.open(QIODevice::WriteOnly) && f.write(tone(seconds, 22050, 300)) > 0;
	};
	QVERIFY(put(2));
	const QByteArray first = "Who dares? ";
	{
		MainWindow window;
		window.resize(1400, 800);
		window.show();
		QVERIFY2(window.loadWorld(data_, QString(), &error), qPrintable(error));
		if (window.world()->voiceFile("E80").isNull())
			QSKIP("The game has no recordings.");
		VoicesView *v = window.voicesView();
		window.tabs()->setCurrentWidget(v);
		QVERIFY(v->speakers()->topLevelItemCount() > 30);

		// Hydros: her first line is there, and so is one of several recordings.
		v->showVoice("E80", first);
		QCOMPARE(v->voice(), QStringLiteral("E80"));
		QVERIFY(v->said()->currentItem());
		QCOMPARE(v->text()->text(), QString::fromLatin1(first));
		QVERIFY(v->said()->currentItem()->text(1).endsWith(" s"));
		QVERIFY(v->said()->currentItem()->text(2).startsWith("HYDROS"));
		v->showVoice("E80", "Indeed, piteous mortal, I am Hydros. Know that it is into -my- domain that you have trespassed. ");
		QCOMPARE(v->said()->currentItem()->childCount(), 2);
		if (qEnvironmentVariableIsSet("U8_VOICES_SHOT"))
			window.grab().save(qEnvironmentVariable("U8_VOICES_SHOT"));

		// Another recording for one line; out again; and back.
		const QByteArray before = window.world()->voiceFile("E80");
		QVERIFY2(v->setRecording("E80", first, wav), qPrintable(v->problem()));
		QVector<Voices::Phrase> all;
		QVERIFY(Voices::read(window.world()->voiceFile("E80"), &all, &error));
		QVERIFY(std::abs(Voices::samplesIn(all[Voices::indexOf(all, first)].sound) - 2 * Voices::Rate) < 3);
		QVERIFY(window.world()->dirty());
		QCOMPARE(window.world()->pendingFiles(), QStringList{"SOUND/E80.FLX"});
		window.editor()->undo()->undo();
		QVERIFY(window.world()->voiceFile("E80") == before && !window.world()->dirty());
		window.editor()->undo()->redo();
		QVERIFY(v->removeRecordings("E80", {"Why do you disturb my rest? "}));
		v->showVoice("E80", "Why do you disturb my rest? ");
		QVERIFY(v->said()->currentItem()->text(1).isEmpty());
		QVERIFY(!v->removeRecordings("E80", {"Nobody says this. "}));
		QVERIFY(!v->setRecording("E80", first, wav + "x") && !v->problem().isEmpty());

		// Somebody without a voice gets one: a file the game had not.
		int devon = -1;
		for (int m : window.world()->mapNumbers())
			for (const MapItem &i : window.world()->map(m).items)
				if (i.source == MapItem::Npc && i.parent < 0 && i.record == 2)
					devon = i.shape;
		QVERIFY(devon > 0);
		const QString name = Voices::nameFor(devon);
		QVERIFY(window.world()->voiceFile(name).isNull());
		v->showVoice(name);
		QCOMPARE(v->voice(), name);
		QByteArray line;
		for (const Voices::Line &l : Voices::lines(*window.world()))
			if (l.shape == devon && l.whole && l.text.count(". ") > 1 && l.text.size() < 200 && line.isEmpty())
				line = l.text;
		QVERIFY(!line.isEmpty());
		const QByteArray part = line.left(line.indexOf(". ") + 2);
		QVERIFY(v->setRecording(name, part, wav));
		v->showVoice(name, line);
		QCOMPARE(v->said()->currentItem()->text(1), QStringLiteral("in part"));
		auto told = [&](const QString &what) {
			for (const Problem &p : Check::find(*window.world()))
				if (p.voice == name && p.text.contains(what))
					return true;
			return false;
		};
		QVERIFY(told("neither heard nor shown"));
		QVERIFY(v->setRecording(name, line.mid(part.size()).trimmed(), wav));
		QVERIFY(!told("neither heard nor shown"));
		QVERIFY(v->setRecording(name, "Nobody says this. ", wav));
		QVERIFY(told("nothing in the usecode says"));
		QVERIFY(v->removeRecordings(name, {"Nobody says this. "}));

		QVector<Change> changes;
		QVERIFY(Changes::find(*window.world(), &changes, &error));
		QMap<Change::Kind, int> kinds;
		for (const Change &c : changes)
			if (!c.voice.isEmpty())
				kinds[c.kind]++;
		QCOMPARE(kinds, (QMap<Change::Kind, int>{{Change::Added, 2}, {Change::Changed, 1}, {Change::Removed, 1}}));
		QCOMPARE(changes.size(), 4);

		// Recovered as not saved, then saved.
		World::Recovered work;
		QVERIFY(window.world()->unsavedWork(&work, &error));
		World again;
		QVERIFY2(again.load(data_, QString(), &error, work), qPrintable(error));
		QVERIFY(again.dirty());
		QVERIFY(again.voiceFile(name) == window.world()->voiceFile(name) && again.voiceFile("E80") == window.world()->voiceFile("E80"));
		QVERIFY(window.save());
		QVERIFY(QFile::exists(QDir(sound).filePath(name + ".FLX")));
		QCOMPARE(QFileInfo(QDir(sound).filePath(name + ".FLX.orig")).size(), 0);
		QVERIFY(QFile::exists(QDir(sound).filePath(name + ".FLX.orig")));

		// Undone after the save: the file stays, with nobody saying anything.
		while (window.editor()->undo()->canUndo())
			window.editor()->undo()->undo();
		QVERIFY(window.save());
		QVERIFY(Changes::find(*window.world(), &changes, &error));
		QVERIFY(changes.isEmpty());
		while (window.editor()->undo()->canRedo())
			window.editor()->undo()->redo();
		QVERIFY(window.save());
	}
	World w;
	QVERIFY2(w.load(data_, QString(), &error), qPrintable(error));
	QVERIFY(!w.dirty());
	QVector<Change> changes;
	QVERIFY(Changes::find(w, &changes, &error));
	QCOMPARE(changes.size(), 4);
}

void Tests::voiceMods()
{
	// Two mods on one voice file and a new one, on a clean copy in either order: the same phrases.
	QTemporaryDir other;
	const QString clean = other.filePath("GAME");
	QVERIFY(copyTree(data_, clean));
	auto world = [&](const QString &dir) {
		auto w = std::make_unique<World>();
		QString error;
		if (!w->load(dir, QString(), &error))
			qWarning("%s", qPrintable(error));
		return w;
	};
	auto file = [](const World &w, const QString &name) {
		QVector<Voices::Phrase> out;
		if (!w.voiceFile(name).isNull())
			Voices::read(w.voiceFile(name), &out, nullptr);
		return out;
	};
	if (world(data_)->voiceFile("E80").isNull())
		QSKIP("The game has no recordings.");
	auto sound = [](int level, int size) {
		QByteArray s(size, char(0x80));
		for (int i = 0; i < size; i += 50)
			s[i] = char(level);
		return Voices::encode(s);
	};
	auto mod = [&](const std::function<void(World &)> &change) {
		auto w = world(data_);
		change(*w);
		QString error;
		const QByteArray out = Mod::make(*w, {"m", "", ""}, &error);
		if (out.isNull())
			qWarning("%s", qPrintable(error));
		return out;
	};
	auto with = [&](World &w, const QString &name, const QByteArray &text, const QByteArray &s) {
		QVector<Voices::Phrase> all = file(w, name);
		if (s.isEmpty())
			all.remove(Voices::indexOf(all, text));
		else
			Voices::put(&all, {text, s});
		w.setVoiceFile(name, Voices::build(all));
	};
	const QByteArray one = mod([&](World &w) {
		with(w, "E80", "Who dares? ", sound(200, 3000));
		with(w, "E80", "I like fish. ", sound(210, 100));
		with(w, "E1", "I am the Avatar. ", sound(220, 70000));
	});
	const QByteArray two = mod([&](World &w) {
		with(w, "E80", "I like fish. Very much. ", sound(230, 100));
		with(w, "E80", "Why do you disturb my rest? ", QByteArray());
		with(w, "E1", "Hello! ", sound(240, 100));
	});
	const QByteArray clash = mod([&](World &w) { with(w, "E80", "Who dares? ", sound(201, 50)); });
	QVERIFY(!one.isNull() && !two.isNull() && !clash.isNull());
	QVERIFY(one.size() < 200000);	// what changed, not the file

	QHash<QByteArray, QByteArray> made[2];
	for (int order = 0; order < 2; order++)
	{
		const QString dir = other.filePath(QString::number(order));
		QVERIFY(copyTree(clean, dir));
		QString error;
		for (const QByteArray &m : order ? QVector<QByteArray>{two, one} : QVector<QByteArray>{one, two})
		{
			auto w = world(dir);
			Mod::Applied a;
			QVERIFY2(Mod::apply(*w, m, &a, &error), qPrintable(error));
			QVERIFY2(a.clashes.isEmpty(), qPrintable(a.clashes.join('\n')));
			QCOMPARE(a.done.size(), 3);
			World::Recovered work;
			work.files = a.files;
			World next;
			QVERIFY2(next.load(dir, QString(), &error, work), qPrintable(error));
			QVERIFY2(next.save(&error), qPrintable(error));
		}
		auto w = world(dir);
		for (const QString &name : {QStringLiteral("E80"), QStringLiteral("E1")})
			for (const Voices::Phrase &p : file(*w, name))
				made[order].insert(name.toLatin1() + p.text, p.sound);
		const QVector<Voices::Phrase> all = file(*w, "E80");
		QVERIFY(Voices::indexOf(all, "I like fish. Very much. ") < Voices::indexOf(all, "I like fish. "));
		QVERIFY(Voices::indexOf(all, "Why do you disturb my rest? ") < 0);
		QCOMPARE(file(*w, "E1").size(), 2);

		Mod::Applied a;
		QVERIFY(Mod::apply(*w, one, &a, &error));
		QVERIFY(a.files.isEmpty() && a.clashes.isEmpty() && a.there.size() == 3);
		QVERIFY(Mod::apply(*w, clash, &a, &error));
		QCOMPARE(a.clashes.size(), 1);
		// Both in one mod: a made file is not taken for the game's own.
		const QByteArray both = Mod::make(*w, {"both", "", ""}, &error);
		QVERIFY(Mod::apply(*world(clean), both, &a, &error));
		QCOMPARE(a.done.size(), 6);
	}
	QVERIFY(made[0] == made[1]);

	// A mod cannot write anywhere, or put in what would stop the game.
	auto bad = [&](const QByteArray &from, const QByteArray &to) {
		QByteArray m = one;
		m.replace(from, to);
		Mod::Applied a;
		QString error;
		return m != one && (!Mod::apply(*world(clean), m, &a, &error) || !a.clashes.isEmpty()) && a.files.isEmpty();
	};
	QVERIFY(bad("SOUND/E1.FLX", "SOUND/../E1.FLX"));
	QVERIFY(bad("SOUND/E1.FLX", "SOUND/SOUND.FLX"));
	QVERIFY(bad("SOUND/E1.FLX", "SOUND/E100000.FLX"));
	QVERIFY(bad("I am the Avatar. ", " I am the Avatar. "));
	QVERIFY(bad("\"sound\":\"", "\"sound\":\"AAAAAAAAAAAAAAAAAAAA"));
}

QTEST_MAIN(Tests)
#include "tests.moc"
