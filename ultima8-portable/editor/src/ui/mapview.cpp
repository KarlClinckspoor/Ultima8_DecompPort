#include "ui/mapview.h"

#include <QApplication>
#include <QHelpEvent>
#include <QMenu>
#include <QToolTip>

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include <QRandomGenerator>

#include <algorithm>
#include <cmath>

#include "ui/names.h"

// Below this zoom the view draws the overview image instead of every item.
static const qreal OverviewZoom = 0.3;
static const qreal MinZoom = 1.0 / 32, MaxZoom = 8;
// The right-click list takes what is drawn within this many widget pixels of the pointer.
static const int PickRadius = 10;
static const int MaxPickList = 40;
// A stroke over more squares than this shows the rest of them as outlines only.
static const int MaxPaintGhosts = 100;
// How often squares of a rectangle that do not meet are chosen again, at each move of the mouse.
static const int MaxMendTries = 3000;

MapView::MapView(QWidget *parent) : QWidget(parent)
{
	setMouseTracking(true);
	setFocusPolicy(Qt::StrongFocus);
	setAttribute(Qt::WA_OpaquePaintEvent);
	setMinimumSize(200, 150);
}

void MapView::openMap(const World &world, int map)
{
	render_.build(world, map);
	selected_ = -1;
	selection_.clear();
	related_.clear();
	hovered_ = highlight_ = -1;
	stroking_ = false;
	stroke_.clear();
	findFilled();
	remakeOverview();
	fitMap();
	emit selectionChanged();
}

void MapView::refresh()
{
	rebuild(true);
}

void MapView::refreshRunning()
{
	rebuild(!overviewAge_.isValid() || overviewAge_.elapsed() > (zoom_ < OverviewZoom ? 1000 : 5000));
}

void MapView::rebuild(bool overview)
{
	if (!render_.world())
		return;
	render_.build(*render_.world(), render_.mapNumber());
	// What was deleted is no longer selected.
	const auto &items = render_.world()->map(render_.mapNumber()).items;
	auto gone = [&](int i) { return i < 0 || i >= int(items.size()) || !items[i].onMap(); };
	const int before = selection_.size();
	selection_.erase(std::remove_if(selection_.begin(), selection_.end(), gone), selection_.end());
	related_.erase(std::remove_if(related_.begin(), related_.end(), gone), related_.end());
	if (selected_ >= 0 && gone(selected_))
		selected_ = selection_.isEmpty() ? -1 : selection_.last();
	if (hovered_ >= 0 && gone(hovered_))
		hovered_ = -1;
	findFilled();
	if (overview)
		remakeOverview();
	update();
	if (selection_.size() != before)
		emit selectionChanged();
}

void MapView::clear()
{
	render_ = MapRender();
	overview_ = QImage();
	selected_ = -1;
	selection_.clear();
	related_.clear();
	hovered_ = highlight_ = -1;
	stopPlacing();
	update();
	emit overviewChanged();
	emit viewChanged();
	emit selectionChanged();
}

void MapView::remakeOverview()
{
	if (!render_.world())
		return;
	const QRect b = render_.bounds();
	// About 4096 pixels across at most.
	overviewScale_ = std::min<qreal>(0.25, 4096.0 / std::max(1, std::max(b.width(), b.height())));
	overview_ = render_.renderOverview(options_, overviewScale_);
	overviewAge_.start();
	emit overviewChanged();
}

void MapView::setOptions(const LayerOptions &o)
{
	if (o == options_)
		return;
	LayerOptions old = options_;
	options_ = o;
	// Ranges, labels and heights are drawn over the view, not into the overview.
	old.eggRanges = o.eggRanges;
	old.labels = o.labels;
	old.heights = o.heights;
	old.globBorders = o.globBorders;
	old.playerView = o.playerView;
	if (old != o)
		remakeOverview();
	update();
}

void MapView::setXRay(const XRay &x)
{
	const QPointF c = xray_.center;
	xray_ = x;
	xray_.center = c;
	update();
}

void MapView::setZoom(qreal zoom, QPointF anchor)
{
	zoom = std::clamp(zoom, MinZoom, MaxZoom);
	if (anchor.x() < 0)
		anchor = QPointF(width() / 2.0, height() / 2.0);
	// Keep the map point under the anchor where it is.
	const QPointF before = toMap(anchor);
	zoom_ = zoom;
	const QPointF after = toMap(anchor);
	center_ += before - after;
	update();
	emit viewChanged();
}

void MapView::fitMap()
{
	const QRect b = render_.bounds();
	if (b.isEmpty())
		return;
	center_ = b.center();
	zoom_ = std::clamp(std::min(width() / qreal(b.width()), height() / qreal(b.height())) * 0.95, MinZoom, MaxZoom);
	update();
	emit viewChanged();
}

void MapView::centerOn(QPointF screen)
{
	center_ = screen;
	update();
	emit viewChanged();
}

void MapView::select(int item)
{
	selected_ = item;
	selection_.clear();
	if (item >= 0)
		selection_ << item;
	update();
	emit selectionChanged();
}

void MapView::setPrimary(int item)
{
	if (item >= 0 && selection_.contains(item))
	{
		selected_ = item;
		update();
		emit selectionChanged();
	}
	else
		select(item);
}

void MapView::setSelection(const QVector<int> &items, int primary)
{
	selection_.clear();
	for (int i : items)
		if (i >= 0 && !selection_.contains(i))
			selection_ << i;
	if (primary >= 0 && !selection_.contains(primary))
		selection_ << primary;
	selected_ = primary >= 0 ? primary : (selection_.isEmpty() ? -1 : selection_.last());
	update();
	emit selectionChanged();
}

void MapView::toggleSelected(int item)
{
	if (item < 0)
		return;
	if (selection_.removeAll(item))
	{
		if (selected_ == item)
			selected_ = selection_.isEmpty() ? -1 : selection_.last();
	}
	else
	{
		selection_ << item;
		selected_ = item;
	}
	update();
	emit selectionChanged();
}

void MapView::setRelated(const QVector<int> &items)
{
	related_ = items;
	update();
}

void MapView::setHighlight(int item)
{
	if (highlight_ == item)
		return;
	highlight_ = item;
	update();
}

void MapView::showItem(int item, bool sel)
{
	const int e = render_.entryOf(item);
	if (e >= 0)
	{
		const MapRender::Entry &en = render_.entries()[e];
		if (zoom_ < 1)
			zoom_ = 1;
		centerOn(QPointF(en.sx, en.sy - en.frame->yoff / 2.0));
	}
	if (sel)
		setPrimary(item);
}

bool MapView::standingAt(int &x, int &y, int &z) const
{
	if (!render_.world())
		return false;
	const auto &items = render_.world()->map(render_.mapNumber()).items;
	if (placing_)
	{
		x = place_.x;
		y = place_.y;
		z = place_.z;
		return placeValid_;
	}
	if (selected_ >= 0 && selected_ < int(items.size()) && items[selected_].onMap())
	{
		const bool moving = drag_ == MoveItem && moved_;
		x = std::clamp(items[selected_].x + (moving ? dragDx_ : 0), 0, 0x7fff);
		y = std::clamp(items[selected_].y + (moving ? dragDy_ : 0), 0, 0x7fff);
		z = std::clamp(items[selected_].z + (moving ? dragDz_ : 0), 0, 0xfa);
		return true;
	}
	if (!pointerInside_)
		return false;
	// Standing on what is under the pointer.
	placeUnder(pointer_, hovered_, x, y, z);
	return true;
}

void MapView::placeUnder(QPointF widget, int item, int &x, int &y, int &z) const
{
	const auto &items = render_.world()->map(render_.mapNumber()).items;
	z = 0;
	if (item >= 0 && item < int(items.size()))
		z = std::min(249, items[item].z + render_.world()->shapes().type(items[item].shape).zSize * 8);
	const QPointF w = MapRender::toWorld(toMap(widget), z);
	x = std::clamp(int(w.x()), 0, 0x7fff);
	y = std::clamp(int(w.y()), 0, 0x7fff);
}

void MapView::setLive(const LiveOverlay &live)
{
	const bool shown = live_.map == mapNumber() || live.map == mapNumber();
	live_ = live;
	if (shown)
		update();
}

void MapView::setCast(const QVector<MapItem> &cast, const QSet<int> &hidden)
{
	render_.setCast(cast, hidden);
	update();
}

int MapView::liveAt(QPointF widget) const
{
	if (live_.map != mapNumber() || !render_.world())
		return -1;
	const QPoint at = toMap(widget).toPoint();
	const auto entries = MapRender::arrange(render_.world()->shapes(), live_.items);
	for (auto e = entries.rbegin(); e != entries.rend(); ++e)
		if (e->rect.contains(at))
			return e->item;
	return -1;
}

void MapView::drawLive(QPainter &p) const
{
	const QColor live(90, 255, 120);
	p.setBrush(Qt::NoBrush);
	if (live_.preview)
	{
		const QRectF screen = MapRender::playerScreen(live_.cx, live_.cy, live_.cz);
		if (live_.faded > 0)
			p.fillRect(screen, live_.white ? QColor(255, 255, 255, int(live_.faded * 255)) : QColor(0, 0, 0, int(live_.faded * 255)));
		for (const QPen &pen : {QPen(QColor(0, 0, 0, 160), 4 / zoom_), QPen(QColor(255, 210, 90), 2 / zoom_)})
		{
			p.setPen(pen);
			p.drawRect(screen);
		}
		drawSaid(p);
		return;
	}
	// What is gone from its place: crossed out where the map has it.
	for (const MapRender::Entry &e : MapRender::arrange(render_.world()->shapes(), live_.gone))
	{
		if (e.editor && !options_.editorItems)
			continue;
		p.setPen(QPen(QColor(255, 80, 80), 1 / zoom_, Qt::DashLine));
		MapRender::paintBox(p, e);
		p.setPen(QPen(QColor(255, 80, 80), 2 / zoom_));
		const QPointF c = QRectF(e.rect).center();
		const qreal r = 5 / zoom_;
		p.drawLine(c - QPointF(r, r), c + QPointF(r, r));
		p.drawLine(c - QPointF(r, -r), c + QPointF(r, -r));
	}
	for (const MapRender::Entry &e : MapRender::arrange(render_.world()->shapes(), live_.items))
	{
		MapRender::paintEntry(p, e, e.editor || e.invisible ? 0.3 : 0.95);
		p.setPen(QPen(live, 1 / zoom_));
		MapRender::paintBox(p, e);
	}
	p.setBrush(Qt::NoBrush);
	const QRectF screen = MapRender::playerScreen(live_.cx, live_.cy, live_.cz);
	const QPointF at = MapRender::toScreen(live_.x, live_.y, live_.z);
	const qreal r = 9 / zoom_;
	for (const QPen &pen : {QPen(QColor(0, 0, 0, 160), 4 / zoom_), QPen(live, 2 / zoom_)})
	{
		p.setPen(pen);
		p.drawRect(screen);
		p.drawEllipse(at, r, r / 2);
		p.drawLine(at - QPointF(0, 3 * r), at);
	}
	drawSaid(p);
}

// Speech over who says it, and what plays, in the size of the window's own text whatever the zoom.
void MapView::drawSaid(QPainter &p) const
{
	const QTransform map = p.worldTransform();
	p.save();
	p.setWorldTransform(QTransform());
	QFont f = font();
	f.setBold(true);
	p.setFont(f);
	auto box = [&](QRect r, const QString &text, const QColor &ink) {
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(0, 0, 0, 170));
		p.drawRoundedRect(r.adjusted(-6, -3, 6, 3), 4, 4);
		p.setPen(ink);
		p.drawText(r, Qt::AlignCenter | Qt::TextWordWrap, text);
	};
	const QFontMetrics m(f);
	for (const LiveOverlay::Said &s : live_.said)
	{
		QRect r = m.boundingRect(QRect(0, 0, 300, 2000), Qt::AlignCenter | Qt::TextWordWrap, s.text.trimmed());
		const QPointF at = map.map(MapRender::toScreen(s.x, s.y, s.z));
		r.moveCenter(at.toPoint());
		r.moveBottom(int(at.y()) - 8);
		r.moveLeft(std::clamp(r.left(), 8, std::max(8, width() - r.width() - 8)));
		r.moveTop(std::max(6, r.top()));
		box(r, s.text.trimmed(), QColor(255, 236, 170));
	}
	if (!live_.caption.isEmpty())
	{
		QRect r = m.boundingRect(QRect(0, 0, std::max(100, width() - 40), 200), Qt::AlignCenter | Qt::TextWordWrap, live_.caption);
		r.moveCenter(QPoint(width() / 2, 0));
		r.moveBottom(height() - 12);
		box(r, live_.caption, QColor(150, 255, 170));
	}
	p.restore();
}

void MapView::startPlacing(int shape, int frame, int quality)
{
	if (painting_)
		stopPlacing();
	placing_ = true;
	placeValid_ = false;
	clip_ = Clip();
	place_ = MapItem();
	place_.shape = uint16_t(shape);
	place_.frame = uint8_t(frame);
	place_.quality = uint16_t(quality);
	placeLift_ = 0;
	setCursor(Qt::CrossCursor);
	updatePlacement(mapFromGlobal(QCursor::pos()));
	setFocus();
	update();
}

void MapView::startPasting(const Clip &clip)
{
	if (clip.empty() || !render_.world())
		return;
	stopPlacing();
	const QVector<int> roots = clip.roots();
	// The lowest, and of those the nearest to the viewer.
	clipAnchor_ = clip.items[roots.first()];
	for (int r : roots)
	{
		const MapItem &i = clip.items[r];
		if (i.z < clipAnchor_.z || (i.z == clipAnchor_.z && i.x + i.y > clipAnchor_.x + clipAnchor_.y))
			clipAnchor_ = i;
	}
	startPlacing(clipAnchor_.shape, clipAnchor_.frame, clipAnchor_.quality);
	clip_ = clip;
	step_ = clip.hasGlobEgg(render_.world()->shapes()) ? 512 : 1;
	updatePlacement(mapFromGlobal(QCursor::pos()));
	update();
}

bool MapView::pasteMove(int &dx, int &dy, int &dz) const
{
	if (!placing_ || !placeValid_ || clip_.empty())
		return false;
	dx = place_.x - clipAnchor_.x;
	dy = place_.y - clipAnchor_.y;
	dz = place_.z - clipAnchor_.z;
	return true;
}

void MapView::setPlaceBlock(QSize columnsRows)
{
	block_ = columnsRows.expandedTo(QSize(1, 1)).boundedTo(QSize(32, 32));
	if (placing_)
		update();
}

// A generic shape is placed as a block reaching away from the viewer (towards smaller x and y),
// each copy a footpad from the last; other shapes one at a time.
QVector<MapItem> MapView::placement() const
{
	QVector<MapItem> out;
	if (!placing_ || !placeValid_ || !render_.world())
		return out;
	if (painting_)
		return {place_};
	if (int dx, dy, dz; pasteMove(dx, dy, dz))
	{
		for (int r : clip_.roots())
		{
			MapItem it = clip_.items[r];
			it.x = uint16_t(std::clamp(it.x + dx, 0, 0x7fff));
			it.y = uint16_t(std::clamp(it.y + dy, 0, 0x7fff));
			it.z = uint8_t(std::clamp(it.z + dz, 0, 0xfa));
			out << it;
		}
		return out;
	}
	const TypeInfo &t = render_.world()->shapes().type(place_.shape);
	const QSize block = t.family == FamilyGeneric ? block_ : QSize(1, 1);
	const int dx = t.xSize ? t.worldX() : std::max(32, snap_);
	const int dy = t.ySize ? t.worldY() : std::max(32, snap_);
	for (int r = block.height() - 1; r >= 0; r--)
		for (int c = block.width() - 1; c >= 0; c--)
		{
			MapItem it = place_;
			const int x = int(place_.x) - c * dx, y = int(place_.y) - r * dy;
			if (x < 0 || y < 0)
				continue;
			it.x = uint16_t(x);
			it.y = uint16_t(y);
			out << it;
		}
	return out;
}

void MapView::stopPlacing()
{
	if (!placing_)
		return;
	placing_ = painting_ = stroking_ = false;
	placeValid_ = false;
	stroke_.clear();
	unsetCursor();
	update();
	emit placingStopped();
}

void MapView::findFilled()
{
	filled_.clear();
	if (!painting_ || !render_.world())
		return;
	filled_ = GlobFit::placed(*render_.world(), render_.mapNumber());
}

int MapView::usualGlobHeight() const
{
	if (!render_.world())
		return -1;
	const auto &items = render_.world()->map(render_.mapNumber()).items;
	const auto there = render_.world()->globEggsBySquare(render_.mapNumber());
	const QRectF seen = visibleArea();
	QMap<int, int> count;
	int best = -1;
	for (const auto &eggs : there)
		for (int i : eggs)
			if (seen.contains(MapRender::toScreen(items[i].x, items[i].y, items[i].z)))
				count[items[i].z]++;
	for (auto c = count.cbegin(); c != count.cend(); ++c)
		if (best < 0 || c.value() > count.value(best))
			best = c.key();
	return best;
}

void MapView::startPainting(int eggShape, const QVector<int> &globs, int height, bool replace)
{
	if (globs.isEmpty() || !render_.world())
		return;
	stopPlacing();
	placing_ = painting_ = true;
	clip_ = Clip();
	place_ = MapItem();
	place_.shape = uint16_t(eggShape);
	hoverSquare(-1);
	placeLift_ = 0;
	hovered_ = -1;
	findFilled();
	setCursor(Qt::CrossCursor);
	setPaint(globs, height, replace);
	setFocus();
}

void MapView::setPaint(const QVector<int> &globs, int height, bool replace)
{
	if (!painting_)
		return;
	if (!globs.isEmpty() && globs != brush_)
	{
		brush_ = globs;
		nextGlob_ = brush_[QRandomGenerator::global()->bounded(int(brush_.size()))];
		hoverSquare(-1);
	}
	paintHeight_ = std::clamp(height, 0, 250);
	paintReplace_ = replace;
	if (!stroking_)
		updatePaint(mapFromGlobal(QCursor::pos()), false);
	update();
}

void MapView::setFitting(bool on)
{
	fitting_ = on;
	hoverSquare(-1);
	if (painting_ && !stroking_)
		updatePaint(mapFromGlobal(QCursor::pos()), false);
	update();
}

// What is around a square with the stroke as it is.
GlobFit::Sides MapView::sidesNow(int square) const
{
	GlobFit::Sides sides;
	const auto next = GlobFit::beside(square);
	for (int s = 0; s < 4; s++)
		sides[s] = stroke_.contains(next[s]) ? strokeGlobs_.value(next[s])
			: coming_.contains(next[s]) ? GlobFit::Placed() : filled_.value(next[s]);
	return sides;
}

GlobFit::Choice MapView::fitFor(int square) const
{
	if (!fit_)
		return GlobFit::Choice();
	const GlobFit::Sides sides = sidesNow(square);
	return fit_->pick(sides, brush_.size() > 1 ? QSet<int>(brush_.begin(), brush_.end()) : QSet<int>());
}

// A rectangle is filled row by row, and what went before can leave a square nothing that fits all around it.
// Those that do not meet are chosen again, never for worse, until all do or it has been tried enough.
void MapView::mendRectangle()
{
	if (!fit_ || !fitting_)
		return;
	const int first = World::squareOf(strokeFrom_.x() * 512, strokeFrom_.y() * 512);
	QList<int> look = stroke_.keys();
	for (int sweep = 0, tries = 0; sweep < 60 && tries < MaxMendTries && !look.isEmpty(); sweep++)
	{
		QSet<int> again;
		for (int square : look)
		{
			const GlobFit::Sides sides = sidesNow(square);
			const int met = fit_->met(sides, strokeGlobs_.value(square));
			if (met == GlobFit::count(sides))
				continue;
			again << square;
			// The one the stroke began with stays: it was asked for.
			if (square == first)
				continue;
			tries++;
			const GlobFit::Choice c = fitFor(square);
			if (c.glob <= 0 || c.sides < met)
				continue;
			strokeGlobs_[square] = {c.glob, c.height};
			for (int next : GlobFit::beside(square))
				if (stroke_.contains(next))
					again << next;
		}
		look = again.values();
		std::sort(look.begin(), look.end());
	}
}

// What is shown under the pointer stays the same while it is in the square, and is what a click paints.
void MapView::hoverSquare(int square)
{
	if (square == hoverSquare_ && square >= 0)
		return;
	hoverSquare_ = square;
	offers_.clear();
	offer_ = -1;
	hover_ = fitting_ && square >= 0 ? fitFor(square) : GlobFit::Choice();
}

void MapView::nextOffer(int step)
{
	if (!fit_ || stroking_ || !placeValid_ || hoverSquare_ < 0)
		return;
	if (offers_.isEmpty())
		offers_ = fit_->fits(GlobFit::around(filled_, hoverSquare_));
	if (offers_.isEmpty())
	{
		emit status(tr("Nothing is known to go beside what is around this square."));
		return;
	}
	const GlobFit::Placed there = filled_.value(hoverSquare_);
	const int count = int(offers_.size());
	offer_ = offer_ < 0 ? (step > 0 ? 0 : count - 1) : (offer_ + step + count) % count;
	// Not what the square has already.
	if (count > 1 && offers_[offer_].glob == there.glob && offers_[offer_].height == there.height)
		offer_ = (offer_ + step + count) % count;
	hover_ = offers_[offer_];
	updatePaint(pointer_, false);
	update();
}

MapItem MapView::paintEgg(QPoint square, GlobFit::Placed what) const
{
	// Where the game's own eggs are: the corner of the square nearest the viewer.
	MapItem egg = place_;
	egg.x = uint16_t(square.x() * 512 + 511);
	egg.y = uint16_t(square.y() * 512 + 511);
	egg.z = uint8_t(what.height);
	egg.quality = uint16_t(what.glob);
	return egg;
}

bool MapView::squareAt(QPointF widget, QPoint &square) const
{
	const QPointF w = MapRender::toWorld(toMap(widget), paintHeight_);
	square = QPoint(int(std::floor(w.x() / 512)), int(std::floor(w.y() / 512)));
	return QRect(0, 0, 64, 64).contains(square);
}

void MapView::addToStroke(QPoint square)
{
	const int key = World::squareOf(square.x() * 512, square.y() * 512);
	if (stroke_.contains(key) || (!paintReplace_ && filled_.contains(key)))
		return;
	if (!strokeGlobs_.contains(key))
	{
		const GlobFit::Choice c = key == hoverSquare_ ? hover_ : fitting_ ? fitFor(key) : GlobFit::Choice();
		if (c.glob > 0)
			strokeGlobs_[key] = {c.glob, c.height};
		else
		{
			strokeGlobs_[key] = {nextGlob_, paintHeight_};
			nextGlob_ = brush_[QRandomGenerator::global()->bounded(int(brush_.size()))];
		}
	}
	stroke_[key] = square;
}

QVector<MapItem> MapView::stroke() const
{
	QVector<MapItem> eggs;
	for (auto i = stroke_.cbegin(); i != stroke_.cend(); ++i)
		eggs << paintEgg(i.value(), strokeGlobs_.value(i.key()));
	return eggs;
}

void MapView::updatePaint(QPointF widget, bool rectangle)
{
	QPoint at;
	const bool on = render_.world() && squareAt(widget, at);
	placeValid_ = on && rect().contains(widget.toPoint());
	if (on && stroking_)
	{
		if (rectangle)
		{
			stroke_.clear();
			const QRect r = QRect(strokeFrom_, QSize(1, 1)).united(QRect(at, QSize(1, 1)));
			coming_.clear();
			for (int y = r.top(); y <= r.bottom(); y++)
				for (int x = r.left(); x <= r.right(); x++)
					if (const int key = World::squareOf(x * 512, y * 512); paintReplace_ || !filled_.contains(key))
						coming_ << key;
			for (int y = r.top(); y <= r.bottom(); y++)
				for (int x = r.left(); x <= r.right(); x++)
					addToStroke(QPoint(x, y));
			mendRectangle();
		}
		else
		{
			coming_.clear();
			// A quick drag skips squares: those on the line between are painted too.
			const QPoint d = at - strokeLast_;
			const int steps = std::max({std::abs(d.x()), std::abs(d.y()), 1});
			for (int i = 0; i <= steps; i++)
				addToStroke(strokeLast_ + QPoint(int(std::lround(double(d.x()) * i / steps)), int(std::lround(double(d.y()) * i / steps))));
		}
		strokeLast_ = at;
	}
	if (!placeValid_)
		return;
	const int key = World::squareOf(at.x() * 512, at.y() * 512);
	if (!stroking_)
		hoverSquare(key);
	const bool fits = !stroking_ && hover_.glob > 0;
	place_ = paintEgg(at, fits ? GlobFit::Placed{hover_.glob, hover_.height} : GlobFit::Placed{nextGlob_, paintHeight_});
	QString what = stroking_ ? tr("Paint %n square(s)", nullptr, int(stroke_.size()))
		: fits ? (offer_ >= 0 ? tr("Suggestion %1 of %2: ").arg(offer_ + 1).arg(offers_.size()) : QString()) +
			tr("Paint glob %1, which fits %2 of the %3 sides, in square %4, %5").arg(hover_.glob).arg(hover_.sides)
				.arg(GlobFit::count(GlobFit::around(filled_, key))).arg(at.x()).arg(at.y())
		: tr("Paint glob %1 in square %2, %3").arg(brush_.size() > 1 ? tr("(one of %1)").arg(brush_.size()) : QString::number(brush_.first()))
			.arg(at.x()).arg(at.y());
	what += (stroking_ && fitting_ ? QString() : tr(", height %1").arg(fits ? hover_.height : paintHeight_));
	if (!stroking_ && filled_.contains(key))
		what += paintReplace_ ? tr(", in place of the glob there at height %1").arg(filled_.value(key).height) : tr(": has a glob already, left as it is");
	emit status(what + (stroking_ ? tr(" (let go to paint; Shift: a rectangle; right-click or Esc: not after all)")
		: tr(" (drag to paint, Shift: a rectangle; wheel: height, Shift: by 1; Ctrl+click: take the glob and height here; ] [: suggestions, F: all; right-click or Esc: stop)")));
}

// The glob and the height of the egg under the pointer, or of what it put down.
void MapView::pickPaint(QPointF widget)
{
	const auto &items = render_.world()->map(render_.mapNumber()).items;
	const int i = pickAt(widget);
	int egg = i >= 0 && items[i].source == MapItem::Glob ? items[i].parent : i;
	if (egg < 0 || render_.world()->shapes().type(items[egg].shape).family != FamilyGlobEgg)
	{
		QPoint at;
		const QVector<int> here = squareAt(widget, at)
			? render_.world()->globEggsBySquare(render_.mapNumber()).value(World::squareOf(at.x() * 512, at.y() * 512)) : QVector<int>();
		egg = here.isEmpty() ? -1 : here.first();
	}
	if (egg < 0)
		emit status(tr("There is no glob here to take."));
	else
	{
		const int glob = items[egg].quality, height = items[egg].z;
		setPaint({glob}, height, paintReplace_);
		emit paintPicked(glob, height);
	}
}

void MapView::drawPaint(QPainter &p) const
{
	// The squares at the height painted at: on an empty map there is nothing else to go by.
	const qreal thin = 1 / zoom_;
	p.setBrush(Qt::NoBrush);
	p.setPen(QPen(QColor(120, 170, 255, 60), thin));
	for (int i = 0; i <= 64; i++)
	{
		p.drawLine(MapRender::toScreen(i * 512, 0, paintHeight_), MapRender::toScreen(i * 512, 64 * 512, paintHeight_));
		p.drawLine(MapRender::toScreen(0, i * 512, paintHeight_), MapRender::toScreen(64 * 512, i * 512, paintHeight_));
	}
	QVector<MapItem> eggs = stroking_ ? stroke() : QVector<MapItem>();
	if (!stroking_ && placeValid_)
		eggs << place_;
	QVector<MapItem> ghosts;
	QVector<QPair<QPolygonF, bool>> squares;	// drawn over the ghosts; true: left as it is
	const QRectF seen = visibleArea().adjusted(-256, -256, 256, 256);
	int shown = 0;
	for (const MapItem &egg : eggs)
	{
		const int x = egg.x & ~511, y = egg.y & ~511;
		const QPolygonF square({MapRender::toScreen(x, y, egg.z), MapRender::toScreen(x + 512, y, egg.z),
			MapRender::toScreen(x + 512, y + 512, egg.z), MapRender::toScreen(x, y + 512, egg.z)});
		if (!seen.intersects(square.boundingRect()))
			continue;
		const bool left = !paintReplace_ && filled_.contains(World::squareOf(egg.x, egg.y));
		if (!left && zoom_ >= OverviewZoom && ++shown <= MaxPaintGhosts)
			ghosts += render_.world()->globItems(egg.quality, egg);
		squares.append({square, left});
	}
	render_.paintGroupGhost(p, ghosts, 0.8);
	for (const auto &[square, left] : squares)
	{
		p.setPen(QPen(left ? QColor(255, 90, 90) : QColor(255, 220, 80), 2 * thin));
		p.setBrush(left ? QColor(255, 90, 90, 40) : QColor(255, 220, 80, 40));
		p.drawPolygon(square);
	}
}

QPointF MapView::toMap(QPointF w) const
{
	return center_ + (w - QPointF(width() / 2.0, height() / 2.0)) / zoom_;
}

QRectF MapView::visibleArea() const
{
	return QRectF(toMap(QPointF(0, 0)), toMap(QPointF(width(), height())));
}

int MapView::snapped(int v) const
{
	if (snap_ <= 1)
		return v;
	return int(std::lround(double(v) / snap_)) * snap_;
}

int MapView::pickAt(QPointF widget) const
{
	if (!render_.world())
		return -1;
	return render_.pick(toMap(widget).toPoint(), options_, activeXRay());
}

// On screen, sx = x/4 - y/4 and sy = x/8 + y/8 - z: so a screen move at one height is
// x/4 = sy + sx/2 and y/4 = sy - sx/2. Fine (Alt) moves ignore the snap.
void MapView::dragMove(QPointF delta, bool vertical, bool fine, int &dx, int &dy, int &dz) const
{
	const QPointF d = delta / zoom_;
	dx = dy = dz = 0;
	if (vertical)
	{
		dz = int(std::lround(-d.y()));
		if (snap_ >= 8 && !fine)
			dz = int(std::lround(dz / 8.0)) * 8;
		return;
	}
	const int x = int(std::lround(4 * (d.y() + d.x() / 2)));
	const int y = int(std::lround(4 * (d.y() - d.x() / 2)));
	dx = fine ? x : snapped(x);
	dy = fine ? y : snapped(y);
}

// A new item stands on what is under the mouse, or at height 0; its position is the corner of its
// footpad nearest the viewer, as items' positions are.
void MapView::updatePlacement(QPointF widget)
{
	if (painting_)
	{
		updatePaint(widget, false);
		return;
	}
	placeValid_ = false;
	if (!placing_ || !render_.world() || !rect().contains(widget.toPoint()))
		return;
	const QPointF m = toMap(widget);
	int z = 0;
	const int under = render_.pick(m.toPoint(), options_, activeXRay());
	hovered_ = under;
	if (under >= 0)
	{
		const MapItem &it = render_.world()->map(render_.mapNumber()).items[under];
		z = std::min(250, it.z + render_.world()->shapes().type(it.shape).zSize * 8);
	}
	placeBase_ = z;
	z = std::clamp(z + placeLift_, 0, 250);
	const QPointF w = MapRender::toWorld(m, z);
	auto align = [&](qreal v) {
		if (snap_ <= 1)
			return int(std::lround(v));
		return int(std::lround((v + 1) / snap_)) * snap_ - 1;
	};
	place_.x = uint16_t(std::clamp(align(w.x()), 0, 0x7fff));
	place_.y = uint16_t(std::clamp(align(w.y()), 0, 0x7fff));
	place_.z = uint8_t(z);
	placeValid_ = true;
	if (!clip_.empty())
	{
		// The move that keeps all of it on the map, in whole steps.
		int low[3] = {-0x7fff, -0x7fff, -0xfa}, high[3] = {0x7fff, 0x7fff, 0xfa};
		const QVector<int> roots = clip_.roots();
		for (int r : roots)
		{
			const int at[3] = {clip_.items[r].x, clip_.items[r].y, clip_.items[r].z}, most[3] = {0x7fff, 0x7fff, 0xfa};
			for (int k = 0; k < 3; k++)
			{
				low[k] = std::max(low[k], -at[k]);
				high[k] = std::min(high[k], most[k] - at[k]);
			}
		}
		auto fit = [](int move, int least, int most, int step) {
			move = int(std::lround(double(move) / step)) * step;
			while (move < least)
				move += step;
			while (move > most)
				move -= step;
			return move;
		};
		const int dx = fit(place_.x - clipAnchor_.x, low[0], high[0], step_), dy = fit(place_.y - clipAnchor_.y, low[1], high[1], step_);
		const int dz = fit(place_.z - clipAnchor_.z, low[2], high[2], 1);
		place_.x = uint16_t(clipAnchor_.x + dx);
		place_.y = uint16_t(clipAnchor_.y + dy);
		place_.z = uint8_t(clipAnchor_.z + dz);
		emit status(tr("Paste %n item(s)", nullptr, int(roots.size())) + tr(", moved by %1, %2, %3").arg(dx).arg(dy).arg(dz)
			+ (step_ > 1 ? tr(", in steps of 512 to keep the globs as they are") : QString())
			+ tr(" (click to paste; wheel: higher or lower, Shift: by 1; Ctrl+wheel: zoom; right-click or Esc: stop)"));
		return;
	}
	const QVector<MapItem> items = placement();
	QString what = tr("Place shape %1:%2 at %3, %4, %5").arg(place_.shape).arg(place_.frame).arg(place_.x).arg(place_.y).arg(place_.z);
	if (items.size() > 1)
		what += tr(" (a block of %n)", nullptr, int(items.size()));
	if (placeLift_)
		what += tr(", %1 %2 what is under it").arg(std::abs(placeLift_)).arg(placeLift_ > 0 ? tr("above") : tr("below"));
	emit status(what + tr(" (click to place; wheel: higher or lower, Shift: by 1; Ctrl+wheel: zoom; right-click or Esc: stop)"));
}

void MapView::draw(QPainter &p, QSize size)
{
	p.fillRect(QRect(QPoint(0, 0), size), QColor(12, 12, 16));
	if (!render_.world())
	{
		p.setPen(Qt::gray);
		p.drawText(QRect(QPoint(0, 0), size), Qt::AlignCenter, tr("Choose a map from the list."));
		return;
	}
	p.save();
	p.translate(size.width() / 2.0, size.height() / 2.0);
	p.scale(zoom_, zoom_);
	p.translate(-center_);
	if (render_.entries().empty() && !placing_)
	{
		p.save();
		p.resetTransform();
		p.setPen(Qt::gray);
		p.drawText(QRect(QPoint(0, 0), size), Qt::AlignCenter, tr("Nothing is on this map. Pick a shape in Shapes and press P to put it down."));
		p.restore();
	}
	const QRectF area(center_ - QPointF(size.width(), size.height()) / (2 * zoom_),
		QSizeF(size.width(), size.height()) / zoom_);
	const bool movingItems = drag_ == MoveItem && moved_;
	QSet<int> skip;
	if (movingItems)
		skip = QSet<int>(selection_.begin(), selection_.end());
	if (zoom_ < OverviewZoom && !overview_.isNull())
	{
		p.setRenderHint(QPainter::SmoothPixmapTransform, true);
		p.drawImage(QRectF(render_.bounds()), overview_);
	}
	else
	{
		p.setRenderHint(QPainter::SmoothPixmapTransform, zoom_ < 1);
		render_.paint(p, area, options_, skip, activeXRay());
	}
	p.setRenderHint(QPainter::Antialiasing, true);
	Overlay ov;
	if (!movingItems)
	{
		ov.selected = selection_;
		ov.primary = selected_;
	}
	ov.hovered = drag_ == None ? hovered_ : -1;
	ov.highlight = highlight_;
	ov.related = related_;
	ov.standing = options_.playerView && standingAt(ov.x, ov.y, ov.z);
	render_.paintOverlays(p, area, options_, zoom_, ov);
	if (live_.map == mapNumber() && render_.world())
		drawLive(p);
	if (movingItems)
	{
		const auto &items = render_.world()->map(render_.mapNumber()).items;
		for (int i : selection_)
		{
			MapItem moved = items[i];
			moved.x = uint16_t(std::clamp(moved.x + dragDx_, 0, 0x7fff));
			moved.y = uint16_t(std::clamp(moved.y + dragDy_, 0, 0x7fff));
			moved.z = uint8_t(std::clamp(moved.z + dragDz_, 0, 0xfa));
			render_.paintGhost(p, moved, 0.85, zoom_);
		}
	}
	if (painting_)
		drawPaint(p);
	else if (placing_ && placeValid_)
	{
		const QVector<MapItem> items = placement();
		if (!clip_.empty())
		{
			// In the order they would be drawn in, with the globs' items among them.
			QVector<MapItem> all = items;
			for (const MapItem &it : items)
				if (render_.world()->shapes().type(it.shape).family == FamilyGlobEgg && clip_.game == render_.world()->dataDir())
					all += render_.world()->globItems(it.quality, it);
			render_.paintGroupGhost(p, all, 0.75);
		}
		else for (const MapItem &it : items)
		{
			// A glob egg shows what it would put down.
			if (render_.world()->shapes().type(it.shape).family == FamilyGlobEgg)
				render_.paintGroupGhost(p, render_.world()->globItems(it.quality, it), 0.8);
			render_.paintGhost(p, it, 0.7, zoom_);
		}
		// The heights stay on while placing: the new item's, as well as those of what is under it.
		if (options_.heights && !items.isEmpty())
			render_.paintItemHeights(p, items.last(), zoom_);
	}
	if (drag_ == Band && moved_)
	{
		p.setPen(QPen(QColor(255, 220, 80), 1 / zoom_, Qt::DashLine));
		p.setBrush(QColor(255, 220, 80, 30));
		p.drawRect(band_);
	}
	if (const XRay *x = activeXRay())
	{
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(QColor(255, 255, 255, 90), 1 / zoom_, Qt::DashLine));
		p.drawEllipse(x->center, x->radius, x->radius);
	}
	p.restore();
}

void MapView::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	draw(p, size());
}

QImage MapView::grabView()
{
	QImage img(size(), QImage::Format_ARGB32_Premultiplied);
	QPainter p(&img);
	draw(p, size());
	return img;
}

void MapView::mousePressEvent(QMouseEvent *e)
{
	setFocus();
	if (painting_)
	{
		if (e->button() == Qt::RightButton)
		{
			if (!stroking_)
			{
				stopPlacing();
				return;
			}
			stroking_ = false;
			stroke_.clear();
		}
		else if (e->button() == Qt::LeftButton && (e->modifiers() & Qt::ControlModifier))
			pickPaint(e->position());
		else if (e->button() == Qt::LeftButton && squareAt(e->position(), strokeFrom_))
		{
			stroking_ = true;
			stroke_.clear();
			strokeGlobs_.clear();
			coming_.clear();
			hoverSquare(World::squareOf(strokeFrom_.x() * 512, strokeFrom_.y() * 512));
			strokeLast_ = strokeFrom_;
		}
		updatePaint(e->position(), false);
		update();
		return;
	}
	if (placing_)
	{
		if (e->button() == Qt::RightButton)
			stopPlacing();
		else if (e->button() == Qt::LeftButton)
		{
			updatePlacement(e->position());
			if (int dx, dy, dz; pasteMove(dx, dy, dz))
			{
				stopPlacing();
				emit pasteRequested(dx, dy, dz);
			}
			else if (placeValid_)
				emit placeRequested(placement());
		}
		return;
	}
	moved_ = false;
	pressAt_ = e->position().toPoint();
	pressCenter_ = center_;
	pressButton_ = e->button();
	dragDx_ = dragDy_ = dragDz_ = 0;
	drag_ = Pan;
	if (e->button() != Qt::LeftButton || !render_.world())
		return;
	// Ctrl+drag draws a band to select what it holds; a press on a selected item drags the
	// selection.
	if (e->modifiers() & Qt::ControlModifier)
	{
		drag_ = Band;
		band_ = QRectF(toMap(e->position()), QSizeF());
	}
	else if (!selection_.isEmpty() && zoom_ >= OverviewZoom && selection_.contains(pickAt(e->position())))
		drag_ = MoveItem;
}

void MapView::mouseMoveEvent(QMouseEvent *e)
{
	const QPointF here = e->position();
	pointer_ = here;
	pointerInside_ = true;
	if (xray_.on)
	{
		xray_.center = toMap(here);
		xrayInside_ = true;
		update();
	}
	if (painting_)
	{
		updatePaint(here, e->modifiers() & Qt::ShiftModifier);
		update();
		return;
	}
	if (placing_)
	{
		updatePlacement(here);
		update();
		return;
	}
	if (drag_ != None)
	{
		if ((here.toPoint() - pressAt_).manhattanLength() > 3)
			moved_ = true;
		if (!moved_)
			return;
		if (drag_ == Pan)
		{
			setCursor(Qt::ClosedHandCursor);
			center_ = pressCenter_ - (here - pressAt_) / zoom_;
			emit viewChanged();
		}
		else if (drag_ == Band)
		{
			band_ = QRectF(toMap(QPointF(pressAt_)), toMap(here)).normalized();
			emit status(tr("Select what is in the box (Ctrl+drag)"));
		}
		else
		{
			setCursor(Qt::SizeAllCursor);
			dragMove(here - pressAt_, e->modifiers() & Qt::ShiftModifier, e->modifiers() & Qt::AltModifier,
				dragDx_, dragDy_, dragDz_);
			emit status(tr("Move %n item(s) by %1, %2, %3 (Shift: up and down; Alt: without the snap)", nullptr,
				int(selection_.size())).arg(dragDx_).arg(dragDy_).arg(dragDz_));
		}
		update();
		return;
	}
	if (!render_.world())
		return;
	const QPointF m = toMap(here);
	QString text;
	const int item = pickAt(here);
	if (options_.playerView && selected_ < 0)
		update();
	if (item != hovered_)
	{
		hovered_ = item;
		update();
	}
	if (item >= 0)
	{
		const World &w = *render_.world();
		const MapItem &it = w.map(render_.mapNumber()).items[item];
		text = tr("%1 at %2, %3, %4 (top %5)").arg(Names::itemLabel(w, render_.mapNumber(), it))
			.arg(it.x).arg(it.y).arg(it.z).arg(it.z + w.shapes().type(it.shape).zSize * 8);
	}
	else
	{
		const QPointF w = MapRender::toWorld(m, 0);
		text = tr("x %1, y %2 (at height 0)").arg(int(w.x())).arg(int(w.y()));
	}
	emit status(text);
}

bool MapView::event(QEvent *e)
{
	if (e->type() != QEvent::ToolTip)
		return QWidget::event(e);
	auto *help = static_cast<QHelpEvent *>(e);
	const World *world = render_.world();
	if (const int i = world && drag_ == None ? liveAt(help->pos()) : -1; i >= 0)
	{
		const MapItem &it = live_.items[i];
		QToolTip::showText(help->globalPos(), tr("In the running game: %1\nshape %2, frame %3, at %4, %5, %6; slot %7")
			.arg(Names::itemName(*world, live_.map, it)).arg(it.shape).arg(it.frame).arg(it.x).arg(it.y).arg(it.z)
			.arg(it.record), this);
		return true;
	}
	const int item = world && drag_ == None ? pickAt(help->pos()) : -1;
	if (item < 0)
	{
		QToolTip::hideText();
		e->ignore();
		return true;
	}
	QToolTip::showText(help->globalPos(), Names::itemTooltip(*world, render_.mapNumber(), item), this);
	return true;
}

void MapView::showPickMenu(QPoint widget)
{
	const World *world = render_.world();
	if (!world)
		return;
	const int radius = std::max(1, int(std::lround(PickRadius / zoom_)));
	std::vector<int> items = render_.pickAll(toMap(QPointF(widget)).toPoint(), radius, options_);
	const auto &all = world->map(render_.mapNumber()).items;
	QMenu menu(this);
	menu.setToolTipsVisible(true);
	auto play = [&] {
		int x, y, z;
		placeUnder(QPointF(widget), pickAt(QPointF(widget)), x, y, z);
		connect(menu.addAction(tr("Play from Here (%1, %2, %3)").arg(x).arg(y).arg(z)), &QAction::triggered, this,
			[this, x, y, z] { emit playRequested(x, y, z); });
	};
	if (items.empty())
	{
		menu.addAction(tr("Nothing here"))->setEnabled(false);
		play();
		menu.exec(mapToGlobal(widget));
		return;
	}
	const int shown = std::min<int>(int(items.size()), MaxPickList);
	menu.addSection(items.size() > size_t(shown) ? tr("%1 of %2 items here (the topmost first)").arg(shown).arg(items.size())
		: tr("%n item(s) here (the topmost first)", nullptr, int(items.size())));
	for (int k = 0; k < shown; k++)
	{
		const int item = items[size_t(k)];
		const MapItem &it = all[item];
		QString text = tr("%1 \u2014 %2:%3  (%4, %5, %6)").arg(Names::itemName(*world, render_.mapNumber(), it))
			.arg(it.shape).arg(it.frame).arg(it.x).arg(it.y).arg(it.z);
		if (selection_.contains(item))
			text += tr("  [selected]");
		QAction *a = menu.addAction(text);
		if (const Frame *f = world->shapes().frame(it.shape, it.frame))
		{
			QImage icon(32, 32, QImage::Format_ARGB32_Premultiplied);
			icon.fill(Qt::transparent);
			QPainter ip(&icon);
			const QImage &img = it.flipped() ? f->flipped : f->image;
			const qreal s = std::min<qreal>(1, std::min(32.0 / f->width, 32.0 / f->height));
			const QSizeF size = QSizeF(f->width, f->height) * s;
			ip.setRenderHint(QPainter::SmoothPixmapTransform, true);
			ip.drawImage(QRectF(QPointF((32 - size.width()) / 2, (32 - size.height()) / 2), size), img);
			ip.end();
			a->setIcon(QIcon(QPixmap::fromImage(icon)));
		}
		a->setToolTip(Names::itemTooltip(*world, render_.mapNumber(), item));
		connect(a, &QAction::hovered, this, [this, item] { setHighlight(item); });
		connect(a, &QAction::triggered, this, [this, item] {
			if (QApplication::keyboardModifiers() & Qt::ControlModifier)
				toggleSelected(item);
			else
				select(item);
			emit itemClicked(selected_);
		});
	}
	if (items.size() > 1)
	{
		menu.addSeparator();
		QAction *all = menu.addAction(tr("Select All of These"));
		connect(all, &QAction::triggered, this, [this, items, shown] {
			setSelection(QVector<int>(items.begin(), items.begin() + shown), items.front());
			emit itemClicked(selected_);
		});
	}
	menu.addSeparator();
	play();
	menu.addSection(tr("Ctrl+click an item to add it to the selection"));
	menu.exec(mapToGlobal(widget));
	setHighlight(-1);
}

void MapView::mouseReleaseEvent(QMouseEvent *e)
{
	if (stroking_ && e->button() == Qt::LeftButton)
	{
		updatePaint(e->position(), e->modifiers() & Qt::ShiftModifier);
		const QVector<MapItem> eggs = stroke();
		stroking_ = false;
		stroke_.clear();
		update();
		if (!eggs.isEmpty())
			emit paintRequested(eggs);
		return;
	}
	if (drag_ == None)
		return;
	const Drag was = drag_;
	drag_ = None;
	unsetCursor();
	if (was == MoveItem && moved_)
	{
		const int dx = dragDx_, dy = dragDy_, dz = dragDz_;
		dragDx_ = dragDy_ = dragDz_ = 0;
		update();
		if (dx || dy || dz)
			emit moveRequested(dx, dy, dz);
		return;
	}
	if (was == Band)
	{
		if (moved_)
		{
			// Added to what was selected.
			QVector<int> sel = selection_;
			for (int i : render_.itemsIn(band_, options_))
				if (!sel.contains(i))
					sel << i;
			setSelection(sel, selected_ >= 0 ? selected_ : (sel.isEmpty() ? -1 : sel.first()));
			emit itemClicked(selected_);
			emit status(tr("%n item(s) selected", nullptr, int(selection_.size())));
		}
		else if (render_.world())
		{
			toggleSelected(pickAt(e->position()));
			emit itemClicked(selected_);
		}
		update();
		return;
	}
	if (moved_ || !render_.world())
		return;
	if (e->button() == Qt::LeftButton)
	{
		select(pickAt(e->position()));
		emit itemClicked(selected_);
	}
	else if (e->button() == Qt::RightButton)
		showPickMenu(e->position().toPoint());
}

void MapView::leaveEvent(QEvent *)
{
	if (placing_)
		placeValid_ = false;
	xrayInside_ = false;
	pointerInside_ = false;
	if (hovered_ >= 0)
		hovered_ = -1;
	update();
}

void MapView::wheelEvent(QWheelEvent *e)
{
	const qreal steps = e->angleDelta().y() / 120.0;
	// While placing, the wheel raises and lowers the shape (by 8, or 1 with Shift), and
	// Ctrl+wheel zooms.
	if (placing_ && !(e->modifiers() & Qt::ControlModifier))
	{
		const int notches = e->angleDelta().y() ? (e->angleDelta().y() > 0 ? 1 : -1)
			: (e->angleDelta().x() > 0 ? 1 : e->angleDelta().x() < 0 ? -1 : 0);
		const int step = (e->modifiers() & Qt::ShiftModifier) ? 1 : 8;
		if (painting_)
		{
			// Not in the middle of a stroke, whose squares are at one height.
			if (!stroking_ && notches)
			{
				paintHeight_ = std::clamp(paintHeight_ + notches * step, 0, 250);
				emit paintHeightChanged(paintHeight_);
				updatePaint(e->position(), false);
				update();
			}
			return;
		}
		placeLift_ = std::clamp(placeLift_ + notches * step, -placeBase_, 250 - placeBase_);
		updatePlacement(e->position());
		update();
		return;
	}
	if (steps != 0)
		setZoom(zoom_ * std::pow(1.25, steps), e->position());
	if (xray_.on)
		xray_.center = toMap(e->position());
	if (placing_)
		updatePlacement(e->position());
}

void MapView::keyPressEvent(QKeyEvent *e)
{
	const bool ctrl = e->modifiers() & Qt::ControlModifier;
	const bool shift = e->modifiers() & Qt::ShiftModifier;
	const bool alt = e->modifiers() & Qt::AltModifier;
	const bool editing = !selection_.isEmpty() && !placing_;
	const bool arrow = e->key() == Qt::Key_Left || e->key() == Qt::Key_Right || e->key() == Qt::Key_Up ||
		e->key() == Qt::Key_Down;
	if (e->key() == Qt::Key_Escape)
	{
		if (stroking_)
		{
			stroking_ = false;
			stroke_.clear();
			update();
		}
		else if (placing_)
			stopPlacing();
		else
		{
			select(-1);
			emit itemClicked(-1);
		}
		return;
	}
	// Ctrl and the arrows move the selection along the world's x and y, a snap step at a time;
	// Alt and the arrows by one unit. Page Up and Down raise and lower it (Shift or Alt: by one).
	if (editing && (ctrl || alt) && arrow)
	{
		const int s = alt ? 1 : std::max(1, snap_);
		switch (e->key())
		{
		case Qt::Key_Left: emit moveRequested(-s, 0, 0); break;
		case Qt::Key_Right: emit moveRequested(s, 0, 0); break;
		case Qt::Key_Up: emit moveRequested(0, -s, 0); break;
		case Qt::Key_Down: emit moveRequested(0, s, 0); break;
		}
		return;
	}
	if (editing && (e->key() == Qt::Key_PageUp || e->key() == Qt::Key_PageDown))
	{
		const int s = shift || alt ? 1 : 8;
		emit moveRequested(0, 0, e->key() == Qt::Key_PageUp ? s : -s);
		return;
	}
	if (ctrl && e->key() == Qt::Key_A && render_.world())
	{
		// Everything shown in the view.
		const std::vector<int> all = render_.itemsIn(visibleArea(), options_);
		setSelection(QVector<int>(all.begin(), all.end()), all.empty() ? -1 : all.front());
		emit itemClicked(selected_);
		emit status(tr("%n item(s) selected", nullptr, int(selection_.size())));
		return;
	}
	if (editing && !ctrl)
	{
		switch (e->key())
		{
		case Qt::Key_Delete:
		case Qt::Key_Backspace: emit actionRequested(Delete); return;
		case Qt::Key_F: emit actionRequested(Flip); return;
		case Qt::Key_BracketRight: emit actionRequested(NextFrame); return;
		case Qt::Key_BracketLeft: emit actionRequested(PrevFrame); return;
		}
	}
	if (editing && ctrl && e->key() == Qt::Key_D)
	{
		emit actionRequested(Duplicate);
		return;
	}
	if (painting_ && !ctrl)
		switch (e->key())
		{
		case Qt::Key_BracketRight: nextOffer(1); return;
		case Qt::Key_BracketLeft: nextOffer(-1); return;
		case Qt::Key_F:
			if (placeValid_ && !stroking_)
				emit fitsRequested(hoverSquare_);
			return;
		}
	const qreal step = 120 / zoom_;
	switch (e->key())
	{
	case Qt::Key_Left: centerOn(center_ + QPointF(-step, 0)); break;
	case Qt::Key_Right: centerOn(center_ + QPointF(step, 0)); break;
	case Qt::Key_Up: centerOn(center_ + QPointF(0, -step)); break;
	case Qt::Key_Down: centerOn(center_ + QPointF(0, step)); break;
	case Qt::Key_Plus:
	case Qt::Key_Equal: zoomBy(1.25); break;
	case Qt::Key_Minus: zoomBy(0.8); break;
	case Qt::Key_1: setZoom(1); break;
	case Qt::Key_0: fitMap(); break;
	default: QWidget::keyPressEvent(e); return;
	}
}

void MapView::resizeEvent(QResizeEvent *)
{
	emit viewChanged();
}
