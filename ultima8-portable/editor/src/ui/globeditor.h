// The Glob Editor tab: what a glob egg puts down (a record of GLOB.FLX), drawn in its 512-unit
// region, to change item by item; and new globs. Each change is one step to undo.
#pragma once

#include <QVector>
#include <QWidget>

#include "data/world.h"

class Editor;
class QLabel;
class QPushButton;
class QSpinBox;
class QTreeWidget;

// The region with the glob's items. Items are as for an egg at 0, 0, 0: x and y are 1 to 511, odd.
class GlobCanvas : public QWidget
{
	Q_OBJECT

public:
	explicit GlobCanvas(QWidget *parent = nullptr);
	// Shows these items, keeping the selection where it still fits.
	void setItems(const World *world, const QVector<MapItem> &items);
	const QVector<MapItem> &items() const { return items_; }
	const QVector<int> &selection() const { return selection_; }
	void setSelection(const QVector<int> &items);
	void startPlacing(int shape, int frame);
	void stopPlacing();
	bool placing() const { return placing_; }
	void setPlaceBlock(QSize block) { block_ = block; }
	void setSnap(int units) { snap_ = units; }
	void deleteSelected();
	void copySelected();
	// Zooms so that all of it shows.
	void fit();
	QPoint widgetAt(int x, int y, int z) const;
	QSize sizeHint() const override { return QSize(640, 520); }

signals:
	// The user changed the items to these; select these of them.
	void edited(const QVector<MapItem> &items, const QVector<int> &select, const QString &what);
	void selectionChanged();
	void status(const QString &text);

protected:
	void paintEvent(QPaintEvent *) override;
	void mousePressEvent(QMouseEvent *) override;
	void mouseMoveEvent(QMouseEvent *) override;
	void mouseReleaseEvent(QMouseEvent *) override;
	void mouseDoubleClickEvent(QMouseEvent *e) override { mousePressEvent(e); }
	void wheelEvent(QWheelEvent *) override;
	void keyPressEvent(QKeyEvent *) override;
	void resizeEvent(QResizeEvent *) override;
	void leaveEvent(QEvent *) override;

private:
	QPointF toRegion(QPointF widget) const;	// screen pixels, the region's corner at 0, 0
	int pick(QPointF widget) const;
	void updatePlacement(QPointF widget);
	QVector<MapItem> placement() const;
	QVector<MapItem> moved(int dx, int dy, int dz) const;
	void moveSelected(int dx, int dy, int dz);

	const World *world_ = nullptr;
	QVector<MapItem> items_;
	QVector<int> selection_;
	qreal zoom_ = 2;
	QPointF center_;
	bool fitted_ = true;		// zoomed to fit; stays so when the size changes
	int snap_ = 32;
	enum Drag { None, Pan, Move } drag_ = None;
	bool dragged_ = false;
	QPointF pressAt_, pressCenter_;
	int dx_ = 0, dy_ = 0, dz_ = 0;
	bool placing_ = false, placeValid_ = false;
	MapItem place_;
	int lift_ = 0;
	QSize block_ = QSize(3, 3);
};

class GlobEditor : public QWidget
{
	Q_OBJECT

public:
	explicit GlobEditor(Editor *editor, QWidget *parent = nullptr);
	void setWorld(const World *world);
	// Opens a glob, with one of its items selected.
	void openGlob(int glob, int item = -1);
	int glob() const { return glob_; }
	// A free glob opened, empty or with the items of the one open; false when none is free.
	bool newGlob(bool copy);
	// The glob egg selected on the map, or -1.
	void setEgg(int map, int egg);
	// Globs or items changed: show the open one again.
	void reload();
	GlobCanvas *canvas() const { return canvas_; }

signals:
	void placeRequested(int glob);
	void pickRequested();
	void copyForEggRequested();
	void status(const QString &text);

private:
	void change(const QVector<MapItem> &items, const QVector<int> &select, const QString &what);
	void fillList();
	void updateFields();
	void fieldChanged(int field, int value);

	Editor *editor_;
	const World *world_ = nullptr;
	int glob_ = -1;
	int eggMap_ = -1, egg_ = -1;
	bool filling_ = false;
	GlobCanvas *canvas_;
	QSpinBox *number_;
	QLabel *info_;
	QTreeWidget *list_;
	QSpinBox *fields_[5];	// shape, frame, x, y, z
	QPushButton *copy_, *copyForEgg_, *place_, *remove_, *duplicate_;
};
