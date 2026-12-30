// The map: drag to pan, wheel to zoom, click an item for its details. The selected items can be
// dragged to move them (with Shift, up and down), Ctrl+click and Ctrl+drag select several, a
// right-click lists everything at and around the pointer, and a shape from the browser can be
// placed.
#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QMap>
#include <QPoint>
#include <QSet>
#include <QWidget>

#include "data/clip.h"
#include "data/globfit.h"
#include "ui/maprender.h"

// What a running game shows on the map: where the Avatar and the screen are, and the items that are not
// as the map has them (LiveLink).
struct LiveOverlay
{
	int map = -1;
	int x = 0, y = 0, z = 0;		// the Avatar
	int cx = 0, cy = 0, cz = 0;		// the camera
	QVector<MapItem> items;
	QVector<MapItem> gone;			// the map's that are not where it has them
	struct Said
	{
		int x, y, z;		// the top of who says it
		QString text;
	};
	QVector<Said> said;
	QString caption;				// what plays, along the bottom of the view
	bool preview = false;			// no game's: a scene the editor plays (MapRender::setCast has its characters)
	qreal faded = 0;				// how far the screen is, to black or white
	bool white = false;
};

class MapView : public QWidget
{
	Q_OBJECT

public:
	enum EditAction { Delete, Duplicate, Flip, NextFrame, PrevFrame };

	explicit MapView(QWidget *parent = nullptr);

	void openMap(const World &world, int map);
	// The map's items changed: draw it again, keeping the view where it is.
	void refresh();
	// The same for the running game's map, which changes several times a second: the small picture of the whole
	// map is made again only now and then.
	void refreshRunning();
	void clear();
	int mapNumber() const { return render_.mapNumber(); }
	const MapRender &render() const { return render_; }

	void setOptions(const LayerOptions &o);
	const LayerOptions &options() const { return options_; }
	// Seeing through what is above a height around the pointer; its center follows the mouse.
	void setXRay(const XRay &x);
	const XRay &xray() const { return xray_; }
	// Moves go in steps of this many world units (1 for none).
	void setSnap(int units) { snap_ = std::max(1, units); }
	int snap() const { return snap_; }

	// Placing: a shape follows the mouse; a click asks for it to be put there. The wheel raises
	// and lowers it (Ctrl+wheel zooms). A generic shape (floors, ground) is placed as a block of
	// columns x rows copies, side by side.
	void startPlacing(int shape, int frame, int quality = 0);
	// The same for copied items: they follow the mouse as they lie to each other, and a click asks for
	// them there. Glob eggs move by whole 512-unit regions, or their globs' items would shift.
	void startPasting(const Clip &clip);
	// Painting with globs: one glob egg to a 512-unit square, at a height of its own whatever is under
	// the pointer. A drag paints the squares it passes, with Shift the rectangle from where it began; the
	// squares are asked for when the button is let go. Of several globs each square gets one by chance. The
	// wheel changes the height, and Ctrl+click takes the glob and the height from the map.
	void startPainting(int eggShape, const QVector<int> &globs, int height, bool replace);
	// The same while painting: other globs (none: as they were), another height or rule.
	void setPaint(const QVector<int> &globs, int height, bool replace);
	// What goes beside what, for fitting and for the suggestions: ] and [ show one after the other in the
	// square under the pointer, to paint with a click, and F asks for all of them.
	void setFit(const GlobFit *fit) { fit_ = fit; }
	// Fitting: each square gets a glob, and its height, that goes with those around it; of the brush's when
	// it has several, else of any. Where nothing is known to fit, it gets the brush's as without.
	void setFitting(bool on);
	bool fitting() const { return fitting_; }
	bool painting() const { return painting_; }
	int paintHeight() const { return paintHeight_; }
	// The height most glob eggs in view are at, or -1 when there is none.
	int usualGlobHeight() const;
	// The eggs the button would leave if let go now.
	QVector<MapItem> stroke() const;
	// How far they would move from where they were copied; false when the pointer is off the map.
	bool pasteMove(int &dx, int &dy, int &dz) const;
	// Where the player's view is drawn from: what is being placed, else the selected item, else
	// what is under the pointer. False when there is no such place.
	bool standingAt(int &x, int &y, int &z) const;
	void stopPlacing();
	// Drawn over the map it is on; none with map -1.
	void setLive(const LiveOverlay &live);
	const LiveOverlay &live() const { return live_; }
	// A scene the editor plays: its characters, in place of those items of the map.
	void setCast(const QVector<MapItem> &cast, const QSet<int> &hidden);
	// A mouse button is held or a shape is being placed: no time to change the map.
	bool busy() const { return drag_ != None || placing_; }
	bool placing() const { return placing_; }
	void setPlaceBlock(QSize columnsRows);
	// The items a click would place now (empty when the pointer is off the map).
	QVector<MapItem> placement() const;
	int placeLift() const { return placeLift_; }

	qreal zoom() const { return zoom_; }
	void setZoom(qreal zoom, QPointF anchor = QPointF(-1, -1));
	void zoomBy(qreal factor) { setZoom(zoom_ * factor); }
	void fitMap();
	// The view's middle, in screen pixels of the map.
	QPointF center() const { return center_; }
	void centerOn(QPointF screen);
	void showItem(int item, bool select);

	// The selection: the primary item (shown in the Item window) and any others with it.
	int selected() const { return selected_; }
	const QVector<int> &selection() const { return selection_; }
	// Selects one item (or none, with -1).
	void select(int item);
	// Makes item the primary one, keeping the others when it is one of them.
	void setPrimary(int item);
	void setSelection(const QVector<int> &items, int primary);
	void toggleSelected(int item);
	// Items drawn as related to the selection (outlined in cyan).
	void setRelated(const QVector<int> &items);
	// An item named in a list being looked at, drawn highlighted.
	void setHighlight(int item);
	QRectF visibleArea() const;

	// The whole map, small, as the overview and minimap use it.
	const QImage &overview() const { return overview_; }
	qreal overviewScale() const { return overviewScale_; }
	// The view as it is drawn, for saving.
	QImage grabView();

	QSize sizeHint() const override { return QSize(800, 600); }

signals:
	// The user made item the primary one (or cleared the selection, with -1).
	void itemClicked(int item);
	void selectionChanged();
	// Move the selection by this much.
	void moveRequested(int dx, int dy, int dz);
	void placeRequested(const QVector<MapItem> &items);
	void pasteRequested(int dx, int dy, int dz);
	void placingStopped();
	void paintRequested(const QVector<MapItem> &eggs);
	void paintPicked(int glob, int height);
	void paintHeightChanged(int height);
	void fitsRequested(int square);
	void actionRequested(int action);
	// Play the game with the Avatar here.
	void playRequested(int x, int y, int z);
	void viewChanged();
	void overviewChanged();
	void status(const QString &text);

protected:
	void paintEvent(QPaintEvent *) override;
	void mousePressEvent(QMouseEvent *) override;
	void mouseMoveEvent(QMouseEvent *) override;
	void mouseReleaseEvent(QMouseEvent *) override;
	void wheelEvent(QWheelEvent *) override;
	void keyPressEvent(QKeyEvent *) override;
	void resizeEvent(QResizeEvent *) override;
	void leaveEvent(QEvent *) override;
	// The tooltip: what the item under the pointer goes by (Names::itemName).
	bool event(QEvent *) override;

private:
	void draw(QPainter &p, QSize size);
	void drawLive(QPainter &p) const;
	void drawSaid(QPainter &p) const;
	// The running game's item drawn at the pointer, or -1.
	int liveAt(QPointF widget) const;
	// The place on top of what is under the pointer.
	void placeUnder(QPointF widget, int item, int &x, int &y, int &z) const;
	QPointF toMap(QPointF widget) const;
	// Painting: the square under the pointer, false off the map; and what it does to the stroke.
	bool squareAt(QPointF widget, QPoint &square) const;
	void updatePaint(QPointF widget, bool rectangle);
	void addToStroke(QPoint square);
	MapItem paintEgg(QPoint square, GlobFit::Placed what) const;
	GlobFit::Sides sidesNow(int square) const;
	GlobFit::Choice fitFor(int square) const;
	void mendRectangle();
	void hoverSquare(int square);
	void nextOffer(int step);
	void pickPaint(QPointF widget);
	void drawPaint(QPainter &p) const;
	void remakeOverview();
	void rebuild(bool overview);
	QElapsedTimer overviewAge_;
	void findFilled();
	// The move a drag of the mouse by delta (widget pixels) stands for, in world units.
	void dragMove(QPointF delta, bool vertical, bool fine, int &dx, int &dy, int &dz) const;
	void updatePlacement(QPointF widget);
	int snapped(int v) const;
	int pickAt(QPointF widget) const;
	// The list of what is at and around the pointer, to choose from.
	void showPickMenu(QPoint widget);
	const XRay *activeXRay() const { return xray_.on && xrayInside_ ? &xray_ : nullptr; }

	MapRender render_;
	LiveOverlay live_;
	LayerOptions options_;
	XRay xray_;
	bool xrayInside_ = false;
	QImage overview_;
	qreal overviewScale_ = 0.25;
	QPointF center_;
	qreal zoom_ = 1;
	int selected_ = -1;
	QVector<int> selection_;
	QVector<int> related_;
	int hovered_ = -1;
	bool pointerInside_ = false;
	QPointF pointer_;	// in the widget
	int highlight_ = -1;
	int snap_ = 32;

	enum Drag { None, Pan, MoveItem, Band };
	Drag drag_ = None;
	bool moved_ = false;
	QPoint pressAt_;
	QPointF pressCenter_;
	Qt::MouseButton pressButton_ = Qt::NoButton;
	int dragDx_ = 0, dragDy_ = 0, dragDz_ = 0;
	QRectF band_;	// screen pixels of the map

	bool placing_ = false;
	bool placeValid_ = false;
	MapItem place_;
	Clip clip_;		// being pasted; empty: a shape is being placed
	MapItem clipAnchor_;	// the item of it that goes under the pointer
	int step_ = 1;		// it moves by this in x and y
	int placeLift_ = 0;		// how far above what is under the pointer
	int placeBase_ = 0;		// the height of what is under the pointer
	QSize block_ = QSize(3, 3);

	bool painting_ = false;		// placing_ too
	QVector<int> brush_;		// the globs
	int nextGlob_ = 0;		// the one the next square gets
	int paintHeight_ = 0;
	bool paintReplace_ = true;
	bool stroking_ = false;
	QPoint strokeFrom_, strokeLast_;
	QHash<int, GlobFit::Placed> strokeGlobs_;	// what each square got by chance, kept while the rectangle changes
	QMap<int, QPoint> stroke_;	// by World::squareOf
	QHash<int, GlobFit::Placed> filled_;	// the squares that have a glob egg
	const GlobFit *fit_ = nullptr;
	bool fitting_ = false;
	QSet<int> coming_;		// the rectangle's squares: what those without a glob yet had is no guide
	int hoverSquare_ = -1;
	GlobFit::Choice hover_;		// what fits it, or was asked for with ] and [
	QVector<GlobFit::Choice> offers_;
	int offer_ = -1;
};
