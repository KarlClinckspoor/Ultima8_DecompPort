#pragma once

#include <functional>

#include <QElapsedTimer>
#include <QMainWindow>

#include <memory>

#include "data/clip.h"
#include "data/globfit.h"
#include "data/importmap.h"
#include "data/modfile.h"
#include "data/recovery.h"
#include "data/world.h"
#include "ui/maprender.h"

class QAction;
class QComboBox;
class QDialog;
class QDockWidget;
class QFileSystemWatcher;
class QFrame;
class QLabel;
class QPushButton;
class QSlider;
class QSpinBox;
class QTabWidget;
class QTimer;
class QToolButton;
class QUndoGroup;
class QTreeWidget;
class ChangesView;
class CheckView;
class Editor;
class FlagsView;
class GameDataView;
class ItemList;
class GlobEditor;
class GlobPicker;
class ItemPanel;
class MapView;
class ManualView;
class LiveEdits;
class ScenePreview;
class LiveLink;
class Minimap;
class ScenesView;
class SearchPanel;
class ShapeBrowser;
class TransitionGraph;
class UsecodeView;
class VoicesView;
class Workspaces;
class QSplitter;
class FilmView;
class SoundsView;
class AnimView;
class ArtView;
class ColoursView;
class FileView;
class TextsView;
class RollsView;

class MainWindow : public QMainWindow
{
	Q_OBJECT

public:
	MainWindow();
	~MainWindow() override;

	// Loads the game's data; on failure says why and returns false.
	// work: files to take in place of the disk's, not saved yet (a mod put on the game).
	bool loadWorld(const QString &dataDir, const QString &savePath, QString *error, const World::Recovered *work = nullptr);
	bool openMap(int map);
	// Begins an empty map and shows it; false when the number is taken or no map's.
	// Runs the port and leaves it running; false, with what it said, when it stops at once with an error.
	static bool startPort(const QString &program, const QStringList &args, const QString &log, QString *error,
		const QString &token = QString());
	bool newMap(int map, const QString &name = QString());
	void goToItem(int map, int item, bool details);
	MapView *mapView() const { return view_; }
	TransitionGraph *graph() const { return graph_; }
	ItemPanel *itemPanel() const { return panel_; }
	GameDataView *gameData() const { return gameData_; }
	ShapeBrowser *shapeBrowser() const { return shapes_; }
	Editor *editor() const { return editor_; }
	LiveLink *live() const { return live_; }
	LiveEdits *liveEdits() const { return liveEdits_; }
	// The switch above the map while a game runs: the map is the running game itself, and what is done on it is
	// done there; or it is the edited saved game. False when the game cannot be shown.
	bool showRunning(bool on);
	void buildPreview();
	bool showsRunning() const { return running_; }
	// What the map shows: the edited world or the running game's.
	const World *shown() const { return running_ ? runningWorld_.get() : world_.get(); }
	// The last save of this home folder but the one a new game starts from; empty for none.
	static QString lastSave(const QString &home);
	Workspaces *tabs() const { return tabs_; }
	UsecodeView *usecodeView() const { return usecodeView_; }
	GlobPicker *globPicker() const { return globPicker_; }
	// Puts the shape down where the open tab is: in the glob being edited, else on the map.
	void placeShape(int shape, int frame);
	// Opens a glob in the Globs tab (-1: a new one).
	void editGlob(int glob, int item = -1);
	GlobEditor *globEditor() const { return globEditor_; }
	ScenesView *scenesView() const { return scenes_; }
	ScenePreview *scenePreview() const { return preview_; }
	VoicesView *voicesView() const { return voices_; }
	FilmView *filmView() const { return films_; }
	AnimView *animView() const { return anims_; }
	ArtView *artView() const { return art_; }
	ColoursView *coloursView() const { return colours_; }
	TextsView *textsView() const { return texts_; }
	RollsView *rollsView() const { return rolls_; }
	SoundsView *tunesView() const { return tunes_; }
	SoundsView *effectsView() const { return effects_; }
	void showDetails(int map, int item);
	// The manual, at the section with this anchor (empty: the top).
	void showManual(const QString &anchor);
	// Search the Game: the window that searches every map, with query in it when not empty.
	void showSearch(const QString &query = QString());
	// Mod > Check the Mod: checks, and shows the list.
	void checkMod();
	CheckView *checkView() const { return check_; }
	// The selected items to the clipboard; cut takes them off the map too.
	void copyItems(bool cut);
	// What is on the clipboard under the pointer, to be put down with a click; or at once, where it was copied.
	void pasteItems(bool same);
	// Brings a map as planned, and shows it; false after saying why.
	bool importMap(const MapImport &plan);
	// Mod > What Changed: compares with the original, and shows the list.
	void showChanges();
	ChangesView *changesView() const { return changes_; }
	// Writes the mod to a file; false after saying why.
	bool exportMod(const QString &path, const Mod::Info &info);
	// Puts a mod on the open game, to be saved; false after saying why. ask false does it without (for tests).
	bool applyMod(const QString &path, bool ask = true);
	// The mods that come with the editor, to put on from a list; and where they are, empty when there are none.
	void showMods();
	static QString modsFolder();
	// Games that the player starts can join (LiveLink::offer).
	void offerLink();
	SearchPanel *searchPanel() const { return search_; }
	ItemList *itemList() const { return itemList_; }
	// The selected glob egg (or the egg of the selected glob item) as items of their own, after
	// asking; ask false does it without (for tests).
	void breakApartGlob(bool ask = true);
	// The selected fixed items as glob eggs, one a region, after saying what will happen; ask
	// false does it without (for tests).
	void makeGlobs(bool ask = true);
	void setRoof(int z);
	// A folder opened for the first time: whether to work in a copy of it. The folder to open.
	QString offerCopy(const QString &dir);
	const World *world() const { return world_.get(); }
	// Writes the changes; false (after saying why) when that failed.
	bool save();

	// How to answer for work an earlier editor left; not set, the user is asked.
	enum class Left { Recover, Discard, Later };
	void setLeftWork(std::function<Left(const Recovery::Kept &)> answer) { leftWork_ = std::move(answer); }
	// Keeps the work not saved yet (Recovery) now, rather than a little after a change.
	void keepWork();
	// Looks whether another program changed the open game's files, and says so over the tabs.
	void lookAtFiles();
	// What is said there; empty when nothing is.
	QString notice() const;

	// The port's own home folder and the data folder it remembers (platform/matoya/home.c).
	static QString portHome();
	static QString portDataDir();

protected:
	void closeEvent(QCloseEvent *) override;

private:
	void gameJoined();
	void applyTranslation();
	void buildNotice();
	void showNotice(const QString &text, bool files);
	void watchFiles();
	void loadAgain();
	Left askLeftWork(const Recovery::Kept &kept);
	void buildMenus();
	void buildDocks();
	void resetLayout();
	void showPanel(QDockWidget *panel);
	void showPanels();
	void askWorkingCopy();
	void askStartHere();
	void editTalk();
	void copyCharacter();
	void toFront(QDockWidget *dock);
	QDockWidget *front_ = nullptr;	// the last put in front
	void editAvatar();
	void askCharacter();
	void takeCharacterAway();
	void askEmptyWorld();
	void fillMapList();
	void askNewMap();
	// The globs as pictures, beside the map or the Globs tab.
	void showGlobs();
	// The glob egg selected, or the one that put down the selected item; -1 for none.
	int selectedGlobEgg() const;
	void updateMapRow(int map);
	void applyOptions();
	void chooseDataDir();
	void chooseSave();
	void exportView();
	void updateTitle();
	bool askToSave(const QString &before);
	void mapChanged(int map, int item);
	void editAction(int action);
	// Starts the port on a new game made from what was saved, with the link to it. When one is running it
	// asks about it first.
	void testInPort();
	bool startGame();
	// The Avatar is put there: in the running game, or in one started for it.
	void playFrom(int map, int x, int y, int z);
	void openLastSave();
	void liveMoved();
	void showLive();
	void buildLiveBar();
	void updateRunning();
	void showScripts();
	// goToItem for an item of what the map shows, the running game's too.
	void goToShown(int map, int item);
	// Where the item in the Item window is in the running game, told there.
	void showInGame();
	void chooseUndo();
	// Says that this is for the edited save, while the map is the running game.
	bool onlyEdited();
	// The map's selection when it holds item on map, else just item.
	QVector<int> selectionWith(int map, int item) const;
	// The items on this map that go with the selected one: the doors a key opens, a door's keys,
	// a teleport egg's partner.
	void updateRelated();
	// Names changed (given, read from a file, full or not): show them again.
	void namesChanged();
	// The size and flags of a shape (TYPEFLAG.DAT), in a dialog.
	void editShapeProperties(int shape, int frame);
	// The shape's frames, in the sprite editor (a window of its own).
	void editSprite(int shape, int frame);
	QVector<FileView *> fileViews() const;
	void exportNames();
	void importNames();
	// Who stands on the map, by name, to tell maps apart.
	QString peopleOn(int map) const;

	std::unique_ptr<World> world_;
	Recovery recovery_;
	std::function<Left(const Recovery::Kept &)> leftWork_;
	QTimer *keepSoon_ = nullptr, *lookSoon_ = nullptr;
	QFileSystemWatcher *watcher_ = nullptr;
	QFrame *notice_ = nullptr;
	QLabel *noticeText_ = nullptr;
	QPushButton *noticeLoad_ = nullptr;
	QStringList known_;			// files changed by another program that the user was told of
	Editor *editor_;
	MapView *view_;
	Minimap *minimap_;
	TransitionGraph *graph_;
	FlagsView *flags_ = nullptr;
	GameDataView *gameData_;
	ShapeBrowser *shapes_;
	Workspaces *tabs_;
	QWidget *shapesPage_ = nullptr;
	QSplitter *globPage_ = nullptr;		// the globs as pictures, and the one open
	QDockWidget *shapesDock_ = nullptr, *globsDock_ = nullptr;
	bool panelsShown_ = false;		// the map's panels are there; else they are:
	QList<QDockWidget *> mapPanels_;
	QDockWidget *mapFront_ = nullptr;
	QTreeWidget *maps_;
	ItemPanel *panel_;
	SearchPanel *search_;
	QWidget *searchWindow_;
	void pasted(int dx, int dy, int dz);
	Clip pasting_;
	QVector<QAction *> clipActions_;	// only with the map in front: elsewhere the keys are the text's
	void askImportMap();
	void askExportMod();
	void askApplyMod();
	// What is being typed in the usecode's Source page and in a scene becomes part of the world; false
	// (after saying why, which begins with what) when it has a mistake.
	bool finishTyping(const QString &what);
	void takeInField();
	ChangesView *changes_ = nullptr;
	QWidget *changesWindow_ = nullptr;
	CheckView *check_ = nullptr;
	QWidget *checkWindow_ = nullptr;
	ItemList *itemList_;
	QDockWidget *itemsDock_;
	GlobFit fit_;		// learnt when the game is loaded
	int paintMap_ = -1;	// the map last painted on
	GlobPicker *globPicker_ = nullptr;
	GlobEditor *globEditor_ = nullptr;
	ManualView *manual_ = nullptr;
	ScenesView *scenes_ = nullptr;
	VoicesView *voices_ = nullptr;
	FilmView *films_ = nullptr;
	AnimView *anims_ = nullptr;
	ArtView *art_ = nullptr;
	ColoursView *colours_ = nullptr;
	TextsView *texts_ = nullptr;
	RollsView *rolls_ = nullptr;
	SoundsView *tunes_ = nullptr, *effects_ = nullptr;
	std::function<void(const MapItem &)> picked_;	// a click on the map is a place for this, not an item
	UsecodeView *usecodeView_;
	QDockWidget *details_;
	QLabel *status_;
	QLabel *zoomLabel_;
	LiveLink *live_;
	QLabel *liveLabel_;
	LiveEdits *liveEdits_;
	QUndoGroup *undoGroup_;
	QFrame *liveBar_ = nullptr;
	ScenePreview *preview_ = nullptr;		// plays a scene on the map
	QToolButton *liveEdited_ = nullptr, *liveRunning_ = nullptr;
	QLabel *liveSays_ = nullptr;
	bool running_ = false;
	std::unique_ptr<World> runningWorld_;	// the running game's items, with the files it runs from
	QByteArray runningFrames_;
	QByteArray runningNow_;		// the memory it was last made from
	QElapsedTimer listedAt_;
	std::unique_ptr<Usecode> playedCode_;	// what the running game was started with
	QElapsedTimer peopleAt_;
	qint64 peopleTook_ = 0;
	QVector<int> toSelect_;		// new items, to be selected when the state has them
	QAction *follow_ = nullptr, *showState_ = nullptr;
	QPoint followed_;			// where the Avatar was when the view last went there
	int followedMap_ = -1;		// and on which map; -1 to go there whatever map is open
	bool followPaused_ = false;	// off only because another map was opened, not by the user's choice
	bool saidRunning_ = false;		// that changed scripts and a game in progress do not go together
	QString testHome_;			// the last game's home folder
	QSpinBox *roof_;
	QComboBox *snap_;
	QAction *fixed_, *nonFixed_, *globs_, *npcs_, *eggs_, *invisible_, *ranges_, *labels_, *heights_, *collision_, *globBorders_, *playerView_;
	QAction *xray_, *fullNames_;
	QSpinBox *xrayHeight_, *xrayRadius_;
	QSlider *xrayOpacity_[4];
	QSlider *opacity_[4];
	bool fillingList_ = false;
	bool graphStale_ = false;
};
