#include "ui/mainwindow.h"

#include <QAction>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QPointer>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QDockWidget>
#include <QFormLayout>
#include <QFileDialog>
#include <QFileSystemWatcher>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>
#include <QToolButton>
#include <QUndoGroup>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QDialogButtonBox>
#include <QMenu>
#include <QProgressDialog>
#include <QSplitter>
#include <QFileInfo>
#include <QMap>
#include <QSettings>
#include <QSlider>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextStream>
#include <QToolBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWidgetAction>

#include <functional>

#include "data/gamefiles.h"
#include "ui/changesview.h"
#include "ui/checkview.h"
#include "ui/codetext.h"
#include "ui/edits.h"
#include "ui/filmview.h"
#include "ui/flagsview.h"
#include "ui/gamedata.h"
#include "ui/globeditor.h"
#include "ui/globpicker.h"
#include "ui/graphview.h"
#include "ui/importdialog.h"
#include "ui/itempanel.h"
#include "ui/liveedits.h"
#include "ui/livelink.h"
#include "ui/manualview.h"
#include "ui/mapview.h"
#include "ui/minimap.h"
#include "ui/names.h"
#include "ui/itemlist.h"
#include "ui/scenepreview.h"
#include "ui/scenesview.h"
#include "ui/searchpanel.h"
#include "ui/shapetype.h"
#include "ui/spriteeditor.h"
#include "ui/shapebrowser.h"
#include "ui/translatedialog.h"
#include "ui/usecodesource.h"
#include "data/adventure.h"
#include "data/language.h"
#include "data/scene.h"
#include "data/workcopy.h"
#include "data/talk.h"
#include "ui/soundsview.h"
#include "ui/animview.h"
#include "ui/artview.h"
#include "ui/textsview.h"
#include "ui/staymenu.h"
#include "ui/modlist.h"
#include "ui/talkdialog.h"
#include "ui/usecodeview.h"
#include "ui/voicesview.h"
#include "ui/workspaces.h"

enum { MapColumn, NameColumn, ItemsColumn, ExitsColumn, PeopleColumn };

QString MainWindow::portHome()
{
	const QString env = qEnvironmentVariable("U8_HOME");
	if (!env.isEmpty())
		return env;
#ifdef Q_OS_WIN
	// u8port-beta is u8port's (port/portmain.c); u8port, the older port's
	const QDir data(qEnvironmentVariable("APPDATA"));
	return data.filePath(data.exists("u8port-beta") ? "u8port-beta" : "u8port");
#elif defined(Q_OS_MACOS)
	const QDir data(QDir::home().filePath("Library/Application Support"));
	return data.exists("u8port-beta") ? data.filePath("u8port-beta") : QDir::home().filePath(".u8port");
#else
	return QDir::home().filePath(".u8port");
#endif
}

// data= in u8port.cfg, the folder the port last ran the game from.
QString MainWindow::portDataDir()
{
	QFile f(QDir(portHome()).filePath("u8port.cfg"));
	if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
		return QString();
	QTextStream in(&f);
	while (!in.atEnd())
	{
		const QString line = in.readLine();
		if (line.startsWith(QLatin1String("data=")))
			return line.mid(5).trimmed();
	}
	return QString();
}

MainWindow::MainWindow()
{
	setWindowTitle(tr("U8 Editor"));
	editor_ = new Editor(this);
	view_ = new MapView;
	graph_ = new TransitionGraph;
	gameData_ = new GameDataView(editor_);
	tabs_ = new Workspaces;
	const QString world = tr("World"), story = tr("Story"), art = tr("Art"), sound = tr("Sound");
	tabs_->add(world, tr("Map"), view_);
	tabs_->add(world, tr("Map Links"), graph_);
	usecodeView_ = new UsecodeView;
	tabs_->add(story, tr("Usecode"), usecodeView_);
	scenes_ = new ScenesView(editor_);
	tabs_->add(story, tr("Scenes"), scenes_);
	flags_ = new FlagsView(editor_);
	tabs_->add(story, tr("Flags"), flags_);
	texts_ = new TextsView(editor_);
	tabs_->add(story, tr("Texts"), texts_);
	rolls_ = new RollsView;
	tabs_->add(story, tr("Credits"), rolls_);
	// The shapes and the globs as pictures are one widget each: here, or in the map's right panel.
	shapesPage_ = new QWidget;
	(new QVBoxLayout(shapesPage_))->setContentsMargins(0, 0, 0, 0);
	tabs_->add(art, tr("Shapes"), shapesPage_);
	globEditor_ = new GlobEditor(editor_);
	globPage_ = new QSplitter;
	auto *globList = new QWidget;
	(new QVBoxLayout(globList))->setContentsMargins(0, 0, 0, 0);
	globPage_->addWidget(globList);
	globPage_->addWidget(globEditor_);
	globPage_->setSizes({400, 600});
	globPage_->setStretchFactor(1, 1);
	tabs_->add(art, tr("Globs"), globPage_);
	anims_ = new AnimView;
	tabs_->add(art, tr("Animations"), anims_);
	art_ = new ArtView;
	tabs_->add(art, tr("Interface"), art_);
	colours_ = new ColoursView;
	tabs_->add(art, tr("Colours"), colours_);
	voices_ = new VoicesView(editor_);
	tabs_->add(sound, tr("Voices"), voices_);
	films_ = new FilmView;
	tabs_->add(sound, tr("Films"), films_);
	connect(films_, &FilmView::refused, editor_, &Editor::refused);
	connect(films_, &FilmView::changeAsked, editor_, &Editor::editMedia);
	tunes_ = new SoundsView(SoundsView::Tunes_);
	effects_ = new SoundsView(SoundsView::Effects_);
	tabs_->add(sound, tr("Tunes"), tunes_);
	tabs_->add(sound, tr("Effects"), effects_);
	for (SoundsView *s : {tunes_, effects_})
	{
		connect(s, &SoundsView::refused, editor_, &Editor::refused);
		connect(s, &SoundsView::changeAsked, editor_, &Editor::editMedia);
		connect(s, &SoundsView::told, this, [this](const QString &what) { statusBar()->showMessage(what, 15000); });
	}
	for (FileView *v : fileViews())
	{
		connect(v, &FileView::refused, editor_, &Editor::refused);
		connect(v, &FileView::changeAsked, editor_, &Editor::editMedia);
		connect(v, &FileView::told, this, [this](const QString &what) { statusBar()->showMessage(what, 15000); });
	}
	connect(texts_, &TextsView::showClass, this, [this](int classId) {
		tabs_->setCurrentWidget(usecodeView_);
		usecodeView_->showClass(classId);
	});
	connect(art_, &ArtView::editAsked, this, [this](const QString &path, int record) {
		auto *dialog = new SpriteEditor(*world_, editor_, path, record, 0, this);
		dialog->setAttribute(Qt::WA_DeleteOnClose);
		dialog->show();
	});
	connect(editor_, &Editor::mediaChanged, this, [this](const QString &path) {
		for (FileView *v : fileViews())
			v->reload(path);
		// Everything is drawn in the game's colours.
		if (path == QLatin1String("STATIC/U8PAL.PAL"))
		{
			view_->refresh();
			shapes_->setWorld(world_.get());
			globPicker_->shapesChanged();
			globEditor_->reload();
			anims_->setWorld(world_.get());
		}
		films_->reload(path);
		tunes_->reload(path);
		effects_->reload(path);
		updateTitle();
	});
	tabs_->add(tr("Statistics"), tr("Statistics"), gameData_);
	live_ = new LiveLink(this);
	liveEdits_ = new LiveEdits(live_, this);
	undoGroup_ = new QUndoGroup(this);
	undoGroup_->addStack(editor_->undo());
	undoGroup_->addStack(liveEdits_->undo());
	undoGroup_->setActiveStack(editor_->undo());
	connect(liveEdits_, &LiveEdits::said, this, [this](const QString &text) { statusBar()->showMessage(text, 8000); });
	// The slots are on the map at the next state.
	connect(liveEdits_, &LiveEdits::made, this, [this](const QVector<int> &items) { toSelect_ = items; });
	buildNotice();

	panel_ = new ItemPanel;

	status_ = new QLabel;
	zoomLabel_ = new QLabel;
	statusBar()->addWidget(status_, 1);
	liveLabel_ = new QLabel;
	statusBar()->addPermanentWidget(liveLabel_);
	statusBar()->addPermanentWidget(zoomLabel_);
	buildDocks();
	buildMenus();

	connect(live_, &LiveLink::started, this, [this] {
		runningWorld_.reset();
		live_->forgetMatch();
		usecodeView_->forgetPlayed();
		playedCode_ = world_ ? std::make_unique<Usecode>(world_->usecode()) : nullptr;
		showScripts();
		showLive();
	});
	// Later: both open windows, and the link is in the middle of reading.
	connect(live_, &LiveLink::joinedIn, this, [this] { QTimer::singleShot(0, this, &MainWindow::gameJoined); });
	connect(live_, &LiveLink::modsAsked, this, [this] { QTimer::singleShot(0, this, &MainWindow::showMods); });
	connect(live_, &LiveLink::scriptsChanged, this, &MainWindow::showScripts);
	connect(live_, &LiveLink::peopleMoved, this, [this] {
		// Drawing a large map again takes a while: no more than a quarter of the time goes to that.
		if (running_ && !view_->busy() && live_->where().map == view_->mapNumber()
			&& (!peopleAt_.isValid() || peopleAt_.elapsed() > 4 * peopleTook_) && runningWorld_->showPeople(live_->people(), view_->mapNumber()))
		{
			peopleAt_.start();
			view_->refreshRunning();
			peopleTook_ = peopleAt_.elapsed();
		}
		liveMoved();
	});
	connect(live_, &LiveLink::moved, this, &MainWindow::liveMoved);
	connect(live_, &LiveLink::stateChanged, this, [this] {
		flags_->setLive(live_->flags());
		updateRunning();
		liveMoved();
		showInGame();
	});
	connect(live_, &LiveLink::arrived, this, [this] {
		if (followPaused_)
			follow_->setChecked(true);
		statusBar()->showMessage(tr("The Avatar is there."), 5000);
	});
	connect(live_, &LiveLink::ended, this, [this] {
		flags_->setLive(QByteArray());
		if (running_)
			statusBar()->showMessage(tr("The game ended. The map is the edited save again."), 8000);
		showRunning(false);
		liveEdits_->setWorld(nullptr, -1);
		runningWorld_.reset();
		usecodeView_->forgetPlayed();
		playedCode_.reset();
		showScripts();
		if (!preview_->active())
			view_->setLive(LiveOverlay());
		showInGame();
		showLive();
	});
	// A game that goes into a menu says nothing: the label finds out by itself.
	auto *look = new QTimer(this);
	connect(look, &QTimer::timeout, this, &MainWindow::showLive);
	look->start(1000);
	connect(view_, &MapView::playRequested, this, [this](int x, int y, int z) { playFrom(view_->mapNumber(), x, y, z); });
	connect(view_, &MapView::itemClicked, this, [this](int item) {
		if (item >= 0)
			showDetails(view_->mapNumber(), item);
	});
	connect(view_, &MapView::selectionChanged, this, [this] {
		itemList_->showSelected(view_->selected());
		panel_->setSelectionCount(panel_->map() == view_->mapNumber() && view_->selection().contains(panel_->item())
			? int(view_->selection().size()) : 1);
		updateRelated();
	});
	connect(view_, &MapView::status, status_, &QLabel::setText);
	connect(view_, &MapView::viewChanged, this, [this] {
		zoomLabel_->setText(tr("Zoom %1%").arg(qRound(view_->zoom() * 100)));
	});
	connect(view_, &MapView::moveRequested, this, [this](int dx, int dy, int dz) {
		if (running_)
			return liveEdits_->move(view_->selection(), dx, dy, dz);
		editor_->moveItems(view_->mapNumber(), view_->selection(), dx, dy, dz);
	});
	connect(view_, &MapView::placeRequested, this, [this](const QVector<MapItem> &items) {
		if (items.isEmpty())
			return;
		if (picked_)
		{
			const auto picked = std::move(picked_);
			picked_ = nullptr;
			view_->stopPlacing();
			picked(items.first());
			return;
		}
		const QString what = items.size() == 1 ? tr("Place %1").arg(world_->describe(items.first()))
			: tr("Place a block of %n %1", nullptr, int(items.size())).arg(world_->describe(items.first()));
		if (running_)
			return liveEdits_->place(items, what);
		const QVector<int> added = editor_->addItems(view_->mapNumber(), items, what);
		if (added.size() == 1)
		{
			view_->select(added.first());
			panel_->showItem(world_.get(), view_->mapNumber(), added.first());
		}
		else if (!added.isEmpty())
			view_->setSelection(added, added.last());
	});
	connect(view_, &MapView::pasteRequested, this, &MainWindow::pasted);
	view_->setPlaceBlock(shapes_->block());
	connect(view_, &MapView::placingStopped, this, [this] {
		picked_ = nullptr;
		globPicker_->setPainting(false);
	});
	connect(scenes_, &ScenesView::pickPlace, this, [this](int map, int shape, int frame) {
		if (map >= 0 && map != view_->mapNumber())
			openMap(map);
		if (view_->mapNumber() < 0)
			return;
		tabs_->setCurrentWidget(view_);
		view_->startPlacing(shape, frame);
		picked_ = [this](const MapItem &at) {
			tabs_->setCurrentWidget(scenes_);
			scenes_->placePicked(view_->mapNumber(), at.x, at.y, at.z);
		};
	});
	connect(scenes_, &ScenesView::goToItem, this, [this](int map, int item) { goToItem(map, item, true); });
	connect(scenes_, &ScenesView::showUsecode, this, [this](int classId) {
		tabs_->setCurrentWidget(usecodeView_);
		usecodeView_->showClass(classId);
		usecodeView_->setSourceMode(true);
	});
	connect(voices_, &VoicesView::showUsecode, this, [this](int classId, int offset) {
		tabs_->setCurrentWidget(usecodeView_);
		usecodeView_->showClass(classId, -1, offset);
	});
	connect(editor_, &Editor::voicesChanged, this, &MainWindow::updateTitle);
	connect(shapes_, &ShapeBrowser::propertiesRequested, this, &MainWindow::editShapeProperties);
	connect(shapes_, &ShapeBrowser::spriteRequested, this, &MainWindow::editSprite);
	connect(shapes_, &ShapeBrowser::blockChanged, view_, &MapView::setPlaceBlock);
	globEditor_->canvas()->setPlaceBlock(shapes_->block());
	connect(shapes_, &ShapeBrowser::blockChanged, globEditor_->canvas(), &GlobCanvas::setPlaceBlock);
	connect(view_, &MapView::actionRequested, this, &MainWindow::editAction);
	connect(shapes_, &ShapeBrowser::placeRequested, this, &MainWindow::placeShape);
	connect(panel_, &ItemPanel::goToItem, this, [this](int map, int item) {
		goToShown(map, item);
	});
	connect(panel_, &ItemPanel::takeOut, this, [this](int, int item) {
		if (running_)
			liveEdits_->takeOut(item);
	});
	connect(panel_, &ItemPanel::editItem, this, [this](int map, int item, const MapItem &f, const QString &what) {
		editor_->editItem(map, item, f, what);
	});
	connect(panel_, &ItemPanel::editNpc, editor_, &Editor::editNpc);
	connect(panel_, &ItemPanel::deleteItem, this, [this](int map, int item) {
		if (running_)
			return liveEdits_->remove(selectionWith(map, item));
		if (editor_->deleteItems(map, selectionWith(map, item)))
			panel_->showItem(world_.get(), map, -1);
	});
	connect(panel_, &ItemPanel::duplicateItem, this, [this](int map, int item) {
		const int s = std::max(32, view_->snap());
		if (running_)
			return liveEdits_->copy(selectionWith(map, item), s, 0);
		const QVector<int> added = editor_->duplicateItems(map, selectionWith(map, item), s, 0);
		if (added.size() == 1)
			goToItem(map, added.first(), true);
		else if (!added.isEmpty() && map == view_->mapNumber())
			view_->setSelection(added, added.last());
	});
	connect(panel_, &ItemPanel::putInside, this, [this](int map, int item) {
		if (shapes_->shape() < 0)
			statusBar()->showMessage(tr("Pick a shape in Shapes first."), 5000);
		else if (running_)
			liveEdits_->putNew(item, shapes_->shape(), shapes_->frame());
		else if (editor_->putInside(map, item, shapes_->shape(), shapes_->frame()) >= 0)
			panel_->showItem(world_.get(), map, item);	// the holder, not what was put in it
	});
	connect(panel_, &ItemPanel::removeInside, this, [this](int map, int item) {
		const int holder = panel_->item();
		if (running_)
			return liveEdits_->remove({item});
		if (editor_->deleteItem(map, item))
			panel_->showItem(world_.get(), map, holder);
	});
	connect(panel_, &ItemPanel::pickGlob, this, [this](int map, int item) {
		if (onlyEdited())
			return;
		if (map != view_->mapNumber() || view_->selected() != item)
			goToItem(map, item, true);
		showGlobs();
	});
	connect(panel_, &ItemPanel::editGlob, this, [this](int map, int item) {
		if (onlyEdited())
			return;
		const auto &items = world_->map(map).items;
		const bool part = items[item].source == MapItem::Glob;
		if (map != view_->mapNumber() || view_->selected() != item)
			goToItem(map, item, true);
		editGlob(items[part ? items[item].parent : item].quality, part ? items[item].record : -1);
	});
	connect(globPicker_, &GlobPicker::editRequested, this, [this](int glob) {
		activateWindow();
		editGlob(glob);
	});
	connect(globPicker_, &GlobPicker::newRequested, this, [this] {
		activateWindow();
		editGlob(-1);
	});
	connect(globEditor_, &GlobEditor::placeRequested, globPicker_, &GlobPicker::placeRequested);
	connect(globEditor_, &GlobEditor::copyForEggRequested, this, [this] {
		const int egg = selectedGlobEgg();
		if (egg < 0)
			return;
		if (const int glob = editor_->copyGlobFor(view_->mapNumber(), egg); glob > 0)
			globEditor_->openGlob(glob);
	});
	connect(globEditor_, &GlobEditor::status, this, [this](const QString &text) { statusBar()->showMessage(text, 10000); });
	connect(editor_, &Editor::mapsChanged, this, [this] {
		fillMapList();
		const QVector<int> maps = world_->mapNumbers();
		if (!maps.contains(view_->mapNumber()) && !maps.isEmpty())
			openMap(maps.contains(3) ? 3 : maps.first());
		graphStale_ = true;
	});
	// What a glob puts down changed, on every map that has it.
	connect(editor_, &Editor::globChanged, this, [this] {
		view_->refresh();
		panel_->refresh();
		itemList_->itemsChanged();
		globPicker_->changed();
		globEditor_->reload();
		updateRelated();
		for (int map : world_->mapNumbers())
			updateMapRow(map);
		graphStale_ = true;
		updateTitle();
	});
	connect(globPicker_, &GlobPicker::placeRequested, this, [this](int glob) {
		const int egg = world_ ? world_->globEggShape() : -1;
		if (view_->mapNumber() < 0 || egg < 0)
			return;
		activateWindow();
		tabs_->setCurrentWidget(view_);
		view_->startPlacing(egg, 0, glob);
	});
	connect(globPicker_, &GlobPicker::paintRequested, this, [this](bool on) {
		const int egg = world_ ? world_->globEggShape() : -1;
		if (on && view_->mapNumber() >= 0 && egg >= 0)
		{
			showRunning(false);
			tabs_->setCurrentWidget(view_);
			showPanel(globsDock_);
			// On another map, begin at the height its globs have here: too low or high, they leave gaps.
			if (const int usual = view_->usualGlobHeight(); usual >= 0 && paintMap_ != view_->mapNumber())
				globPicker_->setPaintHeight(usual);
			paintMap_ = view_->mapNumber();
			view_->startPainting(egg, globPicker_->globs(), globPicker_->paintHeight(), globPicker_->paintReplaces());
		}
		else if (view_->painting())
			view_->stopPlacing();
		globPicker_->setPainting(view_->painting());
	});
	connect(globPicker_, &GlobPicker::paintChanged, this, [this] {
		if (globPicker_->paintFits() != view_->fitting())
			view_->setFitting(globPicker_->paintFits());
		view_->setPaint(globPicker_->globs(), globPicker_->paintHeight(), globPicker_->paintReplaces());
	});
	view_->setFit(&fit_);
	globPicker_->setFit(&fit_);
	connect(view_, &MapView::fitsRequested, this, [this](int square) {
		showPanel(globsDock_);
		globPicker_->showFits(view_->mapNumber(), square);
	});
	connect(view_, &MapView::paintHeightChanged, globPicker_, &GlobPicker::setPaintHeight);
	connect(view_, &MapView::paintPicked, this, [this](int glob, int height) {
		globPicker_->showGlob(glob);
		globPicker_->setPaintHeight(height);
	});
	connect(view_, &MapView::paintRequested, this, [this](const QVector<MapItem> &eggs) {
		if (editor_->paintGlobs(view_->mapNumber(), eggs, globPicker_->paintReplaces()) == 0)
			statusBar()->showMessage(tr("These squares have that already."), 5000);
	});
	connect(globPicker_, &GlobPicker::useRequested, this, [this](int glob) {
		const int egg = selectedGlobEgg();
		if (egg < 0)
			return;
		const int map = view_->mapNumber();
		MapItem it = world_->map(map).items[egg];
		it.quality = uint16_t(glob);
		// One of those listed for this egg's square: at the height it fits at.
		if (const int height = globPicker_->fitHeight(glob); height >= 0 && globPicker_->fitsAreFor(map, World::squareOf(it.x, it.y)))
			it.z = uint8_t(height);
		// What the egg had put down goes, and with it a selection of one of those items.
		if (view_->selected() != egg)
			goToItem(map, egg, true);
		editor_->editItem(map, egg, it, tr("Give glob %1 to the egg").arg(glob));
	});
	connect(view_, &MapView::selectionChanged, this, [this] {
		globPicker_->setEgg(view_->mapNumber(), selectedGlobEgg());
		globEditor_->setEgg(view_->mapNumber(), selectedGlobEgg());
	});
	connect(panel_, &ItemPanel::nudge, this, [this](int dx, int dy, int dz) {
		if (running_ && panel_->item() >= 0)
			return liveEdits_->move(selectionWith(panel_->map(), panel_->item()), dx, dy, dz);
		if (panel_->item() >= 0)
			editor_->moveItems(panel_->map(), selectionWith(panel_->map(), panel_->item()), dx, dy, dz);
	});
	connect(panel_, &ItemPanel::shapeNamed, editor_, &Editor::nameShape);
	connect(editor_, &Editor::namesChanged, this, [this](bool flags) {
		namesChanged();
		if (flags)
			usecodeView_->source()->usecodeChanged();
	});
	connect(panel_, &ItemPanel::find, this, [this](const QString &query) {
		showSearch(query);
	});
	connect(search_, &SearchPanel::goToItem, this, [this](int map, int item) { goToItem(map, item, true); });
	connect(panel_, &ItemPanel::showUsecode, this, [this](int classId, int event) {
		tabs_->setCurrentWidget(usecodeView_);
		usecodeView_->showClass(classId, event);
	});
	connect(usecodeView_, &UsecodeView::goToItem, this, [this](int map, int item) { goToItem(map, item, true); });
	connect(usecodeView_, &UsecodeView::showFlag, this, [this](int bit) {
		tabs_->setCurrentWidget(flags_);
		flags_->showFlag(bit);
	});
	connect(graph_, &TransitionGraph::openMap, this, [this](int map) {
		openMap(map);
		tabs_->setCurrentWidget(view_);
	});
	connect(graph_, &TransitionGraph::showTransition, this, [this](int index) {
		const Transition &t = world_->transitions()[index];
		if (t.fromMap >= 0 && t.fromItem >= 0)
			goToItem(t.fromMap, t.fromItem, true);
		else if (t.toItem >= 0)
			goToItem(t.toMap, t.toItem, true);
		else
			openMap(t.toMap);
		tabs_->setCurrentWidget(view_);
	});
	connect(gameData_, &GameDataView::showNpc, this, [this](int npc) {
		for (int m : world_->mapNumbers())
		{
			const auto &items = world_->map(m).items;
			for (size_t i = 0; i < items.size(); i++)
				if (!items[i].deleted && items[i].source == MapItem::Npc && items[i].parent < 0 && items[i].record == npc)
				{
					goToItem(m, int(i), true);
					return;
				}
		}
	});
	connect(tabs_, &Workspaces::currentChanged, this, &MainWindow::showPanels);
	connect(tabs_, &Workspaces::currentChanged, this, &MainWindow::chooseUndo);
	connect(globPicker_, &GlobPicker::paintChanged, this, [this] {
		// Beside the globs' page a glob picked in the list is the one open there.
		if (tabs_->currentWidget() == globPage_ && globPicker_->globs().size() == 1 && globPicker_->globs().first() != globEditor_->glob())
			globEditor_->openGlob(globPicker_->globs().first());
	});
	connect(globEditor_, &GlobEditor::opened, this, [this](int glob) {
		if (tabs_->currentWidget() == globPage_ && !globPicker_->globs().contains(glob))
			globPicker_->showGlob(glob);
	});
	connect(tabs_, &Workspaces::currentChanged, this, [this] {
		if (tabs_->currentWidget() == graph_ && graphStale_)
		{
			graphStale_ = false;
			graph_->setWorld(world_.get());
		}
	});

	connect(editor_, &Editor::mapChanged, this, &MainWindow::mapChanged);
	connect(editor_, &Editor::npcChanged, this, [this] {
		panel_->refresh();
		updateTitle();
	});
	connect(editor_, &Editor::tablesChanged, this, &MainWindow::updateTitle);
	// A shape's size or flags: every item of it is drawn, sorted and collides anew.
	connect(editor_, &Editor::shapeChanged, this, [this] {
		view_->refresh();
		panel_->refresh();
		shapes_->refreshShape();
		globPicker_->shapesChanged();
		globEditor_->reload();
		updateTitle();
	});
	// Names can follow flags (a person's name once the Avatar has met them).
	connect(editor_, &Editor::flagChanged, this, [this] {
		panel_->refresh();
		view_->update();
		updateTitle();
	});
	// Scripts: names, transitions and who uses a flag are read from them.
	usecodeView_->setEditor(editor_);
	usecodeView_->setLive(live_);
	connect(usecodeView_, &UsecodeView::stopped, this, [this] {
		tabs_->setCurrentWidget(usecodeView_);
		raise();
		activateWindow();
	});
	connect(live_, &LiveLink::stoppedChanged, this, &MainWindow::showLive);
	usecodeView_->setWhose([this](int item) {
		if (!world_ || item <= 0)
			return tr("nothing");
		for (const MapItem &p : live_->people())
			if (p.slot == item)
				return tr("%1 (%2)").arg(Names::itemName(*world_, live_->where().map, p)).arg(item);
		if (live_->items().valid() && item < ItemCacheFile::Slots)
		{
			MapItem it = live_->items().slot(item);
			if (item < ItemCacheFile::Npcs)
			{
				it.source = MapItem::Npc;
				it.record = it.slot = item;
			}
			return tr("%1 (%2)").arg(Names::itemName(*world_, live_->where().map, it)).arg(item);
		}
		return tr("item %1").arg(item);
	});
	// A flag's name shows in the scripts, and can be given there.
	connect(editor_, &Editor::usecodeChanged, this, [this] {
		usecodeView_->usecodeChanged();
		scenes_->reload();
		voices_->reload();
		texts_->usecodeChanged();
		graphStale_ = true;
		flags_->reload();
		panel_->refresh();
		view_->update();
		updateTitle();
	});
	connect(editor_, &Editor::refused, this, [this](const QString &why) {
		statusBar()->showMessage(why, 10000);
	});
	connect(editor_->undo(), &QUndoStack::cleanChanged, this, &MainWindow::updateTitle);

	// Work not saved is kept a little after it is done, not again for each key.
	keepSoon_ = new QTimer(this);
	keepSoon_->setSingleShot(true);
	keepSoon_->setInterval(15000);
	connect(keepSoon_, &QTimer::timeout, this, &MainWindow::keepWork);
	auto soon = [this] {
		if (!keepSoon_->isActive())
			keepSoon_->start();
	};
	connect(editor_->undo(), &QUndoStack::indexChanged, this, soon);
	connect(usecodeView_->source(), &UsecodeSource::typed, this, soon);

	// A file is seldom written at one go: look when it has been quiet.
	watcher_ = new QFileSystemWatcher(this);
	lookSoon_ = new QTimer(this);
	lookSoon_->setSingleShot(true);
	lookSoon_->setInterval(1000);
	connect(watcher_, &QFileSystemWatcher::fileChanged, lookSoon_, qOverload<>(&QTimer::start));
	connect(watcher_, &QFileSystemWatcher::directoryChanged, lookSoon_, qOverload<>(&QTimer::start));
	connect(lookSoon_, &QTimer::timeout, this, &MainWindow::lookAtFiles);

	QSettings s;
	restoreGeometry(s.value("window/geometry").toByteArray());
	// "window/state" was for an earlier layout, with Item and Shapes side by side on every tab.
	if (!restoreState(s.value("window/layout").toByteArray()))
		resetLayout();
	globsDock_->hide();
	panelsShown_ = true;
	tabs_->setCurrentWidget(view_);
	showPanels();
}

MainWindow::~MainWindow()
{
	// With changes not saved, the undo stack tells of being clean as it goes, after the world has.
	editor_->undo()->disconnect(this);
	live_->disconnect(this);
	liveEdits_->setWorld(nullptr, -1);
	recovery_.clear();	// closed, not ended by a crash: what was not saved was not wanted
	recovery_.close();
	editor_->disconnect(this);
	editor_->setWorld(nullptr);
	// The lists show the world, which goes before the widgets do.
	itemList_->setWorld(nullptr);
	search_->setWorld(nullptr);
	check_->setWorld(nullptr);
	changes_->setWorld(nullptr);
	globPicker_->setWorld(nullptr);
	globEditor_->setWorld(nullptr);
	scenes_->leave();
	voices_->reload();
	films_->setGame(nullptr);
	tunes_->setWorld(nullptr);
	for (FileView *v : fileViews())
		v->setWorld(nullptr);
	effects_->setWorld(nullptr);
}

void MainWindow::editShapeProperties(int shape, int frame)
{
	if (!world_ || shape < 0)
		return;
	ShapeTypeDialog dialog(*world_, shape, frame, this);
	if (dialog.exec() == QDialog::Accepted)
		editor_->editShapeType(shape, dialog.type(), tr("Change shape %1's properties").arg(shape));
}

void MainWindow::makeGlobs(bool ask)
{
	if (onlyEdited())
		return;
	const int map = view_->mapNumber();
	if (!world_ || map < 0 || view_->selection().isEmpty())
	{
		statusBar()->showMessage(tr("Select the fixed items to put in globs (Ctrl+drag, or Ctrl+A for all in view)."), 8000);
		return;
	}
	const Editor::GlobPlan plan = editor_->planGlobs(map, view_->selection());
	QString left;
	for (auto it = plan.left.cbegin(); it != plan.left.cend(); ++it)
		left += tr("<li>%n item(s): %1</li>", nullptr, it.value()).arg(it.key().toHtmlEscaped());
	if (!plan.error.isEmpty())
	{
		QMessageBox::information(this, tr("Make Globs"), QStringLiteral("<p>%1</p>").arg(plan.error.toHtmlEscaped()) +
			(left.isEmpty() ? QString() : tr("<p>Left as they are:</p><ul>%1</ul>").arg(left)));
		return;
	}
	if (ask)
	{
		int items = 0, reused = 0, largest = 0;
		for (const auto &g : plan.globs)
		{
			items += int(g.items.size());
			reused += g.reused;
			largest = std::max(largest, int(g.items.size()));
		}
		QString text = tr("<p>%n item(s) become ", nullptr, items) +
			tr("%n glob egg(s), one for each 512-unit region they are in", nullptr, int(plan.globs.size()));
		if (reused)
			text += tr(" (%n of them use a glob that already holds the same items)", nullptr, reused);
		text += tr(". The largest glob holds %1 items. GLOB.FLX gets the new globs.</p>").arg(largest);
		if (plan.moved)
			text += tr("<p>%n item(s) move by one unit: a glob places its items on a 2-unit grid from the "
				"corner of their region.</p>", nullptr, plan.moved);
		if (!left.isEmpty())
			text += tr("<p>Left as they are:</p><ul>%1</ul>").arg(left);
		text += tr("<p>In the game the items are put down when the Avatar comes near their region and "
			"taken away when the Avatar leaves; they are never saved, so they must be scenery. That keeps "
			"FIXED.DAT small and the map under the editor's limit of about %1 items (it now has %2), but near "
			"the Avatar they take item slots as before: a level that fits in the stretch of regions the game keeps "
			"around the Avatar gains little while the Avatar is there. Break Apart the Glob Egg makes a glob's "
			"items items of their own again.</p><p>It can be undone.</p>")
			.arg(World::mapItemLimit()).arg(world_->savedItemCount(map));
		if (QMessageBox::question(this, tr("Make Globs"), text, QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Ok) != QMessageBox::Ok)
			return;
	}
	const QVector<int> eggs = editor_->makeGlobs(map, plan);
	if (!eggs.isEmpty())
		view_->setSelection(eggs, eggs.last());
}

int MainWindow::selectedGlobEgg() const
{
	const int map = view_->mapNumber(), item = view_->selected();
	if (!world_ || running_ || map < 0 || item < 0)
		return -1;
	const auto &items = world_->map(map).items;
	const int egg = items[item].source == MapItem::Glob ? items[item].parent : item;
	return egg >= 0 && world_->shapes().type(items[egg].shape).family == FamilyGlobEgg ? egg : -1;
}

void MainWindow::placeShape(int shape, int frame)
{
	if (tabs_->currentWidget() == globPage_ && globEditor_->glob() > 0)
	{
		globEditor_->canvas()->startPlacing(shape, frame);
		return;
	}
	if (view_->mapNumber() < 0)
		return;
	tabs_->setCurrentWidget(view_);
	view_->startPlacing(shape, frame);
}

void MainWindow::editGlob(int glob, int item)
{
	if (!world_)
		return;
	tabs_->setCurrentWidget(globEditor_);
	if (glob > 0)
		globEditor_->openGlob(glob, item);
	else if (glob < 0)
		globEditor_->newGlob(false);
}

void MainWindow::showGlobs()
{
	const int egg = selectedGlobEgg();
	globPicker_->setEgg(view_->mapNumber(), egg);
	if (tabs_->currentWidget() != globPage_)
	{
		tabs_->setCurrentWidget(view_);
		showPanel(globsDock_);
	}
	if (egg >= 0)
		globPicker_->showGlob(world_->map(view_->mapNumber()).items[egg].quality);
}

void MainWindow::breakApartGlob(bool ask)
{
	if (onlyEdited())
		return;
	const int map = view_->mapNumber();
	if (!world_ || map < 0 || view_->selected() < 0)
	{
		statusBar()->showMessage(tr("Select a glob egg, or an item a glob egg put down."), 8000);
		return;
	}
	const MapData &m = world_->map(map);
	int egg = view_->selected();
	if (m.items[egg].source == MapItem::Glob)
		egg = m.items[egg].parent;
	if (egg < 0 || world_->shapes().type(m.items[egg].shape).family != FamilyGlobEgg)
	{
		statusBar()->showMessage(tr("Select a glob egg, or an item a glob egg put down."), 8000);
		return;
	}
	int count = 0;
	for (const MapItem &it : m.items)
		count += !it.deleted && it.source == MapItem::Glob && it.parent == egg;
	if (ask)
	{
		const auto answer = QMessageBox::question(this, tr("Break Apart the Glob Egg"),
			tr("<p>Glob egg %1 puts down glob %2: %n item(s), placed again whenever the Avatar comes near and taken "
				"away when the Avatar leaves. Breaking it apart deletes the egg and puts those items on the map as items of "
				"their own, which can then be moved, changed and deleted one by one.</p>"
				"<p>What changes in the game:</p><ul>"
				"<li>They stay loaded the whole time the map is, counting against the items a map can hold (about %3; "
				"this map would have %4).</li>"
				"<li>A few usecode routines treat glob items differently: GLOBSWAP and REGWIPER destroy or copy items "
				"that did not come from a glob, and mushrooms that came from one never hurt.</li>"
				"<li>Other glob eggs putting down the same glob are not changed.</li></ul>"
				"<p>It can be undone.</p>", nullptr, count)
				.arg(egg).arg(m.items[egg].quality).arg(World::mapItemLimit()).arg(world_->savedItemCount(map) - 1 + count),
			QMessageBox::Ok | QMessageBox::Cancel, QMessageBox::Ok);
		if (answer != QMessageBox::Ok)
			return;
	}
	const QVector<int> added = editor_->breakApartGlob(map, egg);
	if (!added.isEmpty())
		view_->setSelection(added, added.last());
}

void MainWindow::editSprite(int shape, int frame)
{
	if (!world_ || shape < 0)
		return;
	auto *dialog = new SpriteEditor(*world_, editor_, shape, frame, this);
	dialog->setAttribute(Qt::WA_DeleteOnClose);
	dialog->show();
}

void MainWindow::checkMod()
{
	// A scene's text being typed is part of the mod; one with a mistake in it is told by its own tab.
	if (world_)
		scenes_->finish();
	checkWindow_->show();
	checkWindow_->raise();
	checkWindow_->activateWindow();
	check_->run();
}

void MainWindow::showChanges()
{
	if (!world_ || !finishTyping(tr("Not compared")))
		return;
	changesWindow_->show();
	changesWindow_->raise();
	changesWindow_->activateWindow();
	changes_->run();
}

bool MainWindow::exportMod(const QString &path, const Mod::Info &info)
{
	if (!world_ || !finishTyping(tr("No mod was made")))
		return false;
	QString error;
	QApplication::setOverrideCursor(Qt::WaitCursor);
	const QByteArray mod = Mod::make(*world_, info, &error);
	QApplication::restoreOverrideCursor();
	QSaveFile f(path);
	if (!mod.isNull() && (!f.open(QIODevice::WriteOnly) || f.write(mod) != mod.size() || !f.commit()))
		error = tr("Could not write %1: %2").arg(path, f.errorString());
	if (!error.isEmpty())
	{
		QMessageBox::warning(this, tr("Export the Mod"), error);
		return false;
	}
	statusBar()->showMessage(tr("Wrote the mod to %1 (%2).").arg(path, QLocale().formattedDataSize(mod.size())), 8000);
	if (const QStringList other = Mod::withoutOriginal(*world_); !other.isEmpty())
		QMessageBox::information(this, tr("Export the Mod"), tr("The mod is written, without the changes in these files:\n\n%1\n\nThey are not "
			"as the game is sold, and there is no .orig beside them to compare with. Put the original beside each, named .orig, and export again.")
			.arg(other.join(QLatin1Char('\n'))));
	return true;
}

void MainWindow::askExportMod()
{
	if (!world_ || !finishTyping(tr("No mod was made")))
		return;
	QDialog dialog(this);
	dialog.setWindowTitle(tr("Export the Mod"));
	QSettings s;
	auto *name = new QLineEdit(s.value("mod/name").toString());
	auto *author = new QLineEdit(s.value("mod/author").toString());
	auto *about = new QPlainTextEdit(s.value("mod/about").toString());
	about->setTabChangesFocus(true);
	auto *said = new QLabel(tr("The file holds what differs from the original game (the .orig files), and whole only what the original "
		"has nothing of, as the names. Put it on another copy with Mod > Apply a Mod."));
	said->setWordWrap(true);
	auto *form = new QFormLayout;
	form->addRow(tr("&Name:"), name);
	form->addRow(tr("Au&thor:"), author);
	form->addRow(tr("A&bout it:"), about);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	auto *v = new QVBoxLayout(&dialog);
	v->addWidget(said);
	v->addLayout(form);
	const QString start = World::filePath(world_->dataDir(), QStringLiteral("SAVEGAME/U8SAVE.000"));
	if (QFileInfo(start) != QFileInfo(world_->saveSource()))
	{
		auto *other = new QLabel(tr("<b>Another saved game is open.</b> A mod has what new games start from (SAVEGAME/U8SAVE.000): "
			"the movable items, characters and flags changed in this saved game are not in it."));
		other->setWordWrap(true);
		v->addWidget(other);
	}
	v->addWidget(buttons);
	dialog.resize(520, 360);
	if (dialog.exec() != QDialog::Accepted)
		return;
	s.setValue("mod/name", name->text());
	s.setValue("mod/author", author->text());
	s.setValue("mod/about", about->toPlainText());
	QString file = name->text().trimmed();
	file.replace(QRegularExpression(QStringLiteral("[^\\w .-]+"), QRegularExpression::UseUnicodePropertiesOption), QStringLiteral("_"));
	const QString path = QFileDialog::getSaveFileName(this, tr("Export the Mod"), QDir(s.value("mod/folder", QDir::homePath()).toString())
		.filePath((file.isEmpty() ? QStringLiteral("mod") : file) + QStringLiteral(".u8mod")), tr("Mods (*.u8mod);;All files (*)"));
	if (path.isEmpty())
		return;
	s.setValue("mod/folder", QFileInfo(path).path());
	exportMod(path, {name->text().trimmed(), author->text().trimmed(), about->toPlainText().trimmed()});
}

void MainWindow::askApplyMod()
{
	if (!world_)
		return;
	const QStringList paths = QFileDialog::getOpenFileNames(this, tr("Apply a Mod"), QSettings().value("mod/folder", QDir::homePath()).toString(),
		tr("Mods (*.u8mod);;All files (*)"));
	if (paths.isEmpty())
		return;
	QSettings().setValue("mod/folder", QFileInfo(paths.first()).path());
	for (const QString &path : paths)
		if (!applyMod(path))
			return;
}

bool MainWindow::applyMod(const QString &path, bool ask)
{
	if (!world_ || !finishTyping(tr("The mod was not applied")))
		return false;
	const QString title = tr("Apply a Mod");
	QFile f(path);
	QString error;
	Mod::Info info;
	Mod::Applied made;
	World::Recovered work;
	if (!f.open(QIODevice::ReadOnly))
		error = tr("Could not read %1: %2").arg(path, f.errorString());
	else
	{
		const QByteArray mod = f.readAll();
		QApplication::setOverrideCursor(Qt::WaitCursor);
		if (Mod::read(mod, &info, &error) && Mod::apply(*world_, mod, &made, &error))
			world_->unsavedWork(&work, &error);
		QApplication::restoreOverrideCursor();
	}
	if (!error.isEmpty())
	{
		QMessageBox::warning(this, title, error);
		return false;
	}
	const QString name = info.name.isEmpty() ? QFileInfo(path).fileName() : info.name;
	if (!made.clashes.isEmpty())
	{
		QMessageBox box(QMessageBox::Warning, title, tr("%1 cannot be put on this copy of the game: %n thing(s) in the way. Nothing "
			"was changed.", nullptr, int(made.clashes.size())).arg(name), QMessageBox::Ok, this);
		box.setInformativeText(made.clashes.mid(0, 8).join(QLatin1Char('\n')));
		if (made.clashes.size() > 8)
			box.setDetailedText(made.clashes.join(QLatin1Char('\n')));
		box.exec();
		return false;
	}
	if (made.files.isEmpty())
	{
		if (ask)
			QMessageBox::information(this, title, tr("%1 is on this copy of the game already.").arg(name));
		return true;
	}
	if (ask)
	{
		QStringList files;
		for (auto i = made.files.cbegin(); i != made.files.cend(); ++i)
			files << QDir(world_->dataDir()).relativeFilePath(i.key());
		files.sort();
		QMessageBox box(QMessageBox::Question, title, info.author.isEmpty() ? tr("Apply %1?").arg(name) : tr("Apply %1, by %2?")
			.arg(name, info.author), QMessageBox::Cancel, this);
		box.setTextFormat(Qt::PlainText);
		box.setInformativeText((info.about.isEmpty() ? QString() : info.about + QStringLiteral("\n\n")) + tr("It changes %n thing(s) in "
			"%1. They are written when you save; to take them back, open the game "
			"again without saving. Undo does not go back past this.", nullptr, int(made.done.size())).arg(files.join(QStringLiteral(", "))));
		box.setDetailedText((made.done + (made.left.isEmpty() ? QStringList() : QStringList{QString(), tr("Left as it is:")} + made.left))
			.join(QLatin1Char('\n')));
		QPushButton *yes = box.addButton(tr("&Apply"), QMessageBox::AcceptRole);
		box.setDefaultButton(yes);
		box.exec();
		if (box.clickedButton() != yes)
			return false;
	}
	for (auto i = made.files.cbegin(); i != made.files.cend(); ++i)
	{
		work.files.insert(i.key(), i.value());
		// A file the world does not read (what new games start from, with another saved game open).
		if (!work.madeFrom.contains(i.key()))
			work.madeFrom.insert(i.key(), GameFiles::hashOf(i.key()));
	}
	const QString dir = world_->dataDir(), save = world_->saveSource();
	if (!loadWorld(dir, save, &error, &work))
	{
		QMessageBox::warning(this, title, error);
		return false;
	}
	keepWork();
	statusBar()->showMessage(tr("Applied %1. Save to write it to the game's files.").arg(name), 10000);
	return true;
}

void MainWindow::offerLink()
{
	live_->offer(portHome());
}

static void windowToFront(QWidget *w)
{
	w->setWindowState(w->windowState() & ~Qt::WindowMinimized);
	w->raise();
	w->activateWindow();
}

void MainWindow::gameJoined()
{
	if (!live_->connected() || !live_->joined() || !world_)
		return;
	windowToFront(this);
	statusBar()->showMessage(tr("Connected to the game being played."), 8000);
	const QString dir = live_->dataDir();
	if (dir.isEmpty() || QFileInfo(dir).canonicalFilePath() == QFileInfo(world_->dataDir()).canonicalFilePath())
		return;
	QMessageBox box(QMessageBox::Question, tr("U8 Editor"), tr("The game that joined plays from another folder than the one open here. "
		"Open that one?"), QMessageBox::NoButton, this);
	box.setInformativeText(tr("The game: %1\nOpen here: %2").arg(QDir::toNativeSeparators(dir), QDir::toNativeSeparators(world_->dataDir())));
	QPushButton *open = box.addButton(tr("&Open the Game's"), QMessageBox::AcceptRole);
	box.addButton(tr("&Leave It"), QMessageBox::RejectRole);
	box.setDefaultButton(open);
	box.exec();
	QString error;
	if (box.clickedButton() == open && askToSave(tr("opening another folder")) && !loadWorld(dir, QString(), &error))
		QMessageBox::warning(this, tr("U8 Editor"), error);
}

QString MainWindow::modsFolder()
{
	// Beside the programs, or where the source has them.
	const QDir here(QCoreApplication::applicationDirPath());
	for (const char *place : {"mods", "../mods", "../../../mods", "../../ultima8-portable/editor/mods"})
		if (const QDir d(here.filePath(QLatin1String(place))); !d.entryList({"*.u8mod"}, QDir::Files).isEmpty())
			return QDir::cleanPath(d.absolutePath());
	return QString();
}

void MainWindow::showMods()
{
	if (!world_)
		return;
	windowToFront(this);
	if (ModList *open = findChild<ModList *>())		// asked again from the game
		return windowToFront(open);
	const QString folder = modsFolder();
	if (folder.isEmpty())
	{
		QMessageBox::information(this, tr("Mods"), tr("There is no folder with mods beside the editor. Mod > Apply a Mod takes one from anywhere."));
		return;
	}
	if (!finishTyping(tr("The mods are not shown")))
		return;
	QApplication::setOverrideCursor(Qt::WaitCursor);
	ModList list(*world_, folder, this);
	QApplication::restoreOverrideCursor();
	if (list.exec() != QDialog::Accepted)
		return;
	const QStringList chosen = list.chosen();
	for (const QString &path : chosen)
		if (!applyMod(path, false))
			return;
	QMessageBox box(QMessageBox::Question, tr("Mods"), tr("%n mod(s) put on. Save to the game's files now?", nullptr, int(chosen.size())),
		QMessageBox::NoButton, this);
	box.setInformativeText(tr("Then start the game again and begin a new game: a saved game remembers places in the scripts, which most mods "
		"change. The files as they were are kept beside the new ones, with .orig after their names."));
	QPushButton *yes = box.addButton(tr("&Save"), QMessageBox::AcceptRole);
	box.addButton(tr("&Not Yet"), QMessageBox::RejectRole);
	box.setDefaultButton(yes);
	box.exec();
	if (box.clickedButton() == yes)
		save();
}

void MainWindow::showSearch(const QString &query)
{
	searchWindow_->show();
	searchWindow_->raise();
	searchWindow_->activateWindow();
	if (!query.isEmpty())
		search_->run(query);
	else
		search_->focusQuery();
}

bool MainWindow::askToSave(const QString &before)
{
	takeInField();
	// An open Sprite window asks about its own frames.
	for (SpriteEditor *s : findChildren<SpriteEditor *>())
		if (s->isVisible() && !s->close())
			return false;
	if (world_ && usecodeView_->sourceChanged())
	{
		const auto typed = QMessageBox::question(this, tr("U8 Editor"),
			tr("The usecode text of class %1 was changed and not applied. Apply it before %2?")
				.arg(usecodeView_->source()->currentClass()).arg(before),
			QMessageBox::Apply | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Apply);
		if (typed == QMessageBox::Discard)
			usecodeView_->source()->revert();
		else if (typed != QMessageBox::Apply || !usecodeView_->source()->apply())
		{
			tabs_->setCurrentWidget(usecodeView_);
			return false;
		}
	}
	// A text being typed in a scene is not in the usecode until it is left.
	if (world_ && !scenes_->finish())
	{
		tabs_->setCurrentWidget(scenes_);
		if (QMessageBox::question(this, tr("U8 Editor"), tr("A scene has something to put right, so its last changes are not "
			"in the usecode. Go on before %1 without them?").arg(before), QMessageBox::Discard | QMessageBox::Cancel,
			QMessageBox::Cancel) != QMessageBox::Discard)
			return false;
		scenes_->discard();
	}
	if (!world_ || !world_->dirty())
		return true;
	const auto answer = QMessageBox::question(this, tr("U8 Editor"),
		tr("Save the changes before %1?\n\nThese files will be written: %2").arg(before, world_->pendingFiles().join(", ")),
		QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
	if (answer == QMessageBox::Cancel)
		return false;
	if (answer == QMessageBox::Save)
		return save();
	return true;
}

void MainWindow::closeEvent(QCloseEvent *e)
{
	if (!askToSave(tr("closing")))
	{
		e->ignore();
		return;
	}
	QSettings s;
	s.setValue("window/geometry", saveGeometry());
	tabs_->setCurrentWidget(view_);	// the layout kept is the map's
	s.setValue("window/layout", saveState());
	s.setValue("searchWindow/geometry", searchWindow_->saveGeometry());
	keepSoon_->stop();
	recovery_.clear();
	e->accept();
}

void MainWindow::buildDocks()
{
	maps_ = new QTreeWidget;
	maps_->setColumnCount(5);
	maps_->setHeaderLabels({tr("Map"), tr("Name"), tr("Items"), tr("Exits"), tr("People")});
	maps_->setRootIsDecorated(false);
	maps_->setAlternatingRowColors(true);
	maps_->setSortingEnabled(false);
	maps_->header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
	maps_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
	maps_->setToolTip(tr("Double-click a name, or press F2, to name the map. Right-click for a new map"));
	maps_->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(maps_, &QTreeWidget::customContextMenuRequested, this, [this](const QPoint &at) {
		QMenu menu;
		menu.addAction(tr("New Map..."), this, [this] { askNewMap(); });
		menu.exec(maps_->viewport()->mapToGlobal(at));
	});
	connect(maps_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *it) {
		if (it && !fillingList_)
			openMap(it->data(MapColumn, Qt::UserRole).toInt());
	});
	connect(maps_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *it, int column) {
		if (fillingList_ || column != NameColumn)
			return;
		const int map = it->data(MapColumn, Qt::UserRole).toInt();
		editor_->nameMap(map, it->text(NameColumn));
	});
	auto *mapsDock = new QDockWidget(tr("Maps"), this);
	mapsDock->setObjectName("maps");
	mapsDock->setWidget(maps_);
	addDockWidget(Qt::LeftDockWidgetArea, mapsDock);

	minimap_ = new Minimap(view_);
	auto *miniDock = new QDockWidget(tr("Minimap"), this);
	miniDock->setObjectName("minimap");
	miniDock->setWidget(minimap_);
	addDockWidget(Qt::LeftDockWidgetArea, miniDock);

	shapes_ = new ShapeBrowser;
	shapesDock_ = new QDockWidget(tr("Shapes"), this);
	shapesDock_->setObjectName("shapes");
	shapesDock_->setWidget(shapes_);

	// The open map's items, as a list to filter, beside Shapes.
	itemList_ = new ItemList;
	itemsDock_ = new QDockWidget(tr("Items"), this);
	itemsDock_->setObjectName("items");
	itemsDock_->setWidget(itemList_);
	connect(itemList_, &ItemList::itemChosen, this, [this](int item) {
		if (item >= 0)
			goToShown(view_->mapNumber(), item);
	});

	// Searching every map is a window of its own.
	search_ = new SearchPanel;
	searchWindow_ = new QWidget(this, Qt::Window);
	searchWindow_->setWindowTitle(tr("Search the Game"));
	auto *searchLayout = new QVBoxLayout(searchWindow_);
	searchLayout->setContentsMargins(0, 0, 0, 0);
	searchLayout->addWidget(search_);
	searchWindow_->resize(720, 520);
	searchWindow_->restoreGeometry(QSettings().value("searchWindow/geometry").toByteArray());

	// And what is wrong with the mod.
	check_ = new CheckView;
	checkWindow_ = new QWidget(this, Qt::Window);
	checkWindow_->setWindowTitle(tr("Check the Mod"));
	auto *checkLayout = new QVBoxLayout(checkWindow_);
	checkLayout->setContentsMargins(0, 0, 0, 0);
	checkLayout->addWidget(check_);
	checkWindow_->resize(860, 480);
	connect(check_, &CheckView::chosen, this, [this](const Problem &p) {
		if (p.scene)
		{
			tabs_->setCurrentWidget(scenes_);
			scenes_->showScene(p.classId);
		}
		else if (p.item >= 0 && p.map >= 0 && p.item < int(world_->map(p.map).items.size()))
			goToItem(p.map, p.item, true);
		else if (!p.voice.isEmpty())
		{
			tabs_->setCurrentWidget(voices_);
			voices_->showVoice(p.voice, p.said);
		}
		else if (p.glob >= 0)
			editGlob(p.glob);
		else if (p.classId >= 0)
		{
			tabs_->setCurrentWidget(usecodeView_);
			usecodeView_->showClass(p.classId);
		}
		else if (p.map >= 0)
			openMap(p.map);
	});

	// And what it changes.
	changes_ = new ChangesView;
	changesWindow_ = new QWidget(this, Qt::Window);
	changesWindow_->setWindowTitle(tr("What Changed"));
	auto *changesLayout = new QVBoxLayout(changesWindow_);
	changesLayout->setContentsMargins(0, 0, 0, 0);
	changesLayout->addWidget(changes_);
	changesWindow_->resize(860, 560);
	connect(changes_, &ChangesView::exportWanted, this, [this] { askExportMod(); });
	connect(changes_, &ChangesView::chosen, this, [this](const Change &c) {
		if (c.map >= 0 && c.item >= 0 && c.item < int(world_->map(c.map).items.size()) && !world_->map(c.map).items[c.item].deleted)
			goToItem(c.map, c.item, true);
		else if (c.map >= 0)
		{
			openMap(c.map);
			if (c.placed)
				view_->centerOn(MapRender::toScreen(c.x, c.y, c.z));
			tabs_->setCurrentIndex(0);
		}
		else if (!c.voice.isEmpty())
		{
			tabs_->setCurrentWidget(voices_);
			voices_->showVoice(c.voice, c.said);
		}
		else if (c.glob >= 0)
			editGlob(c.glob);
		else if (c.classId >= 0)
		{
			tabs_->setCurrentWidget(usecodeView_);
			usecodeView_->showClass(c.classId);
		}
		else if (c.shape >= 0)
			shapes_->showShape(c.shape, 0);
		else if (c.flag >= 0)
		{
			tabs_->setCurrentWidget(flags_);
			flags_->showFlag(c.flag);
		}
		else if (c.table)
			tabs_->setCurrentWidget(gameData_);
	});

	// The globs as pictures, too: beside the map while one is picked or painted with.
	globPicker_ = new GlobPicker;
	globsDock_ = new QDockWidget(tr("Globs"), this);
	globsDock_->setObjectName("globs");
	globsDock_->setWidget(globPicker_);
	connect(globsDock_, &QDockWidget::visibilityChanged, this, [this] {
		if (globsDock_->isHidden() && view_->painting() && tabs_->currentWidget() == view_)
			view_->stopPlacing();
	});

	details_ = new QDockWidget(tr("Item"), this);
	details_->setObjectName("item");
	details_->setWidget(panel_);
	resetLayout();
}

// Maps and the minimap at the left; at the right one panel, with the item, the shapes and the items as tabs.
// Puts a panel in front of those it shares its place with. raise() alone does nothing for one that is the last of the
// window's children already, whichever tab is shown.
void MainWindow::toFront(QDockWidget *dock)
{
	for (QDockWidget *d : tabifiedDockWidgets(dock))
		d->raise();
	dock->raise();
	front_ = dock;
}

void MainWindow::resetLayout()
{
	QDockWidget *maps = findChild<QDockWidget *>("maps"), *mini = findChild<QDockWidget *>("minimap");
	const QList<QDockWidget *> right = {details_, shapesDock_, itemsDock_, globsDock_};
	for (QDockWidget *d : QList<QDockWidget *>{maps, mini} + right)
	{
		d->setFloating(false);
		removeDockWidget(d);
	}
	addDockWidget(Qt::LeftDockWidgetArea, maps);
	addDockWidget(Qt::LeftDockWidgetArea, mini);
	for (QDockWidget *d : right)
	{
		addDockWidget(Qt::RightDockWidgetArea, d);
		if (d != details_)
			tabifyDockWidget(details_, d);
	}
	setTabPosition(Qt::RightDockWidgetArea, QTabWidget::North);
	for (QDockWidget *d : QList<QDockWidget *>{maps, mini} + right)
		d->setVisible(d != globsDock_);
	toFront(shapesDock_);
	// Before the window is shown its tabs are not there yet, and the first would be in front.
	QTimer::singleShot(0, this, [this] {
		if (front_ && !front_->isHidden())
			toFront(front_);
	});
	resizeDocks({maps, details_}, {250, 330}, Qt::Horizontal);
}

// A panel of the map, shown and in front of those it shares its place with.
void MainWindow::showPanel(QDockWidget *panel)
{
	panel->show();
	toFront(panel);
}

// The side panels belong to the map; the globs' page has the shapes beside it, to put them down.
void MainWindow::showPanels()
{
	const QList<QDockWidget *> all = findChildren<QDockWidget *>();
	QWidget *now = tabs_->currentWidget();
	if (panelsShown_ && now != view_)
	{
		mapPanels_.clear();
		mapFront_ = nullptr;
		for (QDockWidget *d : all)
			if (!d->isHidden())
			{
				mapPanels_ << d;
				if (d->parentWidget() == this && !d->isFloating() && !d->visibleRegion().isEmpty() && dockWidgetArea(d) == Qt::RightDockWidgetArea)
					mapFront_ = d;
			}
		panelsShown_ = false;
	}
	// Where the shapes and the globs' pictures are.
	auto put = [](QWidget *w, QWidget *page, QDockWidget *dock, bool onPage) {
		if (onPage && w->parentWidget() != page)
		{
			page->layout()->addWidget(w);
			w->show();
		}
		else if (!onPage && dock->widget() != w)
		{
			dock->setWidget(w);
			w->show();
		}
	};
	put(shapes_, shapesPage_, shapesDock_, now == shapesPage_);
	put(globPicker_, globPage_->widget(0), globsDock_, now == globPage_);
	if (now == view_)
	{
		if (!panelsShown_)
		{
			for (QDockWidget *d : all)
				d->setVisible(mapPanels_.contains(d));
			if (mapFront_)
				toFront(mapFront_);
		}
		panelsShown_ = true;
		return;
	}
	for (QDockWidget *d : all)
		d->setVisible(d == shapesDock_ && now == globPage_);
	if (now == globPage_ && globEditor_->glob() > 0)
		globPicker_->showGlob(globEditor_->glob());
}

// A menu entry; QMenu::addAction's own overloads for this changed between Qt 6 versions.
static QAction *entry(QMenu *menu, const QString &text, QObject *context, std::function<void()> fn,
	const QKeySequence &key = QKeySequence())
{
	QAction *a = menu->addAction(text);
	a->setShortcut(key);
	QObject::connect(a, &QAction::triggered, context, [fn] { fn(); });
	return a;
}

void MainWindow::buildMenus()
{
	QMenu *file = menuBar()->addMenu(tr("&File"));
	entry(file, tr("Open &Game Folder..."), this, [this] { chooseDataDir(); }, QKeySequence::Open);
	entry(file, tr("Make a &Working Copy..."), this, [this] { askWorkingCopy(); });
	entry(file, tr("Open Saved &Game..."), this, [this] { chooseSave(); });
	entry(file, tr("Open the Game in &Progress (GAMEDAT)"), this, [this] {
		if (!world_ || !askToSave(tr("loading another game")))
			return;
		const QString gamedat = QDir(world_->dataDir()).filePath("GAMEDAT");
		QString error;
		if (!QFile::exists(QDir(gamedat).filePath("NONFIXED.DAT")))
			QMessageBox::information(this, tr("U8 Editor"), tr("The game folder has no game in progress."));
		else if (!loadWorld(world_->dataDir(), gamedat, &error))
			QMessageBox::warning(this, tr("U8 Editor"), error);
	});
	entry(file, tr("Use the Game's Starting State"), this, [this] {
		if (!askToSave(tr("loading another game")))
			return;
		QString error;
		if (!loadWorld(world_ ? world_->dataDir() : QString(), QString(), &error))
			QMessageBox::warning(this, tr("U8 Editor"), error);
	});
	file->addSeparator();
	QAction *saveAction = entry(file, tr("&Save"), this, [this] { save(); }, QKeySequence::Save);
	file->addSeparator();
	entry(file, tr("E&xport Names..."), this, [this] { exportNames(); });
	entry(file, tr("I&mport Names..."), this, [this] { importNames(); });
	entry(file, tr("Export View as Image..."), this, [this] { exportView(); });
	file->addSeparator();
	entry(file, tr("&Quit"), this, [this] { close(); }, QKeySequence::Quit);

	QMenu *edit = menuBar()->addMenu(tr("&Edit"));
	QAction *undo = undoGroup_->createUndoAction(this, tr("&Undo"));
	undo->setShortcut(QKeySequence::Undo);
	QAction *redo = undoGroup_->createRedoAction(this, tr("&Redo"));
	redo->setShortcut(QKeySequence::Redo);
	// On the toolbar only the word: what is undone can be long, and pushed the last buttons out of the
	// window. The tooltip has it whole.
	undo->setIconText(tr("Undo"));
	redo->setIconText(tr("Redo"));
	edit->addAction(undo);
	edit->addAction(redo);
	edit->addSeparator();
	clipActions_ = {entry(edit, tr("Cu&t"), this, [this] { copyItems(true); }, QKeySequence::Cut),
		entry(edit, tr("&Copy"), this, [this] { copyItems(false); }, QKeySequence::Copy),
		entry(edit, tr("&Paste"), this, [this] { pasteItems(false); }, QKeySequence::Paste),
		entry(edit, tr("Paste &Where It Was Copied"), this, [this] { pasteItems(true); }, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_V))};
	auto front = [this] {
		for (QAction *a : clipActions_)
			a->setEnabled(tabs_->currentWidget() == view_);
	};
	connect(tabs_, &Workspaces::currentChanged, this, front);
	front();
	edit->addSeparator();
	entry(edit, tr("Place the Shape"), this, [this] {
		if (shapes_->shape() >= 0)
			placeShape(shapes_->shape(), shapes_->frame());
	}, QKeySequence(Qt::Key_P));
	entry(edit, tr("Pick the Selected Item's Shape"), this, [this] {
		if (tabs_->currentWidget() == globPage_)
		{
			if (const GlobCanvas *c = globEditor_->canvas(); !c->selection().isEmpty())
				shapes_->showShape(c->items()[c->selection().last()].shape, c->items()[c->selection().last()].frame);
			return;
		}
		if (view_->selected() >= 0)
		{
			const MapItem &it = world_->map(view_->mapNumber()).items[view_->selected()];
			shapes_->showShape(it.shape, it.frame);
		}
	}, QKeySequence(Qt::Key_I));
	edit->addSeparator();
	entry(edit, tr("&Find on This Map..."), this, [this] {
		itemsDock_->show();
		toFront(itemsDock_);
		itemList_->focusFilter();
	}, QKeySequence::Find);
	entry(edit, tr("&Search the Game..."), this, [this] { showSearch(); }, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F));

	QMenu *mapMenu = menuBar()->addMenu(tr("&Map"));
	entry(mapMenu, tr("&New Map..."), this, [this] { askNewMap(); });
	entry(mapMenu, tr("I&mport a Map..."), this, [this] { askImportMap(); });
	mapMenu->addSeparator();
	entry(mapMenu, tr("&Globs..."), this, [this] { showGlobs(); }, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_G));
	entry(mapMenu, tr("New G&lob..."), this, [this] { editGlob(-1); });
	entry(mapMenu, tr("&Break Apart the Glob Egg..."), this, [this] { breakApartGlob(); });
	entry(mapMenu, tr("&Make Globs from the Selection..."), this, [this] { makeGlobs(); });
	mapMenu->addSeparator();
	entry(mapMenu, tr("Add a &Character..."), this, [this] { askCharacter(); });
	entry(mapMenu, tr("&Copy a Character..."), this, [this] { copyCharacter(); });
	entry(mapMenu, tr("C&onversation..."), this, [this] { editTalk(); });
	entry(mapMenu, tr("&Take the Character Away"), this, [this] { takeCharacterAway(); });
	entry(mapMenu, tr("The A&vatar..."), this, [this] { editAvatar(); });
	entry(mapMenu, tr("&Start the Game Here"), this, [this] { askStartHere(); });
	entry(mapMenu, tr("&Empty the World..."), this, [this] { askEmptyWorld(); });
	mapMenu->addSeparator();
	entry(mapMenu, tr("Shape &Properties..."), this, [this] {
		if (view_->selected() >= 0 && view_->mapNumber() >= 0)
		{
			const MapItem &it = world_->map(view_->mapNumber()).items[view_->selected()];
			editShapeProperties(it.shape, it.frame);
		}
		else if (shapes_->shape() >= 0)
			editShapeProperties(shapes_->shape(), shapes_->frame());
	});
	entry(mapMenu, tr("Shape &Sprite..."), this, [this] {
		if (view_->selected() >= 0 && view_->mapNumber() >= 0)
		{
			const MapItem &it = world_->map(view_->mapNumber()).items[view_->selected()];
			editSprite(it.shape, it.frame);
		}
		else if (shapes_->shape() >= 0)
			editSprite(shapes_->shape(), shapes_->frame());
	});

	QMenu *viewMenu = menuBar()->addMenu(tr("&View"));
	QMenu *mod = menuBar()->addMenu(tr("M&od"));
	entry(mod, tr("&Check the Mod..."), this, [this] { checkMod(); }, QKeySequence(Qt::CTRL | Qt::Key_K));
	entry(mod, tr("&What Changed..."), this, [this] { showChanges(); });
	entry(mod, tr("&Export the Mod..."), this, [this] { askExportMod(); });
	entry(mod, tr("&Apply a Mod..."), this, [this] { askApplyMod(); });
	entry(mod, tr("Mods That Come &with It..."), this, [this] { showMods(); });
	entry(mod, tr("Apply a &Translation..."), this, [this] { applyTranslation(); });

	QMenu *play = menuBar()->addMenu(tr("&Play"));
	QAction *playAction = entry(play, tr("&Start, or Start Again, with What Was Saved"), this, [this] { testInPort(); }, QKeySequence(Qt::Key_F5));
	entry(play, tr("&Play from Here"), this, [this] {
		int x, y, z;
		if (view_->standingAt(x, y, z))
			playFrom(view_->mapNumber(), x, y, std::min(z, 249));
		else
			statusBar()->showMessage(tr("Select an item, or point at a place on the map: the Avatar is put there."), 8000);
	}, QKeySequence(Qt::SHIFT | Qt::Key_F5));
	play->addSeparator();
	auto check = [&](const QString &text, const QString &setting) {
		QAction *a = play->addAction(text);
		a->setCheckable(true);
		a->setChecked(QSettings().value(setting, true).toBool());
		connect(a, &QAction::toggled, this, [setting](bool on) { QSettings().setValue(setting, on); });
		return a;
	};
	follow_ = check(tr("&Follow the Avatar"), "live/follow");
	follow_->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_A));
	connect(follow_, &QAction::toggled, this, [this] {
		followed_ = QPoint(-1, -1);
		followedMap_ = -1;
		followPaused_ = false;
		liveMoved();
	});
	showState_ = check(tr("Show What &Changed in the Game"), "live/state");
	live_->wantState(showState_->isChecked());
	connect(showState_, &QAction::toggled, live_, &LiveLink::wantState);
	play->addSeparator();
	play->addAction(usecodeView_->scripts()->pauseAction());
	for (auto s : {ScriptsView::Into, ScriptsView::Over, ScriptsView::Out})
		play->addAction(usecodeView_->scripts()->stepAction(s));
	play->addAction(usecodeView_->breakAction());
	entry(play, tr("Clear All Brea&kpoints"), this, [this] { usecodeView_->clearBreaks(); });
	play->addSeparator();
	entry(play, tr("Open the Running Game's &Last Save"), this, [this] { openLastSave(); });

	entry(play, tr("Choose the Port &Program..."), this, [this] {
		const QString path = QFileDialog::getOpenFileName(this, tr("The port (Ultima8)"),
			QSettings().value("portProgram").toString());
		if (!path.isEmpty())
			QSettings().setValue("portProgram", path);
	});

	QToolBar *bar = addToolBar(tr("Tools"));
	bar->setObjectName("layers");
	bar->addAction(saveAction);
	bar->addAction(undo);
	bar->addAction(redo);
	playAction->setIconText(tr("Play"));
	bar->addAction(playAction);
	bar->addSeparator();
	// What the map shows: a button here, and a menu of View.
	auto *layers = new StayMenu(tr("Sho&w"), this);
	layers->setToolTipsVisible(true);
	auto toggle = [&](const QString &text, bool on, const QString &tip) {
		QAction *a = new QAction(text, this);
		a->setCheckable(true);
		a->setChecked(on);
		a->setToolTip(tip);
		connect(a, &QAction::toggled, this, &MainWindow::applyOptions);
		layers->addAction(a);
		return a;
	};
	const LayerOptions d;
	fixed_ = toggle(tr("Fixed"), d.fixed, tr("Items from FIXED.DAT: the land, walls and buildings"));
	globs_ = toggle(tr("Globs"), d.globs, tr("Items that glob eggs stand for (GLOB.FLX): floors and scenery"));
	nonFixed_ = toggle(tr("Movable"), d.nonFixed, tr("Items from the saved game's NONFIXED.DAT"));
	npcs_ = toggle(tr("NPCs"), d.npcs, tr("Characters and what they carry"));
	layers->addSeparator();
	eggs_ = toggle(tr("Eggs"), true, tr("Eggs and the other shapes only the game's editor shows"));
	ranges_ = toggle(tr("Egg Ranges"), d.eggRanges, tr("Where each egg hatches"));
	labels_ = toggle(tr("Labels"), d.labels, tr("What each egg does, when zoomed in"));
	invisible_ = toggle(tr("Invisible"), d.invisible, tr("Items with the invisible flag, drawn faintly"));
	heights_ = toggle(tr("Heights"), d.heights, tr("The bottom (blue) and top (orange) of the selected items and the one "
		"under the pointer, with their heights (H)"));
	heights_->setShortcut(QKeySequence(Qt::Key_H));
	collision_ = toggle(tr("Collision"), d.collision, tr("Each item as the box the game moves and collides with (its "
		"TYPEFLAG.DAT size), not its picture: solid items orange, the rest blue and faint, what can be stood on "
		"with a green top (C)"));
	collision_->setShortcut(QKeySequence(Qt::Key_C));
	globBorders_ = toggle(tr("Glob Borders"), d.globBorders, tr("A border around every glob egg and the items it puts "
		"down, with a dot where the egg is; the same glob has the same color (G)"));
	globBorders_->setShortcut(QKeySequence(Qt::Key_G));
	playerView_ = toggle(tr("Player's View"), d.playerView, tr("What the player sees standing at the selected item, or "
		"at the pointer when nothing is selected: the screen in white, and in orange the area the game runs around it, "
		"where glob eggs are put down and items move (V)"));
	playerView_->setShortcut(QKeySequence(Qt::Key_V));
	bar->addWidget(new QLabel(tr(" Roof below ")));
	roof_ = new QSpinBox;
	roof_->setRange(0, 255);
	roof_->setValue(255);
	roof_->setSpecialValueText(tr("none"));
	roof_->setToolTip(tr("Hide what is at or above this height, as the game does inside a building.\n"
		"255 shows everything; try 40 or so inside houses."));
	connect(roof_, &QSpinBox::valueChanged, this, &MainWindow::applyOptions);
	bar->addWidget(roof_);
	bar->addWidget(new QLabel(tr("  Snap ")));
	snap_ = new QComboBox;
	for (int s : {1, 2, 8, 16, 32, 64, 128, 256})
		snap_->addItem(s == 1 ? tr("off") : QString::number(s), s);
	snap_->setToolTip(tr("Moves and placing go in steps of this many world units (a floor tile is 128 or 256)"));
	connect(snap_, &QComboBox::currentIndexChanged, this, [this] {
		view_->setSnap(snap_->currentData().toInt());
		globEditor_->canvas()->setSnap(snap_->currentData().toInt());
		QSettings().setValue("snap", snap_->currentData().toInt());
	});
	snap_->setCurrentIndex(std::max(0, snap_->findData(QSettings().value("snap", 32).toInt())));
	view_->setSnap(snap_->currentData().toInt());
	globEditor_->canvas()->setSnap(snap_->currentData().toInt());
	bar->addWidget(snap_);

	auto *show = new QToolButton;
	show->setText(tr("Show"));
	show->setToolTip(tr("What the map shows and how: layers, eggs, boxes, opacity and the X-ray"));
	show->setMenu(layers);
	show->setPopupMode(QToolButton::InstantPopup);
	bar->addSeparator();
	bar->addWidget(show);

	// A menu of one slider for each layer (fixed, movable, globs, NPCs), as a toolbar button; the
	// values are kept in the settings under key.
	auto layerSliders = [this](const QString &title, const QString &tip, QSlider **out,
		const QString &key, int initial, const QString &resetText, int resetValue) {
		auto *menu = new QMenu(title, this);
		auto *box = new QWidget;
		auto *form = new QFormLayout(box);
		const QString layerNames[4] = {tr("Fixed"), tr("Movable"), tr("Globs"), tr("NPCs")};
		for (int i = 0; i < 4; i++)
		{
			out[i] = new QSlider(Qt::Horizontal);
			out[i]->setRange(0, 100);
			out[i]->setValue(key.isEmpty() ? initial : QSettings().value(QStringLiteral("%1%2").arg(key).arg(i), initial).toInt());
			out[i]->setMinimumWidth(160);
			connect(out[i], &QSlider::valueChanged, this, &MainWindow::applyOptions);
			form->addRow(layerNames[i], out[i]);
		}
		auto *reset = new QPushButton(resetText);
		connect(reset, &QPushButton::clicked, this, [out, resetValue] {
			for (int i = 0; i < 4; i++)
				out[i]->setValue(resetValue);
		});
		form->addRow(reset);
		auto *action = new QWidgetAction(this);
		action->setDefaultWidget(box);
		menu->addAction(action);
		menu->menuAction()->setToolTip(tip);
		return menu;
	};

	// How opaque each layer is drawn.
	layers->addSeparator();
	layers->addMenu(layerSliders(tr("Layer &Opacity"), tr("How opaque each layer is drawn, to see through walls and roofs"),
		opacity_, QString(), 100, tr("All Opaque"), 100));

	// Seeing through around the pointer.
	xray_ = new QAction(tr("X-ray"), this);
	xray_->setCheckable(true);
	xray_->setShortcut(QKeySequence(Qt::Key_X));
	xray_->setToolTip(tr("See through around the pointer: what is at or above the height is faded (X)"));
	connect(xray_, &QAction::toggled, this, &MainWindow::applyOptions);
	layers->addAction(xray_);
	xrayHeight_ = new QSpinBox;
	xrayHeight_->setRange(0, 255);
	xrayHeight_->setValue(QSettings().value("xray/height", 24).toInt());
	xrayHeight_->setToolTip(tr("Items at or above this height are faded inside the circle (a storey is about 40)"));
	connect(xrayHeight_, &QSpinBox::valueChanged, this, &MainWindow::applyOptions);
	xrayRadius_ = new QSpinBox;
	xrayRadius_->setRange(16, 1024);
	xrayRadius_->setSingleStep(16);
	xrayRadius_->setValue(QSettings().value("xray/radius", 128).toInt());
	xrayRadius_->setToolTip(tr("The circle's radius, in screen pixels of the map"));
	connect(xrayRadius_, &QSpinBox::valueChanged, this, &MainWindow::applyOptions);
	auto *circle = new QWidget;
	auto *circleForm = new QFormLayout(circle);
	circleForm->addRow(tr("From this height up"), xrayHeight_);
	circleForm->addRow(tr("Radius"), xrayRadius_);
	auto *circleAction = new QWidgetAction(this);
	circleAction->setDefaultWidget(circle);
	// How much of each layer still shows inside the circle.
	QMenu *fade = layerSliders(tr("X-ray &Settings"),
		tr("How much of each layer still shows inside the circle, above the height; at the left it is left out"),
		xrayOpacity_, QStringLiteral("xray/opacity"), 15, tr("All Left Out"), 0);
	fade->insertAction(fade->actions().first(), circleAction);
	layers->addMenu(fade);

	entry(viewMenu, tr("Zoom &In"), this, [this] { view_->zoomBy(1.25); }, QKeySequence::ZoomIn);
	entry(viewMenu, tr("Zoom &Out"), this, [this] { view_->zoomBy(0.8); }, QKeySequence::ZoomOut);
	entry(viewMenu, tr("&Actual Size"), this, [this] { view_->setZoom(1); }, QKeySequence(Qt::CTRL | Qt::Key_1));
	entry(viewMenu, tr("&Whole Map"), this, [this] { view_->fitMap(); }, QKeySequence(Qt::CTRL | Qt::Key_0));
	viewMenu->addSeparator();
	entry(viewMenu, tr("Item &Details"), this, [this] {
		details_->show();
		toFront(details_);
	}, QKeySequence(Qt::CTRL | Qt::Key_I));
	entry(viewMenu, tr("&Reset the Layout"), this, [this] {
		tabs_->setCurrentWidget(view_);
		resetLayout();
	});
	viewMenu->addMenu(layers);
	viewMenu->addSeparator();
	entry(viewMenu, tr("Map &Links"), this, [this] { tabs_->setCurrentWidget(graph_); }, QKeySequence(Qt::CTRL | Qt::Key_T));
	entry(viewMenu, tr("S&tatistics"), this, [this] { tabs_->setCurrentWidget(gameData_); }, QKeySequence(Qt::CTRL | Qt::Key_G));
	entry(viewMenu, tr("&Flags"), this, [this] { tabs_->setCurrentWidget(flags_); }, QKeySequence(Qt::CTRL | Qt::Key_L));
	entry(viewMenu, tr("&Scenes"), this, [this] { tabs_->setCurrentWidget(scenes_); }, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S));
	entry(viewMenu, tr("&Voices"), this, [this] { tabs_->setCurrentWidget(voices_); }, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_O));
	entry(viewMenu, tr("Fil&ms"), this, [this] { tabs_->setCurrentWidget(films_); }, QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_I));
	entry(viewMenu, tr("Te&xts"), this, [this] { tabs_->setCurrentWidget(texts_); });
	entry(viewMenu, tr("C&redits and Quotes"), this, [this] { tabs_->setCurrentWidget(rolls_); });
	entry(viewMenu, tr("Animatio&ns"), this, [this] { tabs_->setCurrentWidget(anims_); });
	entry(viewMenu, tr("Interface &Pictures"), this, [this] { tabs_->setCurrentWidget(art_); });
	entry(viewMenu, tr("Colou&rs"), this, [this] { tabs_->setCurrentWidget(colours_); });
	entry(viewMenu, tr("T&unes"), this, [this] { tabs_->setCurrentWidget(tunes_); });
	entry(viewMenu, tr("Sound &Effects"), this, [this] { tabs_->setCurrentWidget(effects_); });
	entry(viewMenu, tr("Open Glo&b"), this, [this] {
		if (const int egg = selectedGlobEgg(); egg >= 0)
			editGlob(world_->map(view_->mapNumber()).items[egg].quality);
		else
			tabs_->setCurrentWidget(globPage_);
	}, QKeySequence(Qt::CTRL | Qt::Key_E));
	entry(viewMenu, tr("&Usecode"), this, [this] { tabs_->setCurrentWidget(usecodeView_); }, QKeySequence(Qt::CTRL | Qt::Key_U));
	viewMenu->addSeparator();
	fullNames_ = viewMenu->addAction(tr("F&ull Names"));
	fullNames_->setCheckable(true);
	fullNames_->setChecked(Names::fullNames());
	fullNames_->setToolTip(tr("Items go by the names they have once the story has got far enough, not by what the "
		"saved game's flags make them say (a person not met yet is still named)"));
	connect(fullNames_, &QAction::toggled, this, [this](bool on) {
		Names::setFullNames(on);
		namesChanged();
	});
	viewMenu->addSeparator();
	for (QDockWidget *d : findChildren<QDockWidget *>())
		if (d != globsDock_)
			viewMenu->addAction(d->toggleViewAction());

	QMenu *help = menuBar()->addMenu(tr("&Help"));
	entry(help, tr("&Manual"), this, [this] { showManual(QString()); }, QKeySequence::HelpContents);
	entry(help, tr("Manual: &Keys and Mouse"), this, [this] { showManual(QStringLiteral("keys")); });
	entry(help, tr("Manual: &Fields and What They Mean"), this, [this] { showManual(QStringLiteral("fields")); });
	help->addSeparator();
	entry(help, tr("&About"), this, [this] {
		QMessageBox::about(this, tr("U8 Editor"),
			tr("<p><b>U8 Editor</b>: an editor for Ultima VIII's world.</p>"
				"<p>Drag to move the view, wheel to zoom, click an item for its details and to change it. "
				"Drag the selected item to move it. Pick a shape in Shapes and click on the map to place it.</p>"
				"<p>Saving writes STATIC/FIXED.DAT, the saved game and U8.EXE, keeping each original as .orig "
				"the first time. Test in the Port starts a new game from what was saved.</p>"
				"<p>The formats are read and written as the game does; see the decompiled sources in game/item "
				"and game/u8.</p>"));
	});
	applyOptions();
}

void MainWindow::showManual(const QString &anchor)
{
	if (!manual_)
		manual_ = new ManualView(this);
	manual_->show();
	manual_->raise();
	manual_->activateWindow();
	manual_->showSection(anchor);
}

void MainWindow::setRoof(int z)
{
	roof_->setValue(z);
}

void MainWindow::applyOptions()
{
	LayerOptions o;
	o.fixed = fixed_->isChecked();
	o.nonFixed = nonFixed_->isChecked();
	o.globs = globs_->isChecked();
	o.npcs = npcs_->isChecked();
	o.editorItems = eggs_->isChecked();
	o.eggRanges = ranges_->isChecked();
	o.labels = labels_->isChecked();
	o.invisible = invisible_->isChecked();
	o.roof = roof_->value() == 0 ? 255 : roof_->value();
	o.heights = heights_->isChecked();
	o.collision = collision_->isChecked();
	o.globBorders = globBorders_->isChecked();
	o.playerView = playerView_->isChecked();
	for (int i = 0; i < 4; i++)
		o.opacity[i] = opacity_[i]->value() / 100.0;
	ranges_->setEnabled(o.editorItems);
	labels_->setEnabled(o.editorItems);
	view_->setOptions(o);
	XRay x;
	x.on = xray_->isChecked();
	x.height = xrayHeight_->value();
	x.radius = xrayRadius_->value();
	for (int i = 0; i < 4; i++)
		x.opacity[i] = xrayOpacity_[i]->value() / 100.0;
	view_->setXRay(x);
	QSettings s;
	s.setValue("xray/height", x.height);
	s.setValue("xray/radius", int(x.radius));
	for (int i = 0; i < 4; i++)
		s.setValue(QStringLiteral("xray/opacity%1").arg(i), xrayOpacity_[i]->value());
}

bool MainWindow::loadWorld(const QString &dataDir, const QString &savePath, QString *error, const World::Recovered *work)
{
	QApplication::setOverrideCursor(Qt::WaitCursor);
	auto w = std::make_unique<World>();
	bool ok = w->load(dataDir, savePath, error, work ? *work : World::Recovered());
	QApplication::restoreOverrideCursor();
	if (!ok)
		return false;
	// What was not saved of the game open until now has been asked about.
	keepSoon_->stop();
	recovery_.clear();
	bool inUse = false;
	QString trouble;
	Recovery::Kept kept;
	recovery_.open(dataDir, w->saveSource(), &inUse, work);
	bool recovered = false;
	if (recovery_.has())
	{
		QString why;
		if (!recovery_.read(&kept, &why))
			trouble = tr("Work an editor left without saving could not be read (%1). It is still kept.").arg(why);
		const Left what = !trouble.isEmpty() ? Left::Later : leftWork_ ? leftWork_(kept) : askLeftWork(kept);
		if (what == Left::Recover)
		{
			auto again = std::make_unique<World>();
			QApplication::setOverrideCursor(Qt::WaitCursor);
			recovered = again->load(dataDir, savePath, &why, kept.work);
			QApplication::restoreOverrideCursor();
			if (recovered)
				w = std::move(again);
			else
				trouble = tr("The work left without saving could not be opened (%1). It is still kept.").arg(why);
		}
		if (what == Left::Discard)
			recovery_.clear();
		else if (!recovered)
			recovery_.open(dataDir, w->saveSource(), &inUse, true);
	}
	saidRunning_ = false;
	showRunning(false);
	preview_->stop();
	runningWorld_.reset();
	live_->forgetMatch();
	// They show the world that goes.
	qDeleteAll(findChildren<SpriteEditor *>());
	const int previous = view_->mapNumber();
	view_->clear();
	panel_->showItem(nullptr, -1, -1);
	editor_->setWorld(nullptr);
	globPicker_->setWorld(nullptr);
	globEditor_->setWorld(nullptr);
	world_ = std::move(w);
	if (!world_->hasNamesFile())
		world_->adoptGameNames(Names::fromSettings());
	editor_->setWorld(world_.get());
	QSettings().setValue("dataDir", dataDir);
	fillMapList();
	graph_->setWorld(world_.get());
	graphStale_ = false;
	shapes_->setWorld(world_.get());
	search_->setWorld(world_.get());
	check_->setWorld(world_.get());
	changes_->setWorld(world_.get());
	fit_.learn(*world_);
	globPicker_->setWorld(world_.get());
	paintMap_ = -1;
	globEditor_->setWorld(world_.get());
	itemList_->setWorld(world_.get());
	usecodeView_->setWorld(world_.get());
	scenes_->reload();
	voices_->reload();
	films_->setGame(world_.get());
	tunes_->setWorld(world_.get());
	for (FileView *v : fileViews())
		v->setWorld(world_.get());
	effects_->setWorld(world_.get());
	gameData_->reload();
	flags_->reload();
	if (!world_->notes().isEmpty())
		statusBar()->showMessage(world_->notes().trimmed(), 15000);
	const QVector<int> maps = world_->mapNumbers();
	int start = maps.contains(previous) ? previous : QSettings().value("lastMap", -1).toInt();
	if (!maps.contains(start) && !maps.isEmpty())
		start = maps.contains(3) ? 3 : maps.first();
	if (start >= 0)
		openMap(start);
	updateTitle();
	if (recovered && kept.typedClass >= 0)
	{
		usecodeView_->showClass(kept.typedClass);
		usecodeView_->setSourceMode(true);
		usecodeView_->source()->setTyped(kept.typed);
		tabs_->setCurrentWidget(usecodeView_);
	}
	known_.clear();
	showNotice(!trouble.isEmpty() ? trouble : inUse ? tr("Another editor has this game open. What one saves, the other "
		"does not see until it loads the game again.") : QString(), false);
	watchFiles();
	return true;
}

void MainWindow::buildNotice()
{
	notice_ = new QFrame;
	notice_->setObjectName("notice");
	notice_->setStyleSheet("#notice { background: #5a4a1c; } #notice QLabel { color: #f2ead2; }");
	noticeText_ = new QLabel;
	noticeText_->setWordWrap(true);
	noticeLoad_ = new QPushButton(tr("Load &Again"));
	noticeLoad_->setToolTip(tr("Reads the game's files again, with the other program's changes"));
	auto *hide = new QPushButton(tr("Hide"));
	auto *row = new QHBoxLayout(notice_);
	row->setContentsMargins(8, 4, 8, 4);
	row->addWidget(noticeText_, 1);
	row->addWidget(noticeLoad_);
	row->addWidget(hide);
	connect(noticeLoad_, &QPushButton::clicked, this, &MainWindow::loadAgain);
	connect(hide, &QPushButton::clicked, notice_, &QWidget::hide);
	notice_->hide();
	auto *middle = new QWidget;
	auto *column = new QVBoxLayout(middle);
	column->setContentsMargins(0, 0, 0, 0);
	column->setSpacing(0);
	column->addWidget(notice_);
	buildLiveBar();
	column->addWidget(liveBar_);
	buildPreview();
	column->addWidget(preview_);
	column->addWidget(tabs_, 1);
	setCentralWidget(middle);
}

void MainWindow::showNotice(const QString &text, bool files)
{
	noticeText_->setText(text);
	noticeLoad_->setVisible(files);
	notice_->setVisible(!text.isEmpty());
}

QString MainWindow::notice() const
{
	return notice_->isHidden() ? QString() : noticeText_->text();
}

// The files, and their folders: a file written anew (as this editor does) is another to the watcher.
void MainWindow::watchFiles()
{
	QStringList paths;
	if (world_)
		for (auto f = world_->onDisk().cbegin(); f != world_->onDisk().cend(); ++f)
		{
			if (QFile::exists(f.key()))
				paths << f.key();
			paths << QFileInfo(f.key()).path();
		}
	paths.removeDuplicates();
	const QStringList now = watcher_->files() + watcher_->directories();
	QStringList old, fresh;
	for (const QString &p : now)
		if (!paths.contains(p))
			old << p;
	for (const QString &p : paths)
		if (!now.contains(p))
			fresh << p;
	if (!old.isEmpty())
		watcher_->removePaths(old);
	if (!fresh.isEmpty())
		watcher_->addPaths(fresh);
}

void MainWindow::lookAtFiles()
{
	if (!world_)
		return;
	const QStringList changed = world_->changedOnDisk();
	watchFiles();
	if (changed == known_)
		return;
	known_ = changed;
	QStringList names;
	for (const QString &p : changed)
		names << QDir(world_->dataDir()).relativeFilePath(p);
	showNotice(changed.isEmpty() ? QString() : tr("Changed by another program since it was read: %1. The editor shows it as it was.")
		.arg(names.join(", ")), true);
}

void MainWindow::loadAgain()
{
	if (!world_)
		return;
	if ((world_->dirty() || usecodeView_->sourceChanged()) && QMessageBox::question(this, tr("U8 Editor"),
		tr("Load the game's files again? The changes made here and not saved are lost."),
		QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Discard)
		return;
	const QString dir = world_->dataDir(), save = world_->saveSource();
	QString error;
	if (!loadWorld(dir, save, &error))
		QMessageBox::warning(this, tr("U8 Editor"), error);
}

void MainWindow::keepWork()
{
	if (!world_)
		return;
	const bool typed = usecodeView_->sourceChanged();
	if (!world_->dirty() && !typed)
	{
		recovery_.clear();
		return;
	}
	QString error;
	if (!recovery_.write(*world_, typed ? usecodeView_->source()->currentClass() : -1,
		typed ? usecodeView_->source()->text()->toPlainText() : QString(), &error))
		statusBar()->showMessage(tr("The work not saved yet could not be kept for recovery: %1").arg(error), 10000);
}

MainWindow::Left MainWindow::askLeftWork(const Recovery::Kept &kept)
{
	QStringList names;
	for (auto f = kept.work.files.cbegin(); f != kept.work.files.cend(); ++f)
		names << QFileInfo(f.key()).fileName();
	if (kept.typedClass >= 0)
		names << tr("the usecode text of class %1").arg(kept.typedClass);
	names.sort();
	QMessageBox box(QMessageBox::Question, tr("U8 Editor"), tr("The editor ended without saving. Work from %1 was kept: %2.\n\n"
		"Recover it? It is written to the game's files only when you save.")
			.arg(QLocale().toString(kept.when, QLocale::ShortFormat), names.join(", ")), QMessageBox::NoButton, this);
	QPushButton *recover = box.addButton(tr("&Recover"), QMessageBox::AcceptRole);
	QPushButton *discard = box.addButton(tr("&Discard It"), QMessageBox::DestructiveRole);
	QPushButton *later = box.addButton(tr("Decide &Later"), QMessageBox::RejectRole);
	box.setDefaultButton(recover);
	box.setEscapeButton(later);
	box.exec();
	return box.clickedButton() == recover ? Left::Recover : box.clickedButton() == discard ? Left::Discard : Left::Later;
}

static QString itemCount(const MapData &d)
{
	int n = 0;
	for (const MapItem &it : d.items)
		n += !it.deleted;
	return QString::number(n);
}

void MainWindow::fillMapList()
{
	fillingList_ = true;
	maps_->clear();
	QSettings s;
	QHash<int, int> exits;
	for (const Transition &t : world_->transitions())
		if (t.kind == Transition::TeleportEgg && t.fromMap != t.toMap)
			exits[t.fromMap]++;
	for (int m : world_->mapNumbers())
	{
		const MapData &d = world_->map(m);
		auto *it = new QTreeWidgetItem(maps_);
		it->setData(MapColumn, Qt::UserRole, m);
		it->setText(MapColumn, QString::number(m));
		it->setText(NameColumn, Names::mapName(m));
		it->setText(PeopleColumn, peopleOn(m));
		it->setToolTip(PeopleColumn, it->text(PeopleColumn));
		it->setForeground(PeopleColumn, QColor(150, 150, 150));
		it->setText(ItemsColumn, itemCount(d));
		it->setText(ExitsColumn, exits.value(m) ? QString::number(exits.value(m)) : QString());
		it->setTextAlignment(MapColumn, Qt::AlignRight | Qt::AlignVCenter);
		it->setTextAlignment(ItemsColumn, Qt::AlignRight | Qt::AlignVCenter);
		it->setTextAlignment(ExitsColumn, Qt::AlignRight | Qt::AlignVCenter);
		it->setToolTip(MapColumn, tr("%1 fixed, %2 movable, %3 from globs, %4 NPCs")
			.arg(d.fixedCount).arg(d.nonFixedCount).arg(d.globCount).arg(d.npcCount));
		it->setFlags(it->flags() | Qt::ItemIsEditable);
	}
	for (int c : {MapColumn, ItemsColumn, ExitsColumn})
		maps_->resizeColumnToContents(c);
	maps_->header()->setSectionResizeMode(PeopleColumn, QHeaderView::Interactive);
	fillingList_ = false;
}

void MainWindow::updateMapRow(int map)
{
	int exits = 0;
	for (const Transition &t : world_->transitions())
		exits += t.kind == Transition::TeleportEgg && t.fromMap == map && t.toMap != map;
	fillingList_ = true;
	for (int i = 0; i < maps_->topLevelItemCount(); i++)
	{
		QTreeWidgetItem *row = maps_->topLevelItem(i);
		if (row->data(MapColumn, Qt::UserRole).toInt() != map)
			continue;
		const MapData &d = world_->map(map);
		row->setText(ItemsColumn, itemCount(d));
		row->setText(ExitsColumn, exits ? QString::number(exits) : QString());
		row->setToolTip(MapColumn, tr("%1 fixed, %2 movable, %3 from globs, %4 NPCs")
			.arg(d.fixedCount).arg(d.nonFixedCount).arg(d.globCount).arg(d.npcCount));
	}
	fillingList_ = false;
}

// After a change (or its undoing): draw the map again, and show the item that changed.
void MainWindow::mapChanged(int map, int item)
{
	globPicker_->changed();
	preview_->stop();
	showRunning(false);
	if (map != view_->mapNumber())
		openMap(map);
	view_->refresh();
	globEditor_->setEgg(view_->mapNumber(), selectedGlobEgg());
	globEditor_->reload();
	if (item >= 0)
	{
		view_->setPrimary(world_->map(map).root(item));
		if (panel_->map() != map || panel_->item() != item)
			panel_->showItem(world_.get(), map, item);
		else
			panel_->refresh();
	}
	else
		panel_->refresh();
	usecodeView_->itemsChanged();
	scenes_->itemsChanged();
	itemList_->itemsChanged();
	updateRelated();
	showInGame();
	updateMapRow(map);
	if (tabs_->currentWidget() == graph_)
		graph_->setWorld(world_.get());
	else
		graphStale_ = true;
	updateTitle();
}

static const char clipType[] = "application/x-u8edit-items";

void MainWindow::copyItems(bool cut)
{
	const int map = view_->mapNumber();
	const QVector<int> items = view_->selection();
	if (!world_ || map < 0 || items.isEmpty())
	{
		statusBar()->showMessage(tr("Select the items to copy first."), 5000);
		return;
	}
	if (cut && onlyEdited())
		return;
	QString left;
	const Clip clip = Clip::of(*shown(), map, items, &left);
	if (!left.isEmpty())
		left = tr(" Not copied: %1.").arg(left);
	if (clip.empty())
	{
		statusBar()->showMessage(left.trimmed(), 10000);
		return;
	}
	auto *data = new QMimeData;
	data->setData(QString::fromLatin1(clipType), clip.toJson());
	QApplication::clipboard()->setMimeData(data);
	const int count = int(clip.roots().size());
	if (cut)
	{
		// Only what was copied: characters and the items of globs stay.
		QVector<int> gone;
		for (int i : items)
			if (const MapItem &it = world_->map(map).items[i]; it.source != MapItem::Glob && !(it.source == MapItem::Npc && it.parent < 0))
				gone << i;
		if (!editor_->deleteItems(map, gone))
			return;
		view_->select(-1);
		panel_->showItem(world_.get(), map, -1);
	}
	statusBar()->showMessage((cut ? tr("Cut %n item(s).", nullptr, count) : tr("Copied %n item(s).", nullptr, count))
		+ tr(" Ctrl+V puts them down, on this map or another.") + left, 10000);
}

void MainWindow::pasteItems(bool same)
{
	if (!world_ || view_->mapNumber() < 0 || onlyEdited())
		return;
	const QMimeData *data = QApplication::clipboard()->mimeData();
	if (!data || !pasting_.fromJson(data->data(QString::fromLatin1(clipType))))
	{
		statusBar()->showMessage(tr("There are no copied items to paste."), 5000);
		return;
	}
	if (same)
		pasted(0, 0, 0);
	else
		view_->startPasting(pasting_);
}

void MainWindow::pasted(int dx, int dy, int dz)
{
	const int map = view_->mapNumber();
	view_->stopPlacing();
	const QVector<int> added = editor_->paste(map, pasting_, dx, dy, dz);
	if (added.isEmpty())
		return;
	int blank = 0;
	for (int i : added)
		blank += world_->shapes().frameCount(world_->map(map).items[i].shape) == 0;
	view_->setSelection(added, added.last());
	panel_->showItem(world_.get(), map, added.last());
	statusBar()->showMessage(tr("Pasted %n item(s).", nullptr, int(added.size())) + (blank ? tr(" %n of them have a shape this game has "
		"no picture of.", nullptr, blank) : QString()), 8000);
}

void MainWindow::editAction(int action)
{
	const int map = view_->mapNumber();
	const int item = view_->selected();
	const QVector<int> items = view_->selection();
	if (!world_ || item < 0 || items.isEmpty())
		return;
	if (running_)
	{
		if (action == MapView::Delete)
			liveEdits_->remove(items);
		else if (action == MapView::Duplicate)
			liveEdits_->copy(items, std::max(32, view_->snap()), 0);
		else
			onlyEdited();
		return;
	}
	const MapItem &f = world_->map(map).items[item];
	switch (action)
	{
	case MapView::Delete:
		if (editor_->deleteItems(map, items))
		{
			view_->select(-1);
			panel_->showItem(world_.get(), map, -1);
		}
		break;
	case MapView::Duplicate:
	{
		const int s = std::max(32, view_->snap());
		const QVector<int> added = editor_->duplicateItems(map, items, s, 0);
		if (!added.isEmpty())
		{
			view_->setSelection(added, added.last());
			panel_->showItem(world_.get(), map, added.last());
		}
		break;
	}
	case MapView::Flip:
		editor_->editItems(map, items, [](MapItem &i) { i.flags ^= FlagFlipped; },
			items.size() == 1 ? tr("Flip %1").arg(world_->describe(f)) : tr("Flip %n items", nullptr, int(items.size())));
		break;
	case MapView::NextFrame:
	case MapView::PrevFrame:
	{
		const Shapes &shapes = world_->shapes();
		const bool next = action == MapView::NextFrame;
		editor_->editItems(map, items, [&shapes, next](MapItem &i) {
			const int frames = std::max(1, shapes.frameCount(i.shape));
			i.frame = uint8_t((i.frame + (next ? 1 : frames - 1)) % frames);
		}, items.size() == 1 ? tr("Change the frame of %1").arg(world_->describe(f))
			: tr("Change the frame of %n items", nullptr, int(items.size())));
		break;
	}
	}
}

QVector<int> MainWindow::selectionWith(int map, int item) const
{
	if (map == view_->mapNumber() && view_->selection().contains(item))
		return view_->selection();
	return {item};
}

void MainWindow::updateRelated()
{
	QVector<int> related;
	const int map = view_->mapNumber();
	const int sel = view_->selected();
	if (world_ && map >= 0 && sel >= 0)
	{
		const MapData &m = shown()->map(map);
		const MapItem &it = m.items[sel];
		QVector<int> keys;	// key numbers whose doors to show
		if (DoorInfo::isKey(it.shape) && it.quality)
			keys << it.quality;
		for (int k : it.contents)	// a keyring, or anything holding keys
			if (!m.items[k].deleted && DoorInfo::isKey(m.items[k].shape) && m.items[k].quality)
				keys << m.items[k].quality;
		for (size_t i = 0; i < m.items.size(); i++)
		{
			const MapItem &o = m.items[i];
			if (o.deleted || int(i) == sel)
				continue;
			if (DoorInfo::isDoor(o.shape) && keys.contains(DoorInfo::keyOf(o)) && o.onMap())
				related << int(i);
			// A door's keys, or what holds them.
			if (DoorInfo::isDoor(it.shape) && DoorInfo::isKey(o.shape) && o.quality == DoorInfo::keyOf(it))
			{
				const int root = m.root(int(i));
				if (root >= 0 && m.items[root].onMap() && !related.contains(root))
					related << root;
			}
		}
		for (const auto &l : view_->render().links(sel))
			related << (l.first == sel ? l.second : l.first);
	}
	view_->setRelated(related);
}

QString MainWindow::peopleOn(int map) const
{
	QStringList names;
	const MapData &m = world_->map(map);
	for (const MapItem &it : m.items)
		if (!it.deleted && it.source == MapItem::Npc && !it.contained() && it.z < 0xfb)
		{
			const QString n = world_->itemName(map, it, true);
			if (!n.isEmpty() && n[0].isUpper() && !names.contains(n))
				names << n;
		}
	if (names.size() > 6)
		return QStringLiteral("%1, ...").arg(names.mid(0, 6).join(QStringLiteral(", ")));
	return names.join(QStringLiteral(", "));
}

void MainWindow::namesChanged()
{
	graph_->refreshNames();
	panel_->refresh();
	view_->update();
	if (world_)
	{
		fillingList_ = true;
		for (int i = 0; i < maps_->topLevelItemCount(); i++)
		{
			QTreeWidgetItem *row = maps_->topLevelItem(i);
			row->setText(NameColumn, Names::mapName(row->data(MapColumn, Qt::UserRole).toInt()));
		}
		fillingList_ = false;
	}
	updateTitle();
}

void MainWindow::exportNames()
{
	const QString start = world_ ? QDir(world_->dataDir()).filePath("u8edit-names.txt") : QStringLiteral("u8edit-names.txt");
	const QString path = QFileDialog::getSaveFileName(this, tr("Export Names"), start, tr("Text files (*.txt);;All files (*)"));
	if (path.isEmpty())
		return;
	QString error;
	if (!Names::write(path, &error))
		QMessageBox::warning(this, tr("U8 Editor"), tr("Could not write %1: %2").arg(path, error));
	else
		statusBar()->showMessage(tr("Wrote the map and shape names to %1.").arg(path), 8000);
}

void MainWindow::importNames()
{
	const QString start = world_ ? world_->dataDir() : QString();
	const QString path = QFileDialog::getOpenFileName(this, tr("Import Names"), start, tr("Text files (*.txt);;All files (*)"));
	if (path.isEmpty())
		return;
	QString error;
	int count = 0;
	if (!world_)
		return;
	GameNames names = *world_->gameNames();
	if (!Names::read(path, &names, &count, &error))
		QMessageBox::warning(this, tr("U8 Editor"), tr("Could not read %1: %2").arg(path, error));
	else
		statusBar()->showMessage(tr("Read %n name(s) from %1.", nullptr, count).arg(path), 8000);
	editor_->editNames(names, tr("Import names"));
}

bool MainWindow::newMap(int map, const QString &name)
{
	if (!world_ || !editor_->startMap(map, name))
		return false;
	tabs_->setCurrentWidget(view_);
	openMap(map);
	statusBar()->showMessage(tr("Map %1 is empty. Pick a shape in Shapes and press P to put it down; the map is written once "
		"something is on it.").arg(map), 15000);
	return true;
}

bool MainWindow::importMap(const MapImport &plan)
{
	if (!world_ || !editor_->importMap(plan))
		return false;
	tabs_->setCurrentWidget(view_);
	openMap(plan.to);
	statusBar()->showMessage(tr("Imported map %1. Nothing leads to it yet but what did before; Check the Mod (Ctrl+K) tells what is missing.")
		.arg(plan.to), 15000);
	return true;
}

void MainWindow::askImportMap()
{
	// The plan is made of the usecode as it is, not of what is still being typed.
	if (!world_ || !finishTyping(tr("Nothing was imported")))
		return;
	QSettings s;
	const QString dir = QFileDialog::getExistingDirectory(this, tr("The other copy of the game (with STATIC and USECODE)"),
		s.value("import/folder", world_->dataDir()).toString());
	if (dir.isEmpty())
		return;
	auto there = std::make_unique<World>();
	QString error;
	QApplication::setOverrideCursor(Qt::WaitCursor);
	const bool ok = there->load(dir, QString(), &error);
	QApplication::restoreOverrideCursor();
	if (!ok)
	{
		QMessageBox::warning(this, tr("Import a Map"), error);
		return;
	}
	s.setValue("import/folder", dir);
	ImportDialog d(*world_, std::move(there), this);
	if (d.exec() == QDialog::Accepted)
		importMap(d.plan());
}

void MainWindow::askNewMap()
{
	if (!world_)
		return;
	const QVector<int> free = world_->freeMaps();
	QDialog d(this);
	d.setWindowTitle(tr("New Map"));
	auto *number = new QComboBox;
	for (int m : free)
		number->addItem(QString::number(m), m);
	auto *name = new QLineEdit;
	auto *note = new QLabel(tr("The numbers are the ones with nothing on them that nothing in the game leads to. The Avatar gets "
		"there by a teleport egg: put a receiving one (frame 1) on the new map, and a sending one (frame 0) "
		"with its number and the new map's elsewhere."));
	note->setWordWrap(true);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	buttons->button(QDialogButtonBox::Ok)->setEnabled(!free.isEmpty());
	connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	auto *form = new QFormLayout(&d);
	form->addRow(tr("Number"), number);
	form->addRow(tr("Name"), name);
	form->addRow(note);
	form->addRow(buttons);
	if (d.exec() == QDialog::Accepted)
		newMap(number->currentData().toInt(), name->text());
}

bool MainWindow::openMap(int map)
{
	if (!world_ || !world_->mapNumbers().contains(map))
		return false;
	// Another map than the one a scene is played on: that is over.
	if (preview_->active() && preview_->play()->map() != map)
		preview_->stop();
	showRunning(false);
	if (view_->mapNumber() != map || !view_->render().world())
	{
		QApplication::setOverrideCursor(Qt::WaitCursor);
		view_->stopPlacing();
		view_->openMap(*world_, map);
		QApplication::restoreOverrideCursor();
		QSettings().setValue("lastMap", map);
	}
	fillingList_ = true;
	for (int i = 0; i < maps_->topLevelItemCount(); i++)
		if (maps_->topLevelItem(i)->data(MapColumn, Qt::UserRole).toInt() == map)
			maps_->setCurrentItem(maps_->topLevelItem(i));
	fillingList_ = false;
	graph_->setCurrentMap(map);
	itemList_->setMap(map);
	updateTitle();
	return true;
}

// Shows the item on its map; a contained item shows the item it is (at last) inside of.
void MainWindow::goToShown(int map, int item)
{
	if (!running_)
		return goToItem(map, item, true);
	if (map != view_->mapNumber() || item < 0 || item >= int(shown()->map(map).items.size()))
		return;
	const int root = shown()->map(map).root(item);
	if (root >= 0 && shown()->map(map).items[root].onMap())
		view_->showItem(root, true);
	showDetails(map, item);
}

void MainWindow::goToItem(int map, int item, bool details)
{
	if (!world_ || !openMap(map))
		return;
	const MapData &m = world_->map(map);
	if (item < 0 || item >= int(m.items.size()))
		return;
	const int onMap = m.root(item);
	tabs_->setCurrentWidget(view_);
	if (onMap >= 0 && m.items[onMap].onMap())
		view_->showItem(onMap, true);
	if (details)
		showDetails(map, item);
}

void MainWindow::showDetails(int map, int item)
{
	panel_->showItem(shown(), map, item);
	showInGame();
	details_->show();
	toFront(details_);
}

// A number or a name typed and not followed by Enter counts: leaving the field takes it in.
void MainWindow::takeInField()
{
	QPointer<QWidget> field = focusWidget();
	if (QWidget *w = QApplication::focusWidget(); w && w->window()->parentWidget() && isAncestorOf(w->window()))
		field = w;
	if (!field)
		return;
	if (auto *spin = qobject_cast<QAbstractSpinBox *>(field.data()))
		spin->interpretText();
	else if (!qobject_cast<QLineEdit *>(field.data()) && !qobject_cast<QAbstractItemView *>(field->parentWidget() ? field->parentWidget()->parentWidget() : nullptr))
		return;
	field->clearFocus();
	if (field && field->isVisible() && !qobject_cast<QAbstractItemView *>(field->parentWidget() ? field->parentWidget()->parentWidget() : nullptr))
		field->setFocus();
}

bool MainWindow::finishTyping(const QString &what)
{
	takeInField();
	if (world_ && usecodeView_->sourceChanged() && !usecodeView_->source()->apply())
	{
		tabs_->setCurrentWidget(usecodeView_);
		usecodeView_->setSourceMode(true);
		statusBar()->showMessage(tr("%1: the usecode text has something to put right.").arg(what), 10000);
		return false;
	}
	if (world_ && !scenes_->finish())
	{
		tabs_->setCurrentWidget(scenes_);
		statusBar()->showMessage(tr("%1: a scene has something to put right.").arg(what), 10000);
		return false;
	}
	return true;
}

bool MainWindow::save()
{
	if (!finishTyping(tr("Not saved")))
		return false;
	if (!world_ || !world_->dirty())
	{
		statusBar()->showMessage(tr("Nothing to save."), 4000);
		return true;
	}
	const QStringList files = world_->pendingFiles();
	QString error;
	// Its scripts that were running go on at the places they had, which are elsewhere in changed code.
	if (world_->usecodeDirty() && world_->gameInProgress() && !saidRunning_)
	{
		QMessageBox box(QMessageBox::Warning, tr("U8 Editor"), tr("The open saved game was made while playing, and scripts were changed.\n\n"
			"A script that was running when the game was saved goes on in the middle of the changed one, and can do anything. "
			"Try changed scripts in a new game, or in a game saved where nothing was going on."), QMessageBox::Cancel, this);
		QPushButton *on = box.addButton(tr("&Save"), QMessageBox::AcceptRole);
		box.setDefaultButton(on);
		box.exec();
		if (box.clickedButton() != on)
			return false;
		saidRunning_ = true;
	}
	QApplication::setOverrideCursor(Qt::WaitCursor);
	bool ok = world_->save(&error);
	QApplication::restoreOverrideCursor();
	if (!ok && !world_->inTheWay().isEmpty())
	{
		QStringList names;
		for (const QString &p : world_->inTheWay())
			names << QDir(world_->dataDir()).relativeFilePath(p);
		QMessageBox box(QMessageBox::Warning, tr("U8 Editor"), tr("Another program changed these files since the editor read "
			"them:\n\n%1\n\nSaving now puts the editor's version in place of its changes. A copy of each file "
			"written over is kept beside it as .outside.").arg(names.join("\n")), QMessageBox::Cancel, this);
		QPushButton *over = box.addButton(tr("&Save Anyway"), QMessageBox::DestructiveRole);
		box.setDefaultButton(QMessageBox::Cancel);
		box.exec();
		if (box.clickedButton() != over)
			return false;
		QApplication::setOverrideCursor(Qt::WaitCursor);
		ok = world_->save(&error, true);
		QApplication::restoreOverrideCursor();
	}
	if (!ok)
	{
		QMessageBox::warning(this, tr("U8 Editor"), tr("Saving failed: %1").arg(error));
		return false;
	}
	editor_->undo()->setClean();
	keepSoon_->stop();
	recovery_.clear();
	lookAtFiles();
	flags_->reload();	// a FLAG.DAT may be new
	statusBar()->showMessage(tr("Saved %1.").arg(files.join(", ")), 8000);
	updateTitle();
	return true;
}

// The port, run on a home folder of its own that holds only the saved game being edited, as
// SAVEGAME/U8SAVE.000: with no GAMEDAT the game starts a new game from it.
void MainWindow::testInPort()
{
	if (!world_)
		return;
	const bool running = live_->connected() && !live_->joined();		// the player's own game plays on
	const LiveLink::Where at = live_->where();
	if (!askToSave(tr("testing")) || world_->dirty())
		return;
	bool back = false;
	if (running && live_->connected())
	{
		QMessageBox box(QMessageBox::Question, tr("U8 Editor"), tr("The game is running. Start it again from what was "
			"saved? What was done in it since its last save is lost."), QMessageBox::Cancel, this);
		QPushButton *here = at.map > 0 ? box.addButton(tr("Start &Again Where the Avatar Is"), QMessageBox::AcceptRole) : nullptr;
		QPushButton *anew = box.addButton(tr("Start &Again"), QMessageBox::AcceptRole);
		box.setDefaultButton(here ? here : anew);
		box.exec();
		if (box.clickedButton() != here && box.clickedButton() != anew)
			return;
		back = here && box.clickedButton() == here;
	}
	if (startGame() && back)
		live_->goTo(at.map, at.x, at.y, at.z);
}

void MainWindow::playFrom(int map, int x, int y, int z)
{
	if (!world_)
		return;
	if (!live_->connected())
	{
		if (!askToSave(tr("testing")) || world_->dirty() || !startGame())
			return;
	}
	else if (world_->dirty())
		statusBar()->showMessage(tr("The running game does not have the changes made since it started (F5 starts it again)."), 8000);
	live_->goTo(map, x, y, z);
	showLive();
}

QString MainWindow::lastSave(const QString &home)
{
	if (home.isEmpty())
		return QString();
	for (const QFileInfo &f : QDir(QDir(home).filePath("SAVEGAME")).entryInfoList({"U8SAVE.*"}, QDir::Files, QDir::Time))
		if (f.suffix() != QLatin1String("000"))
			return f.filePath();
	return QString();
}

void MainWindow::openLastSave()
{
	const QString save = lastSave(testHome_);
	if (!world_ || save.isEmpty())
	{
		QMessageBox::information(this, tr("U8 Editor"), tr("No game was saved in a game started from here. Save in the game, "
			"then open it with this."));
		return;
	}
	if (!askToSave(tr("opening another saved game")))
		return;
	QString error;
	if (!loadWorld(world_->dataDir(), save, &error))
		QMessageBox::warning(this, tr("U8 Editor"), error);
	else
		statusBar()->showMessage(tr("Opened %1. F5 starts a new game from it.").arg(QDir::toNativeSeparators(save)), 10000);
}

void MainWindow::liveMoved()
{
	const LiveLink::Where &w = live_->where();
	if (!world_ || !live_->playing() || preview_->active())
		return;
	// While the game plays a scene, with what the player sees.
	const bool scene = !w.free && !w.dead && (w.cx || w.cy);
	const QPoint at = scene ? QPoint(w.cx, w.cy) : QPoint(w.x, w.y);
	const QPointF middle = scene ? MapRender::playerScreen(w.cx, w.cy, w.cz).center() : MapRender::toScreen(w.x, w.y, w.z);
	if (running_)
	{
		if (follow_->isChecked() && !view_->busy() && QApplication::mouseButtons() == Qt::NoButton && view_->mapNumber() == w.map
			&& at != followed_)
		{
			followed_ = at;
			followedMap_ = w.map;
			view_->centerOn(middle);
		}
	}
	// The user opened another map than the one the view went to with the Avatar: let them look at it.
	else if (follow_->isChecked() && followedMap_ >= 0 && view_->mapNumber() != followedMap_ && view_->mapNumber() != w.map)
	{
		follow_->setChecked(false);
		followPaused_ = true;
		QSettings().setValue("live/follow", true);
		statusBar()->showMessage(tr("The map no longer goes along with the Avatar (%1 turns that on again).")
			.arg(follow_->shortcut().toString(QKeySequence::NativeText)), 8000);
	}
	if (!running_ && follow_->isChecked() && !view_->busy() && QApplication::mouseButtons() == Qt::NoButton
		&& (view_->mapNumber() != w.map || at != followed_) && openMap(w.map))
	{
		followed_ = at;
		followedMap_ = w.map;
		view_->centerOn(middle);
	}
	LiveOverlay o;
	o.map = w.map;
	o.x = w.x;
	o.y = w.y;
	o.z = w.z;
	o.cx = w.cx;
	o.cy = w.cy;
	o.cz = w.cz;
	if (view_->mapNumber() == w.map && !running_)
	{
		const LiveMatch &match = live_->match(*world_, w.map);
		o.items = match.changed();
		for (int i : match.missing())
			o.gone << world_->map(w.map).items[i];
		if (!live_->people().isEmpty())
		{
			o.items.removeIf([](const MapItem &i) { return i.source == MapItem::Npc; });
			o.items += live_->people();
		}
	}
	for (const auto &[slot, text] : live_->speech())
	{
		MapItem who;
		who.deleted = true;
		for (const MapItem &p : live_->people())
			if (p.slot == slot)
				who = p;
		if (who.deleted && live_->items().valid() && slot > 0 && slot < ItemCacheFile::Slots)
			who = live_->items().slot(slot);
		if (who.onMap())
			o.said << LiveOverlay::Said{who.x, who.y, who.z + world_->shapes().type(who.shape).zSize * 8, text};
	}
	if (const QString plays = scenes_->runningText(); !plays.isEmpty())
		o.caption = tr("Scene: %1").arg(plays);
	view_->setLive(o);
	showLive();
}

void MainWindow::showScripts()
{
	QVector<ScenesView::Script> all;
	for (const LiveLink::Script &s : live_->scripts())
		all << ScenesView::Script{s.classId, s.offset, s.item};
	scenes_->setRunning(all, live_->connected() ? playedCode_.get() : nullptr);
	QVector<ScriptsView::Script> each;
	for (const LiveLink::Script &s : live_->scripts())
		each << ScriptsView::Script{s.classId, s.offset, s.item, s.pid};
	usecodeView_->setRunning(each, live_->connected() ? playedCode_.get() : nullptr);
}

void MainWindow::showLive()
{
	const LiveLink::Where &w = live_->where();
	QString text;
	if (live_->connected() && w.dead)
		text = live_->going() ? tr("Game: the Avatar is dead, and goes there once a saved game is read") : tr("Game: the Avatar is dead");
	else if (live_->stopped())
		text = tr("Game: stopped in a script");
	else if (live_->going())
		text = tr("Game: the Avatar goes there once the player has control");
	else if (live_->playing())
		text = tr("Game: %1, %2, %3, %4").arg(Names::mapShort(w.map)).arg(w.x).arg(w.y).arg(w.z);
	else if (live_->connected())
		text = tr("Game: in a menu, or loading");
	liveLabel_->setText(text);
	liveBar_->setVisible(live_->connected());
	liveRunning_->setEnabled(running_ || (live_->playing() && w.map > 0));
}

void MainWindow::buildPreview()
{
	preview_ = new ScenePreview(view_);
	preview_->setDescriber([this](const SceneStep &s) { return scenes_->describe(s); });
	connect(scenes_, &ScenesView::playAsked, this, [this](int step) {
		if (!world_)
			return;
		showRunning(false);
		tabs_->setCurrentWidget(view_);
		QString error;
		if (!preview_->start(*world_, scenes_->scene(), step, view_->mapNumber(), &error))
		{
			tabs_->setCurrentWidget(scenes_);
			QMessageBox::information(this, tr("Play the Scene"), error);
		}
	});
	connect(preview_, &ScenePreview::mapNeeded, this, &MainWindow::openMap);
	connect(preview_, &ScenePreview::stepChanged, scenes_, &ScenesView::setPreviewed);
	connect(preview_, &ScenePreview::backAsked, this, [this] {
		if (!preview_->active())
			return;
		const Scene scene = preview_->scene();
		const int step = std::min(preview_->play()->step(), int(scene.steps.size()) - 1);
		preview_->stop();
		if (scene.routine >= 0)
			scenes_->showPlayed(scene.classId, scene.routine, step);
		else
			scenes_->showScene(scene.classId, step);
		tabs_->setCurrentWidget(scenes_);
	});
	// The running game's things are on the map again.
	connect(preview_, &ScenePreview::stopped, this, [this] {
		if (live_ && live_->playing())
			liveMoved();
	});
}

void MainWindow::buildLiveBar()
{
	liveBar_ = new QFrame;
	liveBar_->setObjectName("liveBar");
	auto *row = new QHBoxLayout(liveBar_);
	row->setContentsMargins(8, 3, 8, 3);
	auto button = [&](const QString &text, const QString &tip) {
		auto *b = new QToolButton;
		b->setText(text);
		b->setToolTip(tip);
		b->setCheckable(true);
		b->setAutoExclusive(true);
		row->addWidget(b);
		return b;
	};
	row->addWidget(new QLabel(tr("The map is:")));
	liveEdited_ = button(tr("Edited Save"), tr("The saved game being edited. Changes are saved in its files, and the game gets them when it is started again (F5)"));
	liveRunning_ = button(tr("Running Game"), tr("The game that is being played, as it is now. What is moved, put or deleted changes there at once, and in no file of the editor's"));
	liveSays_ = new QLabel;
	liveSays_->setWordWrap(true);
	row->addWidget(liveSays_, 1);
	connect(liveEdited_, &QToolButton::clicked, this, [this] { showRunning(false); });
	connect(liveRunning_, &QToolButton::clicked, this, [this] { showRunning(true); });
	liveBar_->hide();
	showRunning(false);
}

void MainWindow::chooseUndo()
{
	undoGroup_->setActiveStack(running_ && tabs_->currentWidget() == view_ ? liveEdits_->undo() : editor_->undo());
}

bool MainWindow::onlyEdited()
{
	if (running_)
		statusBar()->showMessage(tr("That is not done in the running game. Choose Edited Save above the map to do it in the saved game."), 8000);
	return running_;
}

bool MainWindow::showRunning(bool on)
{
	const int map = live_->items().mapIn();
	QString trouble;
	if (on && !running_)
	{
		preview_->stop();
		if (!world_ || !live_->connected())
			on = false;
		else if (!showState_->isChecked())
		{
			showState_->setChecked(true);
			trouble = tr("The running game is being asked for what is in it: try again in a moment.");
		}
		else if (map <= 0 || !live_->playing())
			trouble = tr("The game is in a menu or loading: try again when it is played.");
		else if (!runningWorld_)
		{
			QApplication::setOverrideCursor(Qt::WaitCursor);
			auto w = std::make_unique<World>();
			if (w->load(world_->dataDir(), world_->saveSource(), &trouble))
				runningWorld_ = std::move(w);
			QApplication::restoreOverrideCursor();
		}
		on = on && trouble.isEmpty();
	}
	const bool switched = on != running_;
	if (switched)
	{
		const QPointF center = view_->center();
		const qreal zoom = view_->zoom();
		const int was = view_->mapNumber(), item = view_->selected();
		int same = -1;
		if (on)
		{
			if (was == map && item >= 0)
				same = live_->match(*world_, map).slot(item);
			runningWorld_->showRunning(live_->items(), live_->flags());
			runningNow_ = live_->items().bytes();
			runningFrames_ = live_->items().npcFrames();
			toSelect_.clear();
		}
		else if (item >= 0 && was == map)
		{
			const LiveMatch &match = live_->match(*world_, map);
			for (int i = 0; i < int(world_->map(map).items.size()) && same < 0; i++)
				if (match.slot(i) == item)
					same = i;
		}
		running_ = on;
		const World *w = shown();
		const int now = on ? map : was;
		view_->stopPlacing();
		panel_->showItem(nullptr, -1, -1);
		itemList_->setWorld(w);
		if (w && now >= 0)
		{
			view_->openMap(*w, now);
			if (now == was)
			{
				view_->setZoom(zoom);
				view_->centerOn(center);
			}
			else
				view_->centerOn(MapRender::toScreen(live_->where().x, live_->where().y, live_->where().z));
			itemList_->setMap(now);
			if (same > 0 || (same == 0 && !on))
				if (same < int(w->map(now).items.size()) && w->map(now).items[same].onMap())
				{
					view_->select(same);
					panel_->showItem(w, now, same);
				}
		}
		if (on)
		{
			liveEdits_->setWorld(runningWorld_.get(), map);
			if (!preview_->active())
				view_->setLive(LiveOverlay());
			// The view stays until the Avatar moves.
			followed_ = QPoint(live_->where().x, live_->where().y);
		}
		chooseUndo();
		updateRelated();
		showInGame();
		if (live_->playing())
			liveMoved();
	}
	liveEdited_->setChecked(!running_);
	liveRunning_->setChecked(running_);
	liveBar_->setStyleSheet((running_ ? QStringLiteral("#liveBar { background: #1c4a28; } #liveBar QLabel { color: #d8f2dc; }")
		: QStringLiteral("#liveBar { background: #2a3440; } #liveBar QLabel { color: #d4dde6; }"))
		+ QStringLiteral(" #liveBar QToolButton { padding: 3px 8px; border: 1px solid #708090; border-radius: 3px; color: #a8b4c0; background: transparent; }"
			" #liveBar QToolButton:checked { color: #101418; background: #e8c860; font-weight: bold; } #liveBar QToolButton:disabled { color: #606a74; }"));
	liveSays_->setText(running_ ? tr("<b>The running game itself.</b> Moving, placing and deleting happen there at once, and Undo takes them back "
		"there. Nothing done here is in the edited save.")
		: tr("<b>The saved game being edited, not the running one.</b> Green: what the game has elsewhere or new. Crossed out in red: what is "
		"no longer there in it. Changes made here reach the game with F5."));
	if (!trouble.isEmpty())
		statusBar()->showMessage(trouble, 8000);
	return !on || running_;
}

// A new state of the game's memory, while the map is the running game.
void MainWindow::updateRunning()
{
	const ItemCacheFile &items = live_->items();
	if (!running_ || view_->busy())
		return;
	// No longer asked for (Play > Show the Running Game's Items).
	if (!items.valid())
	{
		showRunning(false);
		return;
	}
	const int map = items.mapIn();
	if (map <= 0)
		return;
	if (map != view_->mapNumber())
	{
		runningWorld_->showRunning(items, live_->flags());
		runningNow_ = items.bytes();
		runningFrames_ = items.npcFrames();
		view_->openMap(*runningWorld_, map);
		view_->setZoom(1);
		view_->centerOn(MapRender::toScreen(live_->where().x, live_->where().y, live_->where().z));
		panel_->showItem(nullptr, -1, -1);
		itemList_->setMap(map);
		liveEdits_->setWorld(runningWorld_.get(), map);
		return;
	}
	if (items.bytes() != runningNow_ || items.npcFrames() != runningFrames_)
	{
		// What the Item window shows, to leave it alone when that is as before.
		std::function<QByteArray(int)> told = [&](int i) {
			QByteArray out;
			const auto &all = runningWorld_->map(map).items;
			if (i < 0 || i >= int(all.size()) || all[i].deleted)
				return out;
			const MapItem &it = all[i];
			for (int v : {i, int(it.x), int(it.y), int(it.z), int(it.shape), int(it.frame), int(it.flags), int(it.quality), int(it.npcNum)})
				out += QByteArray::number(v) + ' ';
			for (int c : it.contents)
				out += told(c);
			return out;
		};
		const int item = panel_->item(), selected = view_->selected();
		const QByteArray before = told(item);
		auto shapeAt = [&](int i) { return i >= 0 ? int(runningWorld_->map(map).items[i].shape) : -1; };
		const int shape = shapeAt(item), selectedShape = shapeAt(selected);
		runningWorld_->showRunning(items, live_->flags());
		runningNow_ = items.bytes();
		runningFrames_ = items.npcFrames();
		view_->refreshRunning();
		// The slot may be another thing's by now.
		if (selected >= 0 && shapeAt(selected) != selectedShape)
			view_->select(-1);
		if (item >= 0 && shapeAt(item) != shape)
			panel_->showItem(shown(), map, -1);
		else if (item >= 0 && told(item) != before)
			panel_->refresh();
		if (!listedAt_.isValid() || listedAt_.elapsed() > 2000)
		{
			listedAt_.start();
			itemList_->itemsChanged();
		}
	}
	if (!toSelect_.isEmpty())
	{
		QVector<int> there;
		for (int i : std::as_const(toSelect_))
			if (runningWorld_->map(map).items[i].onMap())
				there << i;
		toSelect_.clear();
		if (!there.isEmpty())
		{
			view_->setSelection(there, there.last());
			panel_->showItem(shown(), map, there.last());
		}
	}
}

void MainWindow::showInGame()
{
	const int item = panel_->item(), map = panel_->map();
	if (!world_ || running_ || item < 0 || !live_->connected() || !live_->items().valid())
		return panel_->setInGame(QString());
	const ItemCacheFile &game = live_->items();
	if (game.mapIn() != map)
		return panel_->setInGame(tr("The Avatar is on another map: what is here is not known."));
	const LiveMatch &match = live_->match(*world_, map);
	const int slot = match.slot(item);
	QString text;
	switch (match.state(item))
	{
	case LiveMatch::InPlace: text = tr("Where it is here."); break;
	case LiveMatch::Gone: text = tr("It is gone."); break;
	case LiveMatch::Unknown:
		text = world_->map(map).items[item].source == MapItem::Glob ? tr("Not put down now: the Avatar is far from it.")
			: tr("The running game does not have it. It gets what is changed here when it is started again (F5).");
		break;
	case LiveMatch::Moved:
	case LiveMatch::Held:
	{
		MapItem at = game.slot(slot);
		if (match.state(item) == LiveMatch::Moved)
			text = tr("At %1, %2, %3.").arg(at.x).arg(at.y).arg(at.z);
		else
		{
			int holder = slot;
			for (int k = 0; k < 20 && at.contained() && at.x < ItemCacheFile::Slots; k++)
				at = game.slot(holder = at.x);
			if (holder < ItemCacheFile::Npcs)
			{
				at.source = MapItem::Npc;
				at.record = holder;
			}
			text = holder == 1 ? tr("The Avatar has it.") : tr("In or on %1, at %2, %3, %4.").arg(Names::itemName(*world_, map, at))
				.arg(at.x).arg(at.y).arg(at.z);
		}
		break;
	}
	}
	panel_->setInGame(text, &game, slot);
}

bool MainWindow::startGame()
{
	// The port of source/ (u8port): beside the editor, or where build puts it. The older port, Ultima8,
	// takes other options.
#ifdef Q_OS_WIN
	const QString name = QStringLiteral("u8port.exe");
#else
	const QString name = QStringLiteral("u8port");
#endif
	QString program = QSettings().value("portProgram").toString();
	if (!QFile::exists(program) || !QFileInfo(program).fileName().startsWith(QLatin1String("u8port"), Qt::CaseInsensitive))
	{
		program.clear();
		const QDir here(QCoreApplication::applicationDirPath());
		for (const QString &candidate : {here.filePath(name), here.filePath("../" + name)})
			if (program.isEmpty() && QFile::exists(candidate))
				program = QDir::cleanPath(candidate);
	}
	if (program.isEmpty())
	{
		program = QFileDialog::getOpenFileName(this, tr("Where is the port (%1)?").arg(name));
		if (program.isEmpty())
			return false;
	}
	QSettings().setValue("portProgram", program);

	// A folder of its own, but not the one the game still runs in, nor the one the open save is in.
	const QString save = world_->saveSource();
	QDir home;
	for (int i = 1; ; i++)
	{
		home.setPath(QDir::temp().filePath(i == 1 ? QStringLiteral("u8edit-test-home") : QStringLiteral("u8edit-test-home-%1").arg(i)));
		if (!(live_->connected() && home.path() == testHome_) && !(save + '/').startsWith(home.path() + '/'))
			break;
	}
	live_->quitGame();
	home.removeRecursively();
	home.mkpath("SAVEGAME");
	const QString start = home.filePath("SAVEGAME/U8SAVE.000");
	if (!save.isEmpty() && QFileInfo(save).isDir())
	{
		// A GAMEDAT folder: the game carries on from it.
		home.mkpath("GAMEDAT");
		for (const QFileInfo &f : QDir(save).entryInfoList(QDir::Files))
			QFile::copy(f.filePath(), home.filePath("GAMEDAT/" + f.fileName()));
		const QDir saves(QDir(world_->dataDir()).filePath("SAVEGAME"));
		QFile::copy(saves.filePath("U8SAVE.000"), start);
	}
	else if (!save.isEmpty())
		QFile::copy(save, start);
	testHome_ = home.path();
	if (followPaused_)
		follow_->setChecked(true);
	followed_ = QPoint(-1, -1);
	followedMap_ = -1;
	QStringList args = {"--data", world_->dataDir(), "--home", home.path()};
	const QString log = home.filePath("port.log");
	QString error;
	bool ok = false;
	if (live_->listen())
		ok = startPort(program, args + QStringList{"--link", QString::number(live_->port())}, log, &error, live_->token());
	const bool linked = ok;
	// A port from before the link takes no such option.
	if (!ok)
		ok = startPort(program, args, log, &error);
	if (!ok)
		QMessageBox::warning(this, tr("U8 Editor"), error);
	else
		statusBar()->showMessage(linked ? tr("Started the port on a new game from the saved files.")
			: tr("Started the port on a new game from the saved files, without the link to it: this port has none."), 8000);
	return ok;
}

bool MainWindow::startPort(const QString &program, const QStringList &args, const QString &log, QString *error,
	const QString &token)
{
	// Without a parent: closing the editor leaves the game running.
	auto *port = new QProcess;
	port->setStandardOutputFile(log);
	port->setStandardErrorFile(log, QIODevice::Append);
	port->setStandardInputFile(QProcess::nullDevice());
	if (!token.isEmpty())
	{
		QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
		env.insert("U8PORT_LINK_TOKEN", token);
		port->setProcessEnvironment(env);
	}
	port->start(program, args);
	// One that cannot play says so at once.
	const bool ended = !port->waitForStarted(5000) || port->waitForFinished(1500);
	if (!ended)
	{
		connect(port, &QProcess::finished, port, &QObject::deleteLater);
		return true;
	}
	const bool fine = port->error() == QProcess::UnknownError && port->exitStatus() == QProcess::NormalExit && port->exitCode() == 0;
	if (!fine && error)
	{
		QFile f(log);
		QString said;
		if (f.open(QIODevice::ReadOnly))
			said = QString::fromLocal8Bit(f.readAll().right(600)).trimmed();
		*error = tr("%1 did not start: %2").arg(program, said.isEmpty() ? port->errorString() : said);
	}
	port->deleteLater();
	return fine;
}

void MainWindow::chooseDataDir()
{
	if (!askToSave(tr("opening another game folder")))
		return;
	QString start = world_ ? world_->dataDir() : QSettings().value("dataDir").toString();
	QString dir = QFileDialog::getExistingDirectory(this, tr("The Ultima 8 folder (with STATIC and USECODE)"), start);
	if (dir.isEmpty())
		return;
	dir = offerCopy(dir);
	QString error;
	if (!loadWorld(dir, QString(), &error))
		QMessageBox::warning(this, tr("U8 Editor"), error);
}

// Asks where to, and copies; the copy's folder, or empty when nothing was made.
static QString copyGame(QWidget *parent, const QString &from)
{
	const QString to = QFileDialog::getSaveFileName(parent, MainWindow::tr("A new folder for the working copy"),
		WorkCopy::suggestion(from), QString(), nullptr, QFileDialog::ShowDirsOnly | QFileDialog::DontConfirmOverwrite);
	if (to.isEmpty())
		return QString();
	QProgressDialog wait(MainWindow::tr("Copying the game..."), MainWindow::tr("Stop"), 0, 1000, parent);
	wait.setWindowModality(Qt::WindowModal);
	QString error;
	const bool ok = WorkCopy::make(from, to, [&](qint64 done, qint64 total) {
		wait.setValue(total ? int(done * 1000 / total) : 1000);
		return !wait.wasCanceled();
	}, &error);
	wait.reset();
	if (!ok)
		QMessageBox::warning(parent, MainWindow::tr("U8 Editor"), error);
	return ok ? to : QString();
}

QString MainWindow::offerCopy(const QString &dir)
{
	QSettings s;
	QStringList known = s.value("folders").toStringList();
	const QString path = QDir(dir).absolutePath();
	// One with originals kept in it has been worked in before.
	const QString last = s.value("dataDir").toString();
	bool worked = known.contains(path) || (!last.isEmpty() && path == QDir(last).absolutePath());
	for (const char *name : {"STATIC", "USECODE"})
		worked = worked || !QDir(World::filePath(path, name)).entryList({"*.orig"}, QDir::Files).isEmpty();
	QString open = dir;
	while (!worked && open == dir && QFileInfo::exists(World::filePath(path, "STATIC/FIXED.DAT")))
	{
		QMessageBox ask(QMessageBox::Question, tr("U8 Editor"), tr("Work in a copy of the game?"), QMessageBox::NoButton, this);
		ask.setInformativeText(tr("Saving changes the files of the folder that is open. With a working copy, %1 stays as it is.").arg(path));
		QPushButton *copy = ask.addButton(tr("Make a Working Copy..."), QMessageBox::AcceptRole);
		ask.addButton(tr("Open This Folder"), QMessageBox::RejectRole);
		ask.setDefaultButton(copy);
		ask.exec();
		if (ask.clickedButton() != copy)
			break;
		// Without a copy after all it asks again: the game itself is not opened unasked.
		if (const QString to = copyGame(this, path); !to.isEmpty())
			open = to;
	}
	known << QDir(open).absolutePath();
	known.removeDuplicates();
	s.setValue("folders", known);
	return open;
}

// A new game begins at the selected item, or where the pointer is.
void MainWindow::askStartHere()
{
	int x, y, z;
	if (!world_ || !view_->standingAt(x, y, z))
	{
		statusBar()->showMessage(tr("Select an item to stand on, or point at a place on the map: the game begins there."), 8000);
		return;
	}
	const Adventure::Start was = Adventure::start(*world_);
	const int map = view_->mapNumber();
	const QString told = was.valid() ? tr("Now it begins at %1, %2, %3 on %4.").arg(was.x).arg(was.y).arg(was.z).arg(Names::mapLabel(was.map))
		: tr("The original's opening, with Devon at the docks, is not played then: this rewrites the script FIRST that begins it.");
	if (QMessageBox::question(this, tr("Start the Game Here"), tr("Begin every new game at %1, %2, %3 on %4?\n\n%5").arg(x).arg(y).arg(z)
		.arg(Names::mapLabel(map), told)) != QMessageBox::Yes)
		return;
	if (editor_->startHere(map, x, y, std::min(z, 249)))
		statusBar()->showMessage(tr("New games begin here once saved. F5 tries it."), 8000);
}

// Who, then a click on the map for where.
void MainWindow::askCharacter()
{
	if (!world_ || view_->mapNumber() < 0)
		return;
	QDialog d(this);
	d.setWindowTitle(tr("Add a Character"));
	auto *form = new QFormLayout(&d);
	auto *name = new QLineEdit;
	name->setPlaceholderText(tr("what looking at them says"));
	auto *look = new QComboBox;
	look->setIconSize(QSize(48, 48));
	// Those the game has people of, and the one picked in Shapes when it can be one.
	QMap<int, QString> shapes;
	for (int m : world_->mapNumbers())
		for (const MapItem &it : world_->map(m).items)
			if (it.source == MapItem::Npc && it.parent < 0 && !it.deleted && !shapes.contains(it.shape))
				shapes.insert(it.shape, tr("as %1").arg(Names::itemName(*world_, m, it)));
	for (const MonsterStats &m : world_->exeTables().monsters)
		if (m.shape && !shapes.contains(m.shape))
			shapes.insert(m.shape, world_->usecode().className(m.shape).toLower());
	if (const int s = shapes_->shape(); s >= 0 && !shapes.contains(s) && !world_->animations(s).isEmpty())
		shapes.insert(s, world_->usecode().className(s).toLower());
	for (auto s = shapes.cbegin(); s != shapes.cend(); ++s)
	{
		const Frame *f = world_->shapes().frame(s.key(), 0);
		look->addItem(f ? QIcon(QPixmap::fromImage(f->image)) : QIcon(), tr("%1 (shape %2)").arg(s.value()).arg(s.key()), s.key());
	}
	look->setCurrentIndex(std::max(0, look->findData(shapes_->shape())));
	auto *note = new QLabel(tr("They get statistics like a townsman's, or the monster's, and a script of their own that says the "
		"name; Map > Conversation or the Usecode tab give them more to say. Then click on the map for where they stand."));
	note->setWordWrap(true);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	buttons->button(QDialogButtonBox::Ok)->setText(tr("Place"));
	form->addRow(tr("Name"), name);
	form->addRow(tr("Looks like"), look);
	form->addRow(note);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	if (d.exec() != QDialog::Accepted || look->currentIndex() < 0)
		return;
	const int shape = look->currentData().toInt();
	const QString who = name->text();
	tabs_->setCurrentWidget(view_);
	view_->startPlacing(shape, 0);
	picked_ = [this, shape, who](const MapItem &at) {
		const int item = editor_->addCharacter(view_->mapNumber(), at.x, at.y, at.z, shape, who);
		if (item >= 0)
			goToItem(view_->mapNumber(), item, true);
	};
}

QVector<FileView *> MainWindow::fileViews() const { return {texts_, rolls_, anims_, art_, colours_}; }

// Another one like the selected character, beside them.
void MainWindow::copyCharacter()
{
	if (onlyEdited())
		return;
	const int map = view_->mapNumber(), item = view_->selected();
	if (!world_ || map < 0 || item < 0 || world_->map(map).items[item].source != MapItem::Npc || world_->map(map).items[item].parent >= 0
		|| world_->map(map).items[item].record < World::FirstNpc)
	{
		statusBar()->showMessage(tr("Select a character on the map first, and not the Avatar."), 8000);
		return;
	}
	if (!finishTyping(tr("The character was not copied.")))
		return;
	bool ok = false;
	const QString name = QInputDialog::getText(this, tr("Copy a Character"),
		tr("%1's looks, statistics and things, for someone new, whose script says only their name:").arg(Names::itemName(*world_, map, world_->map(map).items[item])),
		QLineEdit::Normal, QString(), &ok);
	if (!ok)
		return;
	if (const int added = editor_->copyCharacter(map, item, std::max(64, view_->snap()), 0, name); added >= 0)
		goToItem(map, added, true);
}

// The Avatar's name and progress (AVATAR.DAT); the statistics themselves are in the Item panel.
void MainWindow::editAvatar()
{
	if (!world_)
		return;
	QByteArray data = world_->avatarData();
	if (data.size() != World::AvatarBytes)
	{
		QMessageBox::information(this, tr("The Avatar"), tr("The saved game has no AVATAR.DAT."));
		return;
	}
	QDialog d(this);
	d.setWindowTitle(tr("The Avatar"));
	auto *form = new QFormLayout(&d);
	auto *name = new QLineEdit(Language::fromCp437(QByteArray(data.constData() + World::AvatarName, qstrnlen(data.constData() + World::AvatarName, World::AvatarNameBytes))));
	name->setMaxLength(World::AvatarNameBytes - 1);
	name->setEnabled(!world_->startsNewGames());
	form->addRow(tr("Name"), name);
	QSpinBox *points[3];
	const QString what[] = {tr("Strength"), tr("Intelligence"), tr("Dexterity")};
	for (int i = 0; i < 3; i++)
	{
		points[i] = new QSpinBox;
		points[i]->setRange(0, World::PointsForOneMore - 1);
		points[i]->setValue(read16(data.constData() + i * 2));
		points[i]->setSuffix(tr(" of %1").arg(int(World::PointsForOneMore)));
		form->addRow(tr("%1, to the next").arg(what[i]), points[i]);
	}
	auto *note = new QLabel((world_->startsNewGames() ? tr("New games begin from this saved game, and the player gives the name then. ") : QString())
		+ tr("Using a statistic counts towards one more of it. The statistics themselves are in the Item panel, with the Avatar selected."));
	note->setWordWrap(true);
	form->addRow(note);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	form->addRow(buttons);
	connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	if (d.exec() != QDialog::Accepted)
		return;
	for (int i = 0; i < 3; i++)
	{
		data[i * 2] = char(points[i]->value() & 0xff);
		data[i * 2 + 1] = char(points[i]->value() >> 8);
	}
	if (name->isEnabled() && name->isModified())
	{
		QString error;
		const QByteArray said = Language::encode(name->text().trimmed(), Scenes::knownLetters(), false, &error);
		if (!error.isEmpty() || said.size() >= World::AvatarNameBytes)
		{
			QMessageBox::warning(this, tr("The Avatar"), error.isEmpty() ? tr("The name is too long.") : error);
			return;
		}
		data.replace(World::AvatarName, World::AvatarNameBytes, said.leftJustified(World::AvatarNameBytes, '\0'));
	}
	editor_->editAvatar(data);
}

// The selected character's conversation, as a form.
void MainWindow::editTalk()
{
	if (onlyEdited())
		return;
	const int map = view_->mapNumber(), item = view_->selected();
	if (!world_ || map < 0 || item < 0 || world_->map(map).items[item].source != MapItem::Npc || world_->map(map).items[item].parent >= 0
		|| world_->map(map).items[item].record < World::FirstNpc)
	{
		statusBar()->showMessage(tr("Select a character on the map first, and not the Avatar."), 8000);
		return;
	}
	const MapItem it = world_->map(map).items[item];
	const int classId = world_->classOf(it);
	const QString who = Names::itemName(*world_, map, it);
	if (!finishTyping(tr("The conversation was not opened.")))
		return;
	if (!world_->usecode().hasClass(classId))
	{
		QMessageBox::information(this, tr("Conversation"), tr("%1 has no script yet. Make one with Usecode in the Item panel first.").arg(who));
		return;
	}
	Talk talk;
	if (!Talk::read(world_->usecode(), classId, &talk) && Talk::there(world_->usecode(), classId)
		&& QMessageBox::warning(this, tr("Conversation"), tr("%1 has a conversation written as a script, which this form cannot show. "
			"Write a new one in its place?").arg(who), QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
		return;
	TalkDialog d(*world_, who, talk, this);
	if (d.exec() != QDialog::Accepted)
		return;
	QByteArray file;
	UcNotes notes;
	QString why;
	if (!d.talk().write(world_->usecode(), world_->ucNotes(), classId, &file, &notes, &why))
		QMessageBox::warning(this, tr("Conversation"), why);
	else
		editor_->editUsecode(classId, file, notes, tr("Change what %1 says").arg(who));
}

void MainWindow::takeCharacterAway()
{
	if (onlyEdited())
		return;
	const int map = view_->mapNumber(), item = view_->selected();
	if (!world_ || map < 0 || item < 0 || world_->map(map).items[item].source != MapItem::Npc)
	{
		statusBar()->showMessage(tr("Select a character on the map first."), 8000);
		return;
	}
	if (editor_->removeCharacter(map, item))
		panel_->showItem(world_.get(), map, -1);
}

void MainWindow::askEmptyWorld()
{
	if (!world_)
		return;
	if (QMessageBox::warning(this, tr("Empty the World"), tr("Take everything off every map, and every character but the Avatar?\n\n"
		"What stays: the Avatar, the egg that begins the game, the shapes, globs, scripts and sounds. A new game then begins where the "
		"Avatar stands, unless Start the Game Here chose a place. It is one step to undo, and nothing is written before you save."),
		QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes)
		editor_->emptyWorld();
}

void MainWindow::askWorkingCopy()
{
	if (!world_ || !askToSave(tr("making the copy")))
		return;
	const QString to = copyGame(this, world_->dataDir());
	if (to.isEmpty())
		return;
	QSettings s;
	s.setValue("folders", s.value("folders").toStringList() << to);
	QString error;
	if (!loadWorld(to, QString(), &error))
		QMessageBox::warning(this, tr("U8 Editor"), error);
}

void MainWindow::chooseSave()
{
	if (!world_)
		return chooseDataDir();
	if (!askToSave(tr("opening another saved game")))
		return;
	QString start = QDir(world_->dataDir()).filePath("SAVEGAME");
	if (!QDir(start).exists())
		start = QDir(portHome()).filePath("SAVEGAME");
	QString path = QFileDialog::getOpenFileName(this, tr("A saved game"), start, tr("Saved games (U8SAVE.* u8save.*);;All files (*)"));
	if (path.isEmpty())
		return;
	QString error;
	if (!loadWorld(world_->dataDir(), path, &error))
		QMessageBox::warning(this, tr("U8 Editor"), error);
}

void MainWindow::exportView()
{
	QString path = QFileDialog::getSaveFileName(this, tr("Export View"),
		QStringLiteral("map%1.png").arg(view_->mapNumber()), tr("PNG images (*.png)"));
	if (path.isEmpty())
		return;
	QImage img = tabs_->currentWidget() == graph_ ? graph_->grab().toImage() : view_->grabView();
	if (!img.save(path))
		QMessageBox::warning(this, tr("U8 Editor"), tr("Could not write %1").arg(path));
}

void MainWindow::updateTitle()
{
	QString title = tr("U8 Editor");
	if (world_ && view_->mapNumber() >= 0)
		title = QStringLiteral("%1 — %2").arg(TransitionGraph::mapLabel(view_->mapNumber()), title);
	if (world_ && !world_->saveSource().isEmpty())
		title += QStringLiteral(" [%1]").arg(QFileInfo(world_->saveSource()).fileName());
	if (world_ && world_->dirty())
		title.prepend(QStringLiteral("* "));
	setWindowTitle(title);
}

// A translated copy of the English game folder (TranslateDialog); then, if wanted, open it.
void MainWindow::applyTranslation()
{
	TranslateDialog dialog(world_ ? world_->dataDir() : QString(), this);
	if (dialog.exec() != QDialog::Accepted || dialog.made().isEmpty())
		return;
	if (QMessageBox::question(this, tr("Apply a Translation"), tr("Open the new folder in the editor?"))
		!= QMessageBox::Yes || !askToSave(tr("opening the new folder")))
		return;
	QString error;
	if (!loadWorld(dialog.made(), QString(), &error))
		QMessageBox::warning(this, tr("U8 Editor"), error);
}
