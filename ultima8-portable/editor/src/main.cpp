// u8edit.
//
//   u8edit [--data DIR] [--save FILE] [--map N]
//   u8edit [--data DIR] --export-names FILE
//   u8edit [--data DIR] [--save FILE] --check
//   u8edit [--data DIR] --changes
//   u8edit [--data DIR] --export-mod FILE [--mod-name NAME] [--mod-author NAME] [--mod-about TEXT]
//   u8edit [--data DIR] --apply-mod FILE [--apply-mod FILE...]
//
// An editor for Ultima VIII's world and game data.
//
// With no --data it uses U8_DATA, then the folder it last used, then the port's (data= in
// u8port.cfg), then asks. The switches after that are for testing and for pictures: they set up
// a view, save it, and quit.

#include <memory>

#include <QAction>
#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QSpinBox>
#include <QStyleFactory>
#include <QTabWidget>
#include <QTextStream>
#include <QTimer>

#include "data/changes.h"
#include "data/check.h"
#include "data/gamefiles.h"
#include "data/modfile.h"
#include "data/world.h"
#include "ui/graphview.h"
#include "ui/itempanel.h"
#include "ui/mainwindow.h"
#include "ui/mapview.h"
#include "ui/usecodeview.h"
#include "ui/workspaces.h"

static void darkPalette(QApplication &app)
{
	app.setStyle(QStyleFactory::create("Fusion"));
	QPalette p;
	p.setColor(QPalette::Window, QColor(37, 37, 42));
	p.setColor(QPalette::WindowText, QColor(225, 225, 225));
	p.setColor(QPalette::Base, QColor(26, 26, 30));
	p.setColor(QPalette::AlternateBase, QColor(33, 33, 38));
	p.setColor(QPalette::ToolTipBase, QColor(45, 45, 52));
	p.setColor(QPalette::ToolTipText, QColor(230, 230, 230));
	p.setColor(QPalette::Text, QColor(225, 225, 225));
	p.setColor(QPalette::PlaceholderText, QColor(150, 150, 155));
	p.setColor(QPalette::Button, QColor(45, 45, 52));
	p.setColor(QPalette::ButtonText, QColor(225, 225, 225));
	p.setColor(QPalette::Highlight, QColor(60, 110, 180));
	p.setColor(QPalette::HighlightedText, Qt::white);
	p.setColor(QPalette::Link, QColor(110, 170, 255));
	p.setColor(QPalette::Disabled, QPalette::Text, QColor(120, 120, 120));
	p.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(120, 120, 120));
	p.setColor(QPalette::Disabled, QPalette::WindowText, QColor(120, 120, 120));
	app.setPalette(p);
}

// "1 vial of blood" as "a vial of blood", "2 vials of blood" as "vials of blood", "sword" as "a sword". The
// game puts its plural s after a space for some.
static QString article(QString name)
{
	const bool several = name.startsWith(QLatin1String("2 "));
	const bool counted = several || name.startsWith(QLatin1String("1 "));
	if (counted)
		name.remove(0, 2);
	if (name.endsWith(QLatin1String(" s")))
		name.remove(name.size() - 2, 1);
	static const QRegularExpression plain(QStringLiteral("^(an? |the |some |[A-Z])|(ware|s)$"));
	static const QSet<QString> stuff = {"volcanic ash", "pumice", "obsidian", "iron", "brimstone", "daemon bone", "molten rock"};
	if (several || stuff.contains(name) || (!counted && plain.match(name).hasMatch()))
		return name;
	return (QStringLiteral("aeiou").contains(name.left(1).toLower()) ? QStringLiteral("an ") : QStringLiteral("a ")) + name;
}

// What the Hero's journey (docs/JOURNEY.md) calls things: {"items": {id: [one, several]}, "people": {n: name}},
// an item's id its shape, with a reagent's frame above it. The names are those the game gives when they are
// looked at.
static bool exportNames(const World &world, const QString &path)
{
	QJsonObject items, people;
	for (int s = 1; s < 1024; s++)
	{
		const TypeInfo &t = world.shapes().type(s);
		const int frames = world.shapes().frameCount(s);
		if (!frames || t.fixed || t.family == FamilyGlobEgg || t.family == FamilyUsecodeEgg || t.family == FamilyMonsterEgg
			|| t.family == FamilyTeleportEgg)
			continue;
		QString last;
		for (int f = 0; f < (t.family == FamilyReagent ? frames : 1); f++)
		{
			MapItem it;
			it.shape = uint16_t(s);
			it.frame = uint8_t(f);
			it.quality = t.family == FamilyQuantity || t.family == FamilyReagent;
			QJsonArray name{world.itemName(0, it, true)};
			if (name[0].toString().isEmpty() || (f && name[0].toString() == last))
				continue;	// a heap of the reagent before: the port's log has its first frame
			last = name[0].toString();
			if (it.quality)
			{
				it.quality = 2;
				name.append(world.itemName(0, it, true));
			}
			for (int k = 0; k < name.size(); k++)
				name[k] = article(name[k].toString());
			items.insert(QString::number(s | f << 16), name);
		}
	}
	for (int m : world.mapNumbers())
		for (const MapItem &it : world.map(m).items)
			if (it.source == MapItem::Npc && it.parent < 0 && it.record > 0)
			{
				const QString name = world.itemName(m, it, true);
				if (!name.isEmpty())
					people.insert(QString::number(it.record), name);
			}
	QFile f(path);
	return f.open(QIODevice::WriteOnly) && f.write(QJsonDocument(QJsonObject{{"items", items}, {"people", people}}).toJson()) > 0;
}

// What the game's folder has that the original has not, printed; or written as a mod; or a mod put on it.
static int mods(const QString &dir, const QString &save, const QString &exportTo, const Mod::Info &info, const QStringList &applyFrom)
{
	World world;
	QString why;
	QTextStream out(stdout);
	auto fail = [&](int code) {
		qCritical("%s", qPrintable(why));
		return code;
	};
	if (!world.load(dir, save, &why))
		return fail(2);
	if (!applyFrom.isEmpty())
	{
		// One after another, each on what the ones before made; nothing is written unless all can be.
		World::Recovered work;
		std::unique_ptr<World> with;
		for (const QString &path : applyFrom)
		{
			QFile f(path);
			Mod::Applied made;
			if (!f.open(QIODevice::ReadOnly))
				why = path + QStringLiteral(": ") + f.errorString();
			if (!why.isEmpty() || !Mod::apply(with ? *with : world, f.readAll(), &made, &why))
				return fail(2);
			const QString name = applyFrom.size() > 1 ? QFileInfo(path).fileName() + QStringLiteral(": ") : QString();
			for (const QString &c : made.clashes)
				out << name << "in the way: " << c << '\n';
			if (!made.clashes.isEmpty())
			{
				out << "nothing was changed\n";
				return 1;
			}
			for (const QString &l : made.left)
				out << name << "left: " << l << '\n';
			for (auto i = made.files.cbegin(); i != made.files.cend(); ++i)
			{
				work.files.insert(i.key(), i.value());
				work.madeFrom.insert(i.key(), GameFiles::hashOf(i.key()));
			}
			if (!made.files.isEmpty())
			{
				with = std::make_unique<World>();
				if (!with->load(dir, save, &why, work))
					return fail(2);
			}
			out << name << made.done.size() << " changed, " << made.there.size() << " were so already\n";
		}
		return with && !with->save(&why) ? fail(2) : 0;
	}
	if (!exportTo.isEmpty())
	{
		const QByteArray mod = Mod::make(world, info, &why);
		for (const QString &f : Mod::withoutOriginal(world))
			out << f << " is not as the game is sold and has no .orig beside it: its changes are not in the mod\n";
		if (mod.isNull())
			return fail(1);
		QSaveFile f(exportTo);
		if (!f.open(QIODevice::WriteOnly) || f.write(mod) != mod.size() || !f.commit())
		{
			why = exportTo + QStringLiteral(": ") + f.errorString();
			return fail(2);
		}
		return 0;
	}
	QVector<Change> changes;
	if (!Changes::find(world, &changes, &why))
		return fail(2);
	for (const Change &c : changes)
		out << c.group.simplified() << ": " << Changes::kindName(c.kind).toLower() << ": " << c.what << (c.text.isEmpty() ? "" : ": ") << c.text << '\n';
	out << changes.size() << " changes\n";
	return 0;
}

int main(int argc, char **argv)
{
	QApplication app(argc, argv);
	QApplication::setOrganizationName("u8port");
	QApplication::setApplicationName("u8edit");
	darkPalette(app);

	QCommandLineParser cl;
	cl.setApplicationDescription("An editor for Ultima VIII's world and game data");
	cl.addHelpOption();
	QCommandLineOption data("data", "The game folder, with STATIC and USECODE.", "dir");
	QCommandLineOption save("save", "A saved game (U8SAVE.nnn) or a GAMEDAT folder to take movable items from.", "file");
	QCommandLineOption map("map", "The map to open.", "n");
	QCommandLineOption at("at", "Centre the view on world x,y,z.", "x,y,z");
	QCommandLineOption zoom("zoom", "The view's zoom (1 is actual size).", "z");
	QCommandLineOption pick("select", "Select the item with this index on the map and show its details.", "item");
	QCommandLineOption roof("roof", "Hide what is at or above this height.", "z");
	QCommandLineOption size("size", "The window's size.", "wxh");
	QCommandLineOption shot("shot", "Save the window to this PNG, then quit.", "file");
	QCommandLineOption graph("graph", "Show the transitions tab.");
	QCommandLineOption tab("tab", "Show a tab: map, transitions, data, flags, usecode, scenes, voices or films.", "name");
	QCommandLineOption usecodeClass("class", "Show this usecode class in the Usecode tab.", "n");
	QCommandLineOption codeGraph("code-graph", "With --class: show it as a graph, at this event.", "event");
	QCommandLineOption noEggs("no-eggs", "Start with eggs hidden.");
	QCommandLineOption collision("collision", "Start with the collision view: items as their boxes.");
	QCommandLineOption namesOut("export-names", "Write the names of items and people to this file, for Ultima Cartographer's Hero's journey, then quit.", "file");
	QCommandLineOption check("check", "Print what would go wrong in the game, without what the original has, then quit: 1 when there are errors.");
	cl.addOption(namesOut);
	QCommandLineOption changes("changes", "Print what differs from the original game (the .orig files), then quit.");
	QCommandLineOption exportMod("export-mod", "Write what differs from the original game to this file, a mod, then quit.", "file");
	QCommandLineOption modName("mod-name", "With --export-mod: the mod's name.", "name");
	QCommandLineOption modAuthor("mod-author", "With --export-mod: who made it.", "name");
	QCommandLineOption modAbout("mod-about", "With --export-mod: what it is.", "text");
	QCommandLineOption applyMod("apply-mod", "Put this mod on the game folder and save, then quit: 1 when something is in the way. May be given more than once: all of them or none.", "file");
	cl.addOption(check);
	cl.addOptions({changes, exportMod, modName, modAuthor, modAbout, applyMod});
	cl.addOptions({data, save, map, at, zoom, pick, roof, size, shot, graph, tab, usecodeClass, codeGraph, noEggs, collision});
	cl.process(app);

	QString dir = cl.value(data);
	if (dir.isEmpty())
		dir = qEnvironmentVariable("U8_DATA");
	if (dir.isEmpty())
		dir = QSettings().value("dataDir").toString();
	if (dir.isEmpty())
		dir = MainWindow::portDataDir();
	const bool named = cl.isSet(data) || !qEnvironmentVariable("U8_DATA").isEmpty() || cl.isSet(shot);

	if (cl.isSet(namesOut))
	{
		World world;
		QString why;
		if (world.load(dir, cl.value(save), &why) && exportNames(world, cl.value(namesOut)))
			return 0;
		qCritical("%s", qPrintable(why.isEmpty() ? cl.value(namesOut) + ": cannot be written" : why));
		return 1;
	}

	if (cl.isSet(changes) || cl.isSet(exportMod) || cl.isSet(applyMod))
		return mods(dir, cl.value(save), cl.value(exportMod), {cl.value(modName), cl.value(modAuthor), cl.value(modAbout)}, cl.values(applyMod));

	if (cl.isSet(check))
	{
		World world;
		QString why;
		QSet<QString> old;
		if (!world.load(dir, cl.value(save), &why) || !Check::original(dir, world.saveSource(), &old, &why))
		{
			qCritical("%s", qPrintable(why));
			return 2;
		}
		QTextStream out(stdout);
		int errors = 0, shown = 0;
		for (const Problem &p : Check::find(world))
		{
			if (old.contains(p.key))
				continue;
			shown++;
			errors += p.severity == Problem::Error;
			out << Check::severityName(p.severity) << ": ";
			if (p.map >= 0)
				out << "map " << p.map << ": ";
			if (p.item >= 0)
			{
				const MapItem &it = world.map(p.map).items[p.item];
				out << world.describe(it) << " at " << it.x << ", " << it.y << ", " << it.z << ": ";
			}
			out << p.text << '\n';
		}
		out << shown << " found, " << old.size() << " in the original game\n";
		return errors ? 1 : 0;
	}

	MainWindow window;
	if (cl.isSet(size))
	{
		const QStringList wh = cl.value(size).split('x');
		if (wh.size() == 2)
			window.resize(wh[0].toInt(), wh[1].toInt());
	}
	else if (!QSettings().contains("window/geometry"))
		window.resize(1400, 900);
	window.show();

	QString error;
	while (!window.world())
	{
		if (!dir.isEmpty() && !named)
			dir = window.offerCopy(dir);
		if (!dir.isEmpty() && window.loadWorld(dir, cl.value(save), &error))
			break;
		if (!dir.isEmpty())
			QMessageBox::warning(&window, "U8 Editor", error);
		if (cl.isSet(shot))
			return 1;
		dir = QFileDialog::getExistingDirectory(&window, "The Ultima 8 folder (with STATIC and USECODE)");
		if (dir.isEmpty())
			break;
	}
	if (!window.world())
		return 0;
	if (!cl.isSet(shot))
		window.offerLink();

	if (cl.isSet(noEggs))
	{
		for (QAction *a : window.findChildren<QAction *>())
			if (a->text() == QObject::tr("Eggs"))
				a->setChecked(false);
	}
	if (cl.isSet(collision))
	{
		for (QAction *a : window.findChildren<QAction *>())
			if (a->text() == QObject::tr("Collision"))
				a->setChecked(true);
	}
	if (cl.isSet(roof))
		window.setRoof(cl.value(roof).toInt());
	if (cl.isSet(map))
		window.openMap(cl.value(map).toInt());
	if (cl.isSet(graph))
		window.tabs()->setCurrentWidget(window.graph());
	if (cl.isSet(tab))
	{
		const QString want = cl.value(tab).toLower();
		// The names some views had before.
		const QString now = want == QLatin1String("data") || want.startsWith(QLatin1String("game")) ? QStringLiteral("stat")
			: want.startsWith(QLatin1String("trans")) ? QStringLiteral("map links") : want.startsWith(QLatin1String("glob")) ? QStringLiteral("globs") : want;
		for (int i = 0; i < window.tabs()->count(); i++)
			if (window.tabs()->tabText(i).toLower().startsWith(now))
				window.tabs()->setCurrentIndex(i);
	}
	if (cl.isSet(usecodeClass))
	{
		window.tabs()->setCurrentWidget(window.usecodeView());
		window.usecodeView()->showClass(cl.value(usecodeClass).toInt(0, 0));
		if (cl.isSet(codeGraph))
		{
			window.usecodeView()->setGraphMode(true);
			window.usecodeView()->showClass(cl.value(usecodeClass).toInt(0, 0), cl.value(codeGraph).toInt());
		}
	}

	// Positioning waits until the window has its size.
	QTimer::singleShot(0, &window, [&] {
		MapView *view = window.mapView();
		if (cl.isSet(zoom))
			view->setZoom(cl.value(zoom).toDouble());
		if (cl.isSet(at))
		{
			const QStringList xyz = cl.value(at).split(',');
			if (xyz.size() == 3)
				view->centerOn(MapRender::toScreen(xyz[0].toInt(), xyz[1].toInt(), xyz[2].toInt()));
		}
		if (cl.isSet(pick))
		{
			window.goToItem(view->mapNumber(), cl.value(pick).toInt(), true);
			if (cl.isSet(zoom))
				view->setZoom(cl.value(zoom).toDouble());
		}
		if (cl.isSet(shot))
		{
			QTimer::singleShot(300, &window, [&] {
				window.grab().save(cl.value(shot));
				QWidget *details = window.itemPanel()->window();
				if (details != &window && details->isVisible())
				{
					QString path = cl.value(shot);
					path.insert(path.lastIndexOf('.'), "-item");
					details->grab().save(path);
				}
				QApplication::quit();
			});
		}
	});
	return app.exec();
}
