#pragma once

#include <functional>

#include <QMainWindow>

#include <memory>

#include "data/world.h"
#include "ui/maprender.h"

class QAction;
class QComboBox;
class QDialog;
class QDockWidget;
class QLabel;
class QSlider;
class QSpinBox;
class QTabWidget;
class QTreeWidget;
class Editor;
class FlagsView;
class GameDataView;
class ItemList;
class GlobEditor;
class GlobPicker;
class ItemPanel;
class MapView;
class ManualView;
class LiveLink;
class Minimap;
class ScenesView;
class SearchPanel;
class ShapeBrowser;
class TransitionGraph;
class UsecodeView;

class MainWindow : public QMainWindow
{
	Q_OBJECT

public:
	MainWindow();
	~MainWindow() override;

	// Loads the game's data; on failure says why and returns false.
	bool loadWorld(const QString &dataDir, const QString &savePath, QString *error);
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
	// The last save of this home folder but the one a new game starts from; empty for none.
	static QString lastSave(const QString &home);
	QTabWidget *tabs() const { return tabs_; }
	UsecodeView *usecodeView() const { return usecodeView_; }
	GlobPicker *globPicker() const { return globPicker_; }
	// Puts the shape down where the open tab is: in the glob being edited, else on the map.
	void placeShape(int shape, int frame);
	// Opens a glob in the Glob Editor tab (-1: a new one).
	void editGlob(int glob, int item = -1);
	GlobEditor *globEditor() const { return globEditor_; }
	ScenesView *scenesView() const { return scenes_; }
	void showDetails(int map, int item);
	// The manual, at the section with this anchor (empty: the top).
	void showManual(const QString &anchor);
	// Search the Game: the window that searches every map, with query in it when not empty.
	void showSearch(const QString &query = QString());
	SearchPanel *searchPanel() const { return search_; }
	ItemList *itemList() const { return itemList_; }
	// The selected glob egg (or the egg of the selected glob item) as items of their own, after
	// asking; ask false does it without (for tests).
	void breakApartGlob(bool ask = true);
	// The selected fixed items as glob eggs, one a region, after saying what will happen; ask
	// false does it without (for tests).
	void makeGlobs(bool ask = true);
	void setRoof(int z);
	const World *world() const { return world_.get(); }
	// Writes the changes; false (after saying why) when that failed.
	bool save();

	// The port's own home folder and the data folder it remembers (platform/matoya/home.c).
	static QString portHome();
	static QString portDataDir();

protected:
	void closeEvent(QCloseEvent *) override;

private:
	void applyTranslation();
	void buildMenus();
	void buildDocks();
	void fillMapList();
	void askNewMap();
	// The globs as pictures, in a window of their own.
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
	void exportNames();
	void importNames();
	// Who stands on the map, by name, to tell maps apart.
	QString peopleOn(int map) const;

	std::unique_ptr<World> world_;
	Editor *editor_;
	MapView *view_;
	Minimap *minimap_;
	TransitionGraph *graph_;
	FlagsView *flags_ = nullptr;
	GameDataView *gameData_;
	ShapeBrowser *shapes_;
	QTabWidget *tabs_;
	QTreeWidget *maps_;
	ItemPanel *panel_;
	SearchPanel *search_;
	QWidget *searchWindow_;
	ItemList *itemList_;
	QDockWidget *itemsDock_;
	GlobPicker *globPicker_ = nullptr;
	QWidget *globWindow_ = nullptr;
	GlobEditor *globEditor_ = nullptr;
	ManualView *manual_ = nullptr;
	ScenesView *scenes_ = nullptr;
	std::function<void(const MapItem &)> picked_;	// a click on the map is a place for this, not an item
	UsecodeView *usecodeView_;
	QDockWidget *details_;
	QLabel *status_;
	QLabel *zoomLabel_;
	LiveLink *live_;
	QLabel *liveLabel_;
	QAction *follow_ = nullptr, *showState_ = nullptr;
	QPoint followed_;			// where the Avatar was when the view last went there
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
