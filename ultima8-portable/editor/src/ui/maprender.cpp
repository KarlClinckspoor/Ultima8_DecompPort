#include "ui/maprender.h"

#include <QFontMetrics>
#include <QObject>
#include <QPainterPath>

#include <algorithm>
#include <climits>
#include <cmath>

#include "ui/names.h"

bool LayerOptions::operator==(const LayerOptions &o) const
{
	return fixed == o.fixed && nonFixed == o.nonFixed && globs == o.globs && npcs == o.npcs &&
		editorItems == o.editorItems && invisible == o.invisible && eggRanges == o.eggRanges &&
		labels == o.labels && globBorders == o.globBorders && playerView == o.playerView && roof == o.roof && heights == o.heights && collision == o.collision &&
		std::equal(std::begin(opacity), std::end(opacity), std::begin(o.opacity));
}

QPointF MapRender::toScreen(qreal x, qreal y, qreal z)
{
	const qreal x4 = x / 4, y4 = y / 4;
	return QPointF(x4 - y4, x4 / 2 + y4 / 2 - z);
}

QPointF MapRender::toWorld(QPointF s, qreal z)
{
	// sx = x4 - y4, sy + z = (x4 + y4) / 2
	const qreal sum = (s.y() + z) * 2;
	const qreal x4 = (sum + s.x()) / 2, y4 = (sum - s.x()) / 2;
	return QPointF(x4 * 4, y4 * 4);
}

void MapRender::build(const World &world, int map)
{
	world_ = &world;
	map_ = map;
	entries_.clear();
	cast_.clear();
	hidden_.clear();
	const MapData &m = world.map(map);
	const Shapes &shapes = world.shapes();
	entryOfItem_.assign(m.items.size(), -1);
	for (size_t i = 0; i < m.items.size(); i++)
	{
		const MapItem &it = m.items[i];
		if (!it.onMap())
			continue;
		const Frame *f = shapes.frame(it.shape, it.frame);
		if (!f)
			f = shapes.frame(0, 0);
		if (!f)
			continue;
		const TypeInfo &t = shapes.type(it.shape);
		Entry e;
		e.item = int(i);
		e.frame = f;
		e.flip = it.flipped();
		e.family = t.family;
		e.editor = t.editor;
		e.invisible = it.flags & FlagInvisible;
		e.trans = t.trans;
		e.draw = t.draw;
		e.unknown1 = t.unknown1;
		e.x = it.x >> 2;
		e.y = it.y >> 2;
		e.z = it.z;
		// getFootpad: a quarter of world x and y, x and y swapped when flipped.
		int xd = t.xSize * 8, yd = t.ySize * 8;
		if (e.flip)
			std::swap(xd, yd);
		e.xd = xd;
		e.yd = yd;
		e.zd = t.zSize * 8;
		if (e.zd == 0 && !t.fixed)
			e.zd = 1;
		e.sx = e.x - e.y;
		e.sy = (e.x >> 1) + (e.y >> 1) - e.z;
		e.rect = QRect(e.sx + f->left(e.flip), e.sy + f->top(), f->width, f->height);
		entries_.push_back(e);
	}
	bounds_ = QRect();
	for (const Entry &e : entries_)
		bounds_ = bounds_.united(e.rect);
	// Nothing to go by: the ground around the middle of the world.
	if (bounds_.isEmpty())
		bounds_ = QRect(-512, 4096 - 256, 1024, 512);
	sort();
	index();
	findGlobs();
}

int MapRender::entryOf(int item) const
{
	if (item < 0 || item >= int(entryOfItem_.size()))
		return -1;
	return entryOfItem_[item];
}

// DL_ItemNode::compare: 1 when a is drawn over b, 2 when under, 0 when their outlines miss.
static int compare(const MapRender::Entry &a, const MapRender::Entry &b)
{
	const int myXZ = a.x - a.z;
	if (myXZ - a.xd - a.zd >= b.x - b.z)
		return 0;
	if (myXZ <= (b.x - b.z) - b.xd - b.zd)
		return 0;
	const int myYZ = a.y - a.z, itsYZ = b.y - b.z;
	if (myYZ - a.yd - a.zd >= itsYZ)
		return 0;
	if (myYZ <= itsYZ - b.yd - b.zd)
		return 0;
	const int itsScreenX = b.x - b.y;
	if (a.sx - a.xd >= itsScreenX + b.yd)
		return 0;
	if (a.sx + a.yd <= itsScreenX - b.xd)
		return 0;

	if (a.x - a.xd >= b.x)
		return 1;
	if (a.x <= b.x - b.xd)
		return 2;
	if (a.y - a.yd >= b.y)
		return 1;
	if (a.y <= b.y - b.yd)
		return 2;

	const int itsTop = b.z + b.zd, myTop = a.z + a.zd;
	if (a.z >= itsTop && myTop > b.z)
		return 1;
	if (myTop <= b.z && a.z < itsTop)
		return 2;

	if (a.unknown1 && !b.unknown1)
		return 1;
	if (b.unknown1 && !a.unknown1)
		return 2;

	const int mySum = a.x - a.xd + a.y - a.yd + a.z + a.z;
	const int itsSum = b.x - b.xd + b.y - b.yd + b.z + b.z;
	if (mySum > itsSum)
		return 1;
	if (mySum < itsSum)
		return 2;
	return 0;
}

// The game keeps a graph of which overlapping item goes over which and draws it lower items
// first. Here the graph is built once for the whole map and walked to one drawing order.
void MapRender::sort()
{
	const int n = int(entries_.size());
	if (n == 0)
		return;
	// Items whose frames meet on screen, found through a grid of cells.
	const int cx = (bounds_.width() + Cell - 1) / Cell, cy = (bounds_.height() + Cell - 1) / Cell;
	std::vector<std::vector<int>> grid(size_t(cx) * cy);
	auto cellRange = [&](const QRect &r, int &x0, int &y0, int &x1, int &y1) {
		x0 = (r.left() - bounds_.left()) / Cell;
		y0 = (r.top() - bounds_.top()) / Cell;
		x1 = (r.right() - bounds_.left()) / Cell;
		y1 = (r.bottom() - bounds_.top()) / Cell;
	};
	for (int i = 0; i < n; i++)
	{
		int x0, y0, x1, y1;
		cellRange(entries_[i].rect, x0, y0, x1, y1);
		for (int y = y0; y <= y1; y++)
			for (int x = x0; x <= x1; x++)
				grid[size_t(y) * cx + x].push_back(i);
	}
	std::vector<std::vector<int>> below(static_cast<size_t>(n));	// below[i]: drawn before i
	for (int c = 0; c < cx * cy; c++)
	{
		const std::vector<int> &list = grid[c];
		const int gx = c % cx, gy = c / cx;
		for (size_t a = 0; a < list.size(); a++)
		{
			const Entry &ea = entries_[list[a]];
			for (size_t b = a + 1; b < list.size(); b++)
			{
				const Entry &eb = entries_[list[b]];
				const QRect common = ea.rect.intersected(eb.rect);
				if (common.isEmpty())
					continue;
				// Each pair once: in the cell holding the top left of where they meet.
				if ((common.left() - bounds_.left()) / Cell != gx || (common.top() - bounds_.top()) / Cell != gy)
					continue;
				int order = compare(ea, eb);
				if (order == 1)
					below[list[a]].push_back(list[b]);
				else if (order == 2)
					below[list[b]].push_back(list[a]);
			}
		}
	}

	// Depth first, lower items first; an item met again while its own walk is open is a loop,
	// which the game would also have had to break somewhere.
	std::vector<int> start(static_cast<size_t>(n));
	for (int i = 0; i < n; i++)
		start[i] = i;
	auto key = [&](int i) {
		const Entry &e = entries_[i];
		return e.x - e.xd + e.y - e.yd + 2 * e.z;
	};
	std::stable_sort(start.begin(), start.end(), [&](int a, int b) { return key(a) < key(b); });
	std::vector<uint8_t> state(size_t(n), 0);	// 0 new, 1 open, 2 done
	std::vector<int> order;
	order.reserve(size_t(n));
	std::vector<std::pair<int, size_t>> stack;
	for (int s : start)
	{
		if (state[s])
			continue;
		stack.push_back({s, 0});
		state[s] = 1;
		while (!stack.empty())
		{
			auto &[node, next] = stack.back();
			if (next < below[node].size())
			{
				int d = below[node][next++];
				if (state[d] == 0)
				{
					state[d] = 1;
					stack.push_back({d, 0});
				}
				continue;
			}
			state[node] = 2;
			order.push_back(node);
			stack.pop_back();
		}
	}
	std::vector<Entry> sorted;
	sorted.reserve(size_t(n));
	for (int i : order)
		sorted.push_back(entries_[i]);
	entries_.swap(sorted);
}

void MapRender::index()
{
	for (size_t i = 0; i < entries_.size(); i++)
		entryOfItem_[entries_[i].item] = int(i);
	cellsX_ = (bounds_.width() + Cell - 1) / Cell;
	cellsY_ = (bounds_.height() + Cell - 1) / Cell;
	cells_.assign(size_t(std::max(0, cellsX_ * cellsY_)), {});
	for (size_t i = 0; i < entries_.size(); i++)
	{
		const QRect &r = entries_[i].rect;
		const int x0 = (r.left() - bounds_.left()) / Cell, y0 = (r.top() - bounds_.top()) / Cell;
		const int x1 = (r.right() - bounds_.left()) / Cell, y1 = (r.bottom() - bounds_.top()) / Cell;
		for (int y = y0; y <= y1; y++)
			for (int x = x0; x <= x1; x++)
				cells_[size_t(y) * cellsX_ + x].push_back(int(i));
	}
}

std::vector<int> MapRender::candidates(const QRect &area) const
{
	std::vector<int> out;
	const QRect a = area.intersected(bounds_);
	if (a.isEmpty())
		return out;
	const int x0 = (a.left() - bounds_.left()) / Cell, y0 = (a.top() - bounds_.top()) / Cell;
	const int x1 = (a.right() - bounds_.left()) / Cell, y1 = (a.bottom() - bounds_.top()) / Cell;
	for (int y = y0; y <= y1; y++)
		for (int x = x0; x <= x1; x++)
		{
			const auto &cell = cells_[size_t(y) * cellsX_ + x];
			out.insert(out.end(), cell.begin(), cell.end());
		}
	std::sort(out.begin(), out.end());
	out.erase(std::unique(out.begin(), out.end()), out.end());
	return out;
}

bool MapRender::shows(const Entry &e, const LayerOptions &o) const
{
	const MapItem &it = world_->map(map_).items[e.item];
	switch (it.source)
	{
	case MapItem::Fixed: if (!o.fixed) return false; break;
	case MapItem::NonFixed: if (!o.nonFixed) return false; break;
	case MapItem::Glob: if (!o.globs) return false; break;
	case MapItem::Npc: if (!o.npcs) return false; break;
	}
	if (e.editor && !o.editorItems)
		return false;
	if (e.invisible && !o.invisible)
		return false;
	// Camera::_roof: what is not always drawn shows only below the roof height.
	if (!e.draw && e.z >= o.roof)
		return false;
	return true;
}

static bool inCircle(const XRay *x, QPointF pt)
{
	if (!x || !x->on)
		return false;
	const QPointF d = pt - x->center;
	return d.x() * d.x() + d.y() * d.y() <= x->radius * x->radius;
}

qreal MapRender::opacityOf(const Entry &e, const LayerOptions &o, const XRay *xray, QPointF pt) const
{
	const MapItem &it = world_->map(map_).items[e.item];
	qreal a = std::clamp<qreal>(o.opacity[it.source], 0, 1);
	// The game recolours what is under these through tables (XFORMPAL.DAT); a faint image is the
	// nearest thing here.
	if (e.invisible)
		a *= 0.35;
	else if (e.trans)
		a *= 0.6;
	if (inCircle(xray, pt) && e.z >= xray->height)
		a *= xray->opacity[it.source];
	return a;
}

// The three faces of an item's box the viewer sees: its footpad (TYPEFLAG.DAT's x and y size,
// 32 world units each) raised by its height (z size, 8 units each). Solid items, which block
// movement, are orange; the rest, which are walked through, blue and faint; land (what can be
// stood on) has a green top.
static QPolygonF boxOutline(const MapRender::Entry &e)
{
	const QPointF s(e.sx, e.sy);
	const qreal xd = e.xd, yd = e.yd, zd = e.zd;
	auto at = [&](qreal dx, qreal dy, qreal dz) { return s + QPointF(dx, dy - dz); };
	return QPolygonF() << at(0, 0, 0) << at(-xd, -xd / 2, 0) << at(-xd, -xd / 2, zd) << at(-xd + yd, -xd / 2 - yd / 2, zd)
		<< at(yd, -yd / 2, zd) << at(yd, -yd / 2, 0);
}

static void drawBox(QPainter &p, const MapRender::Entry &e, const TypeInfo &t, qreal opacity)
{
	if (e.xd <= 0 && e.yd <= 0)
		return;
	const QPointF s(e.sx, e.sy);
	const qreal xd = e.xd, yd = e.yd, zd = e.zd;
	auto at = [&](qreal dx, qreal dy, qreal dz) { return s + QPointF(dx, dy - dz); };
	const QPointF b0 = at(0, 0, 0), bx = at(-xd, -xd / 2, 0), by = at(yd, -yd / 2, 0);
	const QPointF t0 = at(0, 0, zd), tx = at(-xd, -xd / 2, zd), ty = at(yd, -yd / 2, zd);
	const QPointF txy = at(-xd + yd, -xd / 2 - yd / 2, zd);
	QColor base = t.solid ? QColor(225, 140, 60) : QColor(90, 150, 230);
	const int alpha = t.solid ? 255 : 110;
	auto shade = [&](qreal f) {
		QColor c = QColor::fromRgbF(base.redF() * f, base.greenF() * f, base.blueF() * f);
		c.setAlpha(alpha);
		return c;
	};
	p.setOpacity(opacity);
	p.setPen(QPen(QColor(0, 0, 0, 150), 0));
	p.setBrush(shade(0.62));
	p.drawPolygon(QPolygonF() << b0 << bx << tx << t0);
	p.setBrush(shade(0.8));
	p.drawPolygon(QPolygonF() << b0 << by << ty << t0);
	QColor top = t.land ? QColor(110, 200, 90, alpha) : shade(1.0);
	p.setBrush(top);
	p.drawPolygon(QPolygonF() << t0 << tx << txy << ty);
	p.setOpacity(1);
}

static void drawEntry(QPainter &p, const MapRender::Entry &e, qreal opacity)
{
	if (opacity <= 0.001)
		return;
	const QImage &img = e.flip ? e.frame->flipped : e.frame->image;
	if (opacity < 0.999)
	{
		p.setOpacity(opacity);
		p.drawImage(e.rect.topLeft(), img);
		p.setOpacity(1);
	}
	else
		p.drawImage(e.rect.topLeft(), img);
}

void MapRender::setCast(const QVector<MapItem> &cast, const QSet<int> &hidden)
{
	cast_.clear();
	hidden_ = hidden;
	if (!world_)
		return;
	int before = 0;
	for (const Entry &e : arrange(world_->shapes(), cast))
	{
		// Over the last of those it hides a part of, and over the characters behind it.
		for (int i : candidates(e.rect))
			if (i >= before && !hidden_.contains(entries_[i].item) && !entries_[i].editor && compare(e, entries_[i]) == 1)
				before = i + 1;
		cast_.push_back({e, before});
	}
}

void MapRender::paint(QPainter &p, const QRectF &area, const LayerOptions &o, const QSet<int> &skip, const XRay *xray) const
{
	const QRect a = area.toAlignedRect();
	auto drawAll = [&](const QRect &where, bool faded) {
		size_t next = 0;
		auto castBefore = [&](int i) {
			for (; next < cast_.size() && cast_[next].before <= i; next++)
				if (cast_[next].entry.rect.intersects(where) && !cast_[next].entry.invisible)
					drawEntry(p, cast_[next].entry, 1);
		};
		for (int i : candidates(where))
		{
			castBefore(i);
			const Entry &e = entries_[i];
			if (!e.rect.intersects(where) || !shows(e, o) || skip.contains(e.item) || hidden_.contains(e.item))
				continue;
			qreal alpha = opacityOf(e, o);
			if (faded && e.z >= xray->height)
				alpha *= xray->opacity[world_->map(map_).items[e.item].source];
			if (o.collision)
				drawBox(p, e, world_->shapes().type(world_->map(map_).items[e.item].shape), alpha);
			else
				drawEntry(p, e, alpha);
		}
		castBefore(INT_MAX);
	};
	if (!xray || !xray->on)
	{
		drawAll(a, false);
		return;
	}
	// Outside the circle as it is; inside it, again with what is above the height faded.
	QPainterPath circle;
	circle.addEllipse(xray->center, xray->radius, xray->radius);
	QPainterPath everything;
	everything.addRect(area);
	p.save();
	p.setClipPath(everything.subtracted(circle), Qt::IntersectClip);
	drawAll(a, false);
	p.restore();
	p.save();
	p.setClipPath(circle, Qt::IntersectClip);
	p.fillPath(circle, QColor(12, 12, 16));
	drawAll(circle.boundingRect().toAlignedRect().intersected(a), true);
	p.restore();
}

// An entry for an item that is not (or not yet) in the list.
static MapRender::Entry entryFor(const Shapes &shapes, const MapItem &it)
{
	MapRender::Entry e;
	e.frame = shapes.frame(it.shape, it.frame);
	if (!e.frame)
		e.frame = shapes.frame(0, 0);
	const TypeInfo &t = shapes.type(it.shape);
	e.flip = it.flipped();
	e.x = it.x >> 2;
	e.y = it.y >> 2;
	e.z = it.z;
	int xd = t.xSize * 8, yd = t.ySize * 8;
	if (e.flip)
		std::swap(xd, yd);
	e.xd = xd;
	e.yd = yd;
	e.zd = t.zSize * 8;
	if (e.zd == 0 && !t.fixed)
		e.zd = 1;
	e.sx = e.x - e.y;
	e.sy = (e.x >> 1) + (e.y >> 1) - e.z;
	if (e.frame)
		e.rect = QRect(e.sx + e.frame->left(e.flip), e.sy + e.frame->top(), e.frame->width, e.frame->height);
	return e;
}

static void outlineBox(QPainter &p, const MapRender::Entry &e);

void MapRender::paintGhost(QPainter &p, const MapItem &item, qreal opacity, qreal scale, bool outline) const
{
	if (!world_)
		return;
	const Entry e = entryFor(world_->shapes(), item);
	if (!e.frame)
		return;
	p.setOpacity(opacity);
	p.drawImage(e.rect.topLeft(), e.flip ? e.frame->flipped : e.frame->image);
	p.setOpacity(1);
	if (!outline)
		return;
	p.setBrush(Qt::NoBrush);
	p.setPen(QPen(QColor(120, 220, 255), 1.5 / scale));
	outlineBox(p, e);
}

QImage MapRender::renderOverview(const LayerOptions &o, qreal scale) const
{
	QSize size = (QSizeF(bounds_.size()) * scale).toSize().expandedTo(QSize(1, 1));
	QImage img(size, QImage::Format_ARGB32_Premultiplied);
	img.fill(Qt::black);
	QPainter p(&img);
	p.setRenderHint(QPainter::SmoothPixmapTransform, true);
	p.scale(scale, scale);
	p.translate(-bounds_.topLeft());
	for (const Entry &e : entries_)
		if (shows(e, o))
		{
			if (o.collision)
				drawBox(p, e, world_->shapes().type(world_->map(map_).items[e.item].shape), opacityOf(e, o));
			else
				drawEntry(p, e, opacityOf(e, o));
		}
	return img;
}

int MapRender::pick(QPoint pt, const LayerOptions &o, const XRay *xray) const
{
	std::vector<int> list = candidates(QRect(pt, QSize(1, 1)));
	for (auto it = list.rbegin(); it != list.rend(); ++it)
	{
		const Entry &e = entries_[*it];
		if (!shows(e, o) || opacityOf(e, o, xray, pt) < 0.2)
			continue;
		// In the collision view, what is pointed at is the box, not the picture.
		if (o.collision)
		{
			if ((e.xd > 0 || e.yd > 0) && boxOutline(e).containsPoint(pt, Qt::OddEvenFill))
				return e.item;
			continue;
		}
		if (!e.rect.contains(pt))
			continue;
		if (e.frame->hit(pt.x() - e.sx, pt.y() - e.sy, e.flip))
			return e.item;
	}
	return -1;
}

std::vector<int> MapRender::pickAll(QPoint pt, int radius, const LayerOptions &o) const
{
	std::vector<int> hits, nearby;
	const QRect box(pt - QPoint(radius, radius), QSize(2 * radius + 1, 2 * radius + 1));
	const std::vector<int> list = candidates(box);
	// Points spread over the circle: an item drawn at any of them is near.
	std::vector<QPoint> probes;
	const int step = std::max(1, radius / 4);
	for (int dy = -radius; dy <= radius; dy += step)
		for (int dx = -radius; dx <= radius; dx += step)
			if (dx * dx + dy * dy <= radius * radius && (dx || dy))
				probes.push_back(pt + QPoint(dx, dy));
	for (auto it = list.rbegin(); it != list.rend(); ++it)
	{
		const Entry &e = entries_[*it];
		if (!shows(e, o) || !e.rect.intersects(box))
			continue;
		auto hitAt = [&](QPoint q) { return e.rect.contains(q) && e.frame->hit(q.x() - e.sx, q.y() - e.sy, e.flip); };
		if (hitAt(pt))
			hits.push_back(e.item);
		else if (std::any_of(probes.begin(), probes.end(), hitAt))
			nearby.push_back(e.item);
	}
	hits.insert(hits.end(), nearby.begin(), nearby.end());
	return hits;
}

std::vector<int> MapRender::itemsIn(const QRectF &area, const LayerOptions &o) const
{
	std::vector<int> out;
	for (int i : candidates(area.toAlignedRect()))
	{
		const Entry &e = entries_[i];
		if (shows(e, o) && area.contains(QPointF(e.sx, e.sy)))
			out.push_back(e.item);
	}
	return out;
}

QVector<QPair<int, int>> MapRender::links(int item) const
{
	QVector<QPair<int, int>> out;
	if (!world_ || item < 0)
		return out;
	for (const Transition &t : world_->transitions())
		if (t.fromMap == map_ && t.toMap == map_ && t.fromItem >= 0 && t.toItem >= 0 &&
			(t.fromItem == item || t.toItem == item))
			out << qMakePair(t.fromItem, t.toItem);
	return out;
}

static QColor eggColor(const MapItem &it, int family)
{
	switch (family)
	{
	case FamilyTeleportEgg: return EggInfo::sends(it) ? QColor(255, 150, 30) : QColor(80, 220, 120);
	case FamilyMonsterEgg: return QColor(240, 70, 70);
	case FamilyUsecodeEgg: return QColor(190, 110, 255);
	case FamilyGlobEgg: return QColor(90, 170, 255);
	}
	return QColor(220, 220, 220);
}

// The footpad's box: the game's showFootpads outline (DL_ItemNode::draw).
static void outlineBox(QPainter &p, const MapRender::Entry &e)
{
	const QPointF s(e.sx, e.sy);
	const qreal xd = e.xd, yd = e.yd, zd = e.zd;
	auto at = [&](qreal dx, qreal dy, qreal dz) { return s + QPointF(dx, dy - dz); };
	const QPointF b0 = at(0, 0, 0), bx = at(-xd, -xd / 2, 0), by = at(yd, -yd / 2, 0);
	const QPointF t0 = at(0, 0, zd), tx = at(-xd, -xd / 2, zd), ty = at(yd, -yd / 2, zd);
	const QPointF txy = at(-xd + yd, -xd / 2 - yd / 2, zd);
	p.drawLine(b0, bx);
	p.drawLine(b0, by);
	p.drawLine(b0, t0);
	p.drawLine(by, ty);
	p.drawLine(bx, tx);
	p.drawLine(t0, ty);
	p.drawLine(t0, tx);
	p.drawLine(txy, ty);
	p.drawLine(txy, tx);
}

std::vector<MapRender::Entry> MapRender::arrange(const Shapes &shapes, const QVector<MapItem> &items)
{
	MapRender r;
	for (int i = 0; i < items.size(); i++)
	{
		Entry e = entryFor(shapes, items[i]);
		if (!e.frame)
			continue;
		e.item = i;
		r.entries_.push_back(e);
		r.bounds_ = r.bounds_.united(e.rect);
	}
	if (!r.bounds_.isEmpty())
		r.sort();
	return r.entries_;
}

void MapRender::paintEntry(QPainter &p, const Entry &e, qreal opacity)
{
	drawEntry(p, e, opacity);
}

void MapRender::paintBox(QPainter &p, const Entry &e)
{
	outlineBox(p, e);
}

QImage MapRender::picture(const Shapes &shapes, const QVector<MapItem> &items, QSize size)
{
	QImage img(size, QImage::Format_ARGB32_Premultiplied);
	img.fill(QColor(16, 16, 20));
	const std::vector<Entry> entries = arrange(shapes, items);
	QRect bounds;
	for (const Entry &e : entries)
		bounds = bounds.united(e.rect);
	if (bounds.isEmpty())
		return img;
	QPainter p(&img);
	const qreal s = std::min({1.0, size.width() / qreal(bounds.width()), size.height() / qreal(bounds.height())});
	p.setRenderHint(QPainter::SmoothPixmapTransform, s < 1);
	p.translate(size.width() / 2.0, size.height() / 2.0);
	p.scale(s, s);
	p.translate(-QRectF(bounds).center());
	for (const Entry &e : entries)
		drawEntry(p, e, 1);
	return img;
}

void MapRender::paintGroupGhost(QPainter &p, const QVector<MapItem> &items, qreal opacity) const
{
	if (world_)
		for (const Entry &e : arrange(world_->shapes(), items))
			drawEntry(p, e, opacity);
}

QRectF MapRender::playerScreen(int x, int y, int z)
{
	return QRectF((x >> 2) - (y >> 2) - 160, (x >> 3) + (y >> 3) - z - 100, 320, 200);
}

void MapRender::toCamera(const Shapes &shapes, int &x, int &y, int &z)
{
	const TypeInfo &t = shapes.type(1);
	// TypeFlag::getFootpad's display list units, taken from world x and y as they are.
	x = std::max(0, x - (t.xSize * 8 >> 1));
	y = std::max(0, y - (t.ySize * 8 >> 1));
	z = std::min(255, z + (t.zSize * 8 >> 1));
}

bool MapRender::regionRuns(int rx, int ry, int x, int y)
{
	if (rx < 0 || rx >= 64 || ry < 0 || ry >= 64)
		return false;
	const int cx = x >> 9, cy = y >> 9;
	const int sum = std::abs(rx + ry - cx - cy), diff = std::abs(rx - ry - cx + cy);
	// The corners are left out.
	return sum <= 7 && diff <= 3 && !(sum == 7 && diff == 3);
}

// The smallest convex outline around points.
static QPolygonF hullOf(QVector<QPointF> pts)
{
	std::sort(pts.begin(), pts.end(), [](const QPointF &a, const QPointF &b) {
		return a.x() < b.x() || (a.x() == b.x() && a.y() < b.y());
	});
	pts.erase(std::unique(pts.begin(), pts.end()), pts.end());
	if (pts.size() < 3)
		return QPolygonF(pts);
	auto turn = [](const QPointF &o, const QPointF &a, const QPointF &b) {
		return (a.x() - o.x()) * (b.y() - o.y()) - (a.y() - o.y()) * (b.x() - o.x());
	};
	QPolygonF hull;
	for (int pass = 0; pass < 2; pass++)
	{
		const int start = int(hull.size());
		for (const QPointF &q : pts)
		{
			while (hull.size() >= start + 2 && turn(hull[hull.size() - 2], hull.last(), q) <= 0)
				hull.removeLast();
			hull << q;
		}
		hull.removeLast();	// the other pass starts with it
		std::reverse(pts.begin(), pts.end());
	}
	return hull;
}

void MapRender::findGlobs()
{
	globBorders_.clear();
	const auto &items = world_->map(map_).items;
	QHash<int, QVector<QPointF>> corners;
	for (const Entry &e : entries_)
	{
		const MapItem &it = items[e.item];
		const int egg = it.source == MapItem::Glob ? it.parent : e.family == FamilyGlobEgg ? e.item : -1;
		if (egg < 0)
			continue;
		QVector<QPointF> &pts = corners[egg];
		const qreal xd = e.xd, yd = e.yd, zd = e.zd;
		for (const QPointF &d : {QPointF(0, 0), QPointF(-xd, -xd / 2), QPointF(yd, -yd / 2), QPointF(yd - xd, -(xd + yd) / 2)})
			pts << QPointF(e.sx, e.sy) + d << QPointF(e.sx, e.sy - zd) + d;
	}
	for (auto c = corners.cbegin(); c != corners.cend(); ++c)
	{
		GlobBorder b;
		b.egg = c.key();
		b.line = hullOf(c.value());
		b.rect = b.line.boundingRect();
		globBorders_.push_back(b);
	}
	std::sort(globBorders_.begin(), globBorders_.end(), [](const GlobBorder &a, const GlobBorder &b) { return a.egg < b.egg; });
}

QPolygonF MapRender::globBorder(int egg) const
{
	for (const GlobBorder &b : globBorders_)
		if (b.egg == egg)
			return b.line;
	return QPolygonF();
}

void MapRender::paintGlobBorders(QPainter &p, const QRectF &area, qreal scale, const Overlay &ov) const
{
	const auto &items = world_->map(map_).items;
	auto eggOf = [&](int i) {
		if (i < 0 || i >= int(items.size()))
			return -1;
		return items[i].source == MapItem::Glob ? items[i].parent : i;
	};
	const int chosen = eggOf(ov.primary), under = eggOf(ov.hovered);
	const GlobBorder *last[2] = {nullptr, nullptr};
	auto draw = [&](const GlobBorder &b, int strong) {
		// The same glob has the same color everywhere; neighbours mostly differ.
		QColor c = QColor::fromHsv(items[b.egg].quality * 67 % 360, 170, 255);
		if (strong)
		{
			QColor fill = c;
			fill.setAlpha(45);
			p.setBrush(fill);
		}
		else
			p.setBrush(Qt::NoBrush);
		p.setPen(QPen(c, (strong ? 3 : 1.3) / scale));
		p.drawPolygon(b.line);
		// Where the egg itself is.
		if (const int e = entryOf(b.egg); e >= 0)
		{
			p.setBrush(c);
			p.setPen(Qt::NoPen);
			p.drawEllipse(QPointF(entries_[e].sx, entries_[e].sy), 2.5 / scale, 2.5 / scale);
		}
	};
	for (const GlobBorder &b : globBorders_)
	{
		if (!b.rect.adjusted(-2, -2, 2, 2).intersects(area))
			continue;
		if (b.egg == chosen)
			last[1] = &b;
		else if (b.egg == under)
			last[0] = &b;
		else
			draw(b, 0);
	}
	for (const GlobBorder *b : last)
		if (b)
			draw(*b, 1);
	p.setBrush(Qt::NoBrush);
}

void MapRender::paintPlayerView(QPainter &p, qreal scale, const Overlay &ov) const
{
	if (!ov.standing)
		return;
	const QColor running(255, 170, 60), seen(255, 255, 255);
	// The edges between a region that runs and one that does not, on the ground at the place.
	QVector<QLineF> edges;
	int x = ov.x, y = ov.y, z = ov.z;
	toCamera(world_->shapes(), x, y, z);
	const int cx = x >> 9, cy = y >> 9;
	for (int rx = cx - 5; rx <= cx + 5; rx++)
		for (int ry = cy - 5; ry <= cy + 5; ry++)
		{
			if (!regionRuns(rx, ry, x, y))
				continue;
			const qreal x0 = rx * 512, y0 = ry * 512, x1 = x0 + 512, y1 = y0 + 512;
			auto edge = [&](int nx, int ny, qreal ax, qreal ay, qreal bx, qreal by) {
				if (!regionRuns(nx, ny, x, y))
					edges << QLineF(toScreen(ax, ay, ov.z), toScreen(bx, by, ov.z));
			};
			edge(rx - 1, ry, x0, y0, x0, y1);
			edge(rx + 1, ry, x1, y0, x1, y1);
			edge(rx, ry - 1, x0, y0, x1, y0);
			edge(rx, ry + 1, x0, y1, x1, y1);
		}
	p.setPen(QPen(QColor(0, 0, 0, 200), 6 / scale));
	p.drawLines(edges);
	p.setPen(QPen(running, 3 / scale));
	p.drawLines(edges);
	const QRectF screen = playerScreen(x, y, z);
	p.setBrush(Qt::NoBrush);
	p.setPen(QPen(QColor(0, 0, 0, 160), 4 / scale));
	p.drawRect(screen);
	p.setPen(QPen(seen, 2 / scale));
	p.drawRect(screen);
	// Where the Avatar stands.
	const QPointF at = toScreen(ov.x, ov.y, ov.z);
	p.drawLine(at - QPointF(5, 0) / scale, at + QPointF(5, 0) / scale);
	p.drawLine(at - QPointF(0, 5) / scale, at + QPointF(0, 5) / scale);
}

void MapRender::paintOverlays(QPainter &p, const QRectF &area, const LayerOptions &o, qreal scale, const Overlay &ov) const
{
	const MapData &m = world_->map(map_);
	const qreal pen = 1.0 / scale;
	if (o.globBorders)
		paintGlobBorders(p, area, scale, ov);
	if (o.playerView)
		paintPlayerView(p, scale, ov);
	if (o.editorItems && (o.eggRanges || o.labels))
	{
		QFont font = p.font();
		font.setPixelSize(std::max(1, int(11 / scale)));
		p.setFont(font);
		const QRect wide = area.toAlignedRect().adjusted(-600, -400, 600, 400);
		for (int i : candidates(wide))
		{
			const Entry &e = entries_[i];
			if (!(e.family == FamilyTeleportEgg || e.family == FamilyMonsterEgg ||
				e.family == FamilyUsecodeEgg || e.family == FamilyGlobEgg) || !shows(e, o))
				continue;
			const MapItem &it = m.items[e.item];
			const QColor c = eggColor(it, e.family);
			if (o.eggRanges && e.family != FamilyGlobEgg)
			{
				// EggHatcher::process: the avatar is inside when within range * 32 either side.
				const qreal rx = EggInfo::xRange(it) * 32, ry = EggInfo::yRange(it) * 32;
				QPolygonF poly;
				poly << toScreen(it.x - rx, it.y - ry, it.z) << toScreen(it.x + rx, it.y - ry, it.z)
					<< toScreen(it.x + rx, it.y + ry, it.z) << toScreen(it.x - rx, it.y + ry, it.z);
				QColor fill = c;
				fill.setAlpha(40);
				p.setBrush(fill);
				p.setPen(QPen(c, pen));
				p.drawPolygon(poly);
			}
			// Glob eggs are everywhere (each stands for a patch of floor), so they are named only
			// close up.
			if (o.labels && scale >= (e.family == FamilyGlobEgg ? 4.0 : 0.75))
			{
				QString text;
				const World &w = *world_;
				switch (e.family)
				{
				case FamilyTeleportEgg:
					if (!EggInfo::sends(it))
						text = QStringLiteral("◎ #%1").arg(EggInfo::teleportId(it));
					else if (EggInfo::destMap(it) == map_)
						text = QObject::tr("→ here #%1").arg(EggInfo::teleportId(it));
					else
						text = QStringLiteral("→ %1 #%2").arg(Names::mapShort(EggInfo::destMap(it))).arg(EggInfo::teleportId(it));
					break;
				case FamilyMonsterEgg:
				{
					QString name = w.usecode().className(EggInfo::monsterShape(it));
					text = QStringLiteral("monster %1").arg(name.isEmpty() ? QString::number(EggInfo::monsterShape(it)) : name);
					break;
				}
				case FamilyUsecodeEgg:
					text = w.usecode().className(w.classOf(it));
					if (text.isEmpty())
						text = QStringLiteral("egg %1").arg(it.quality);
					break;
				case FamilyGlobEgg:
					text = QStringLiteral("glob %1").arg(it.quality);
					break;
				}
				const QPointF at(e.sx, e.sy - e.frame->yoff - 3 / scale);
				QFontMetricsF fm(p.font());
				QRectF box(at.x() - fm.horizontalAdvance(text) / 2 - 2 / scale, at.y() - fm.height(),
					fm.horizontalAdvance(text) + 4 / scale, fm.height());
				p.setPen(Qt::NoPen);
				p.setBrush(QColor(0, 0, 0, 170));
				p.drawRect(box);
				p.setPen(c);
				p.drawText(box, Qt::AlignCenter, text);
			}
		}
	}
	p.setBrush(Qt::NoBrush);
	for (int item : ov.related)
		if (const int r = entryOf(item); r >= 0)
		{
			p.setPen(QPen(QColor(60, 230, 255), 2 * pen));
			outlineBox(p, entries_[r]);
			p.setPen(QPen(QColor(60, 230, 255, 140), pen, Qt::DashLine));
			p.drawRect(QRectF(entries_[r].rect).adjusted(-1, -1, 1, 1));
		}
	for (int item : ov.selected)
	{
		const int sel = entryOf(item);
		if (sel < 0)
			continue;
		const Entry &e = entries_[sel];
		const bool primary = item == ov.primary;
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(primary ? QColor(255, 255, 0) : QColor(255, 200, 60), (primary ? 2 : 1.5) * pen));
		outlineBox(p, e);
		if (primary)
		{
			p.setPen(QPen(QColor(255, 255, 0, 160), pen, Qt::DashLine));
			p.drawRect(QRectF(e.rect).adjusted(-1, -1, 1, 1));
		}
	}
	if (const int h = entryOf(ov.highlight); h >= 0)
	{
		const Entry &e = entries_[h];
		p.setBrush(QColor(255, 80, 255, 50));
		p.setPen(QPen(QColor(255, 80, 255), 1.5 * pen));
		p.drawRect(QRectF(e.rect));
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(QColor(255, 80, 255), 2.5 * pen));
		outlineBox(p, e);
	}

	// Bottom and top heights.
	QVector<int> show;
	if (o.heights)
	{
		show = ov.selected;
		if (ov.hovered >= 0 && !show.contains(ov.hovered))
			show << ov.hovered;
	}
	if (ov.highlight >= 0 && !show.contains(ov.highlight))
		show << ov.highlight;
	for (int item : show)
		if (const int k = entryOf(item); k >= 0)
			paintHeights(p, entries_[k], world_->map(map_).items[entries_[k].item], scale);

	// Where teleport eggs (and usecode that teleports to an egg) lead on this map.
	QVector<QPair<int, int>> lines;
	for (int item : {ov.hovered, ov.primary})
		for (const auto &l : links(item))
			if (!lines.contains(l))
				lines << l;
	for (const auto &l : lines)
	{
		const int a = entryOf(l.first), b = entryOf(l.second);
		if (a < 0 || b < 0)
			continue;
		const QPointF from(entries_[a].sx, entries_[a].sy), to(entries_[b].sx, entries_[b].sy);
		const QColor c(255, 150, 30);
		p.setBrush(Qt::NoBrush);
		p.setPen(QPen(QColor(0, 0, 0, 160), 4 * pen, Qt::SolidLine, Qt::RoundCap));
		p.drawLine(from, to);
		p.setPen(QPen(c, 2 * pen, Qt::DashLine, Qt::RoundCap));
		p.drawLine(from, to);
		// An arrow head at the destination, and a ring around it.
		const QLineF back(to, from);
		if (back.length() > 0)
		{
			QLineF side1 = back, side2 = back;
			side1.setLength(10 * pen);
			side1.setAngle(back.angle() + 25);
			side2.setLength(10 * pen);
			side2.setAngle(back.angle() - 25);
			p.setPen(QPen(c, 2 * pen));
			p.setBrush(c);
			p.drawPolygon(QPolygonF() << to << side1.p2() << side2.p2());
		}
		p.setBrush(Qt::NoBrush);
		p.drawEllipse(to, 8 * pen, 8 * pen);
	}
}

// An item's footpad with its bottom face (blue) and top face (orange), labelled with their heights.
void MapRender::paintItemHeights(QPainter &p, const MapItem &item, qreal scale) const
{
	if (world_)
		paintHeights(p, entryFor(world_->shapes(), item), item, scale);
}

void MapRender::paintHeights(QPainter &p, const Entry &e, const MapItem &it, qreal scale) const
{
	const qreal pen = 1.0 / scale;
	const QPointF s(e.sx, e.sy);
	const qreal xd = e.xd, yd = e.yd, zd = e.zd;
	auto at = [&](qreal dx, qreal dy, qreal dz) { return s + QPointF(dx, dy - dz); };
	auto face = [&](qreal dz) {
		return QPolygonF() << at(0, 0, dz) << at(-xd, -xd / 2, dz) << at(-xd + yd, -xd / 2 - yd / 2, dz)
			<< at(yd, -yd / 2, dz);
	};
	p.setPen(QPen(QColor(80, 160, 255), 1.5 * pen));
	p.setBrush(QColor(80, 160, 255, 70));
	p.drawPolygon(face(0));
	p.setPen(QPen(QColor(255, 170, 60), 1.5 * pen));
	p.setBrush(QColor(255, 170, 60, 70));
	p.drawPolygon(face(zd));
	p.setPen(QPen(QColor(230, 230, 230, 200), pen, Qt::DotLine));
	for (const QPointF &c : {at(0, 0, 0), at(-xd, -xd / 2, 0), at(yd, -yd / 2, 0), at(-xd + yd, -xd / 2 - yd / 2, 0)})
		p.drawLine(c, c - QPointF(0, zd));
	const int top = it.z + world_->shapes().type(it.shape).zSize * 8;
	QFont font = p.font();
	font.setPixelSize(std::max(1, int(11 / scale)));
	p.setFont(font);
	const QFontMetricsF fm(font);
	auto label = [&](QPointF where, const QString &text, const QColor &c) {
		const QRectF box(where.x() + 3 * pen, where.y() - fm.height() / 2, fm.horizontalAdvance(text) + 4 * pen, fm.height());
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(0, 0, 0, 180));
		p.drawRect(box);
		p.setPen(c);
		p.drawText(box, Qt::AlignCenter, text);
	};
	label(at(yd, -yd / 2, 0), QObject::tr("z %1").arg(it.z), QColor(120, 190, 255));
	label(at(yd, -yd / 2, zd), QObject::tr("top %1").arg(top), QColor(255, 190, 100));
	p.setBrush(Qt::NoBrush);
}
