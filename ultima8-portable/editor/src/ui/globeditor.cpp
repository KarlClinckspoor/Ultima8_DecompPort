#include "ui/globeditor.h"

#include <QComboBox>
#include <QCursor>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

#include "ui/edits.h"
#include "ui/flowlayout.h"
#include "ui/maprender.h"

static const int Region = 512;

// x and y as a glob can keep them: odd, inside the region.
static uint16_t gridded(int v)
{
	return uint16_t(std::clamp(v, 1, Region - 1) | 1);
}

// ---- The canvas ----

GlobCanvas::GlobCanvas(QWidget *parent) : QWidget(parent)
{
	setMouseTracking(true);
	setFocusPolicy(Qt::StrongFocus);
	setMinimumSize(240, 200);
	fit();
}

void GlobCanvas::setItems(const World *world, const QVector<MapItem> &items)
{
	world_ = world;
	items_ = items;
	drag_ = None;
	const int before = int(selection_.size());
	selection_.erase(std::remove_if(selection_.begin(), selection_.end(), [&](int i) { return i >= items_.size(); }),
		selection_.end());
	if (!world_)
		stopPlacing();
	if (fitted_)
		fit();
	update();
	if (selection_.size() != before)
		emit selectionChanged();
}

void GlobCanvas::setSelection(const QVector<int> &items)
{
	QVector<int> now;
	for (int i : items)
		if (i >= 0 && i < items_.size() && !now.contains(i))
			now << i;
	if (now == selection_)
		return;
	selection_ = now;
	update();
	emit selectionChanged();
}

void GlobCanvas::fit()
{
	fitted_ = true;
	// The region's floor, and all that stands on it.
	QRectF all(-Region / 4, 0, Region / 2, Region / 4);
	if (world_)
		for (const MapRender::Entry &e : MapRender::arrange(world_->shapes(), items_))
			all = all.united(QRectF(e.rect));
	center_ = all.center();
	zoom_ = std::clamp(std::min(width() / (all.width() + 24), height() / (all.height() + 24)), 0.25, 4.0);
	update();
}

QPointF GlobCanvas::toRegion(QPointF widget) const
{
	return (widget - QPointF(width(), height()) / 2) / zoom_ + center_;
}

QPoint GlobCanvas::widgetAt(int x, int y, int z) const
{
	return ((MapRender::toScreen(x, y, z) - center_) * zoom_ + QPointF(width(), height()) / 2).toPoint();
}

int GlobCanvas::pick(QPointF widget) const
{
	if (!world_)
		return -1;
	const QPointF m = toRegion(widget);
	const QPoint pt(int(std::floor(m.x())), int(std::floor(m.y())));
	const std::vector<MapRender::Entry> entries = MapRender::arrange(world_->shapes(), items_);
	for (auto e = entries.rbegin(); e != entries.rend(); ++e)
		if (e->rect.contains(pt) && e->frame->hit(pt.x() - e->sx, pt.y() - e->sy, e->flip))
			return e->item;
	return -1;
}

void GlobCanvas::startPlacing(int shape, int frame)
{
	if (!world_)
		return;
	placing_ = true;
	placeValid_ = false;
	place_ = MapItem();
	place_.shape = uint16_t(shape);
	place_.frame = uint8_t(frame);
	place_.source = MapItem::Glob;
	lift_ = 0;
	setCursor(Qt::CrossCursor);
	setFocus();
	updatePlacement(mapFromGlobal(QCursor::pos()));
	update();
}

void GlobCanvas::stopPlacing()
{
	placing_ = placeValid_ = false;
	unsetCursor();
	update();
}

void GlobCanvas::updatePlacement(QPointF widget)
{
	placeValid_ = false;
	if (!placing_ || !world_ || !rect().contains(widget.toPoint()))
		return;
	const int under = pick(widget);
	int z = under >= 0 ? items_[under].z + world_->shapes().type(items_[under].shape).zSize * 8 : 0;
	z = std::clamp(z + lift_, 0, 250);
	const QPointF w = MapRender::toWorld(toRegion(widget), z);
	const int snap = std::max(2, snap_);
	auto align = [&](qreal v) { return gridded(int(std::lround((v + 1) / snap)) * snap - 1); };
	place_.x = align(w.x());
	place_.y = align(w.y());
	place_.z = uint8_t(z);
	placeValid_ = true;
	emit status(tr("Put shape %1:%2 at %3, %4, height %5 (click to place; wheel: higher or lower, Shift: by 1; "
		"right-click or Esc: stop)").arg(place_.shape).arg(place_.frame).arg(place_.x - 1).arg(place_.y - 1).arg(z));
}

QVector<MapItem> GlobCanvas::placement() const
{
	QVector<MapItem> out;
	if (!placing_ || !placeValid_ || !world_)
		return out;
	// Floors go as a block, as on the map, but not what has a height; what would be outside the region is left out.
	const TypeInfo &t = world_->shapes().type(place_.shape);
	const QSize block = t.family == FamilyGeneric && t.xSize && t.ySize && !t.zSize ? block_ : QSize(1, 1);
	for (int r = block.height() - 1; r >= 0; r--)
		for (int c = block.width() - 1; c >= 0; c--)
		{
			const int x = place_.x - c * t.worldX(), y = place_.y - r * t.worldY();
			if (x < 1 || y < 1)
				continue;
			MapItem it = place_;
			it.x = uint16_t(x);
			it.y = uint16_t(y);
			out << it;
		}
	return out;
}

QVector<MapItem> GlobCanvas::moved(int dx, int dy, int dz) const
{
	QVector<MapItem> out = items_;
	if (selection_.isEmpty())
		return out;
	// Together, and no further than the region and heights go.
	int lo[3] = {Region, Region, 255}, hi[3] = {0, 0, 0};
	for (int i : selection_)
	{
		const int at[3] = {items_[i].x, items_[i].y, items_[i].z};
		for (int k = 0; k < 3; k++)
		{
			lo[k] = std::min(lo[k], at[k]);
			hi[k] = std::max(hi[k], at[k]);
		}
	}
	dx = std::clamp(dx & ~1, 1 - lo[0], Region - 1 - hi[0]);
	dy = std::clamp(dy & ~1, 1 - lo[1], Region - 1 - hi[1]);
	dz = std::clamp(dz, -lo[2], 255 - hi[2]);
	for (int i : selection_)
	{
		out[i].x = uint16_t(out[i].x + dx);
		out[i].y = uint16_t(out[i].y + dy);
		out[i].z = uint8_t(out[i].z + dz);
	}
	return out;
}

void GlobCanvas::moveSelected(int dx, int dy, int dz)
{
	if (!selection_.isEmpty())
		emit edited(moved(dx, dy, dz), selection_, tr("Move %n item(s)", nullptr, int(selection_.size())));
}

void GlobCanvas::deleteSelected()
{
	if (selection_.isEmpty())
		return;
	QVector<MapItem> left;
	for (int i = 0; i < items_.size(); i++)
		if (!selection_.contains(i))
			left << items_[i];
	emit edited(left, QVector<int>(), tr("Delete %n item(s)", nullptr, int(selection_.size())));
}

void GlobCanvas::copySelected()
{
	if (selection_.isEmpty())
		return;
	// Beside the originals: to the side with room.
	const int step = std::max(2, snap_);
	QVector<MapItem> shifted = moved(step, 0, 0);
	if (shifted[selection_.first()].x == items_[selection_.first()].x)
		shifted = moved(-step, 0, 0);
	QVector<MapItem> all = items_;
	QVector<int> added;
	for (int i : selection_)
	{
		added << int(all.size());
		all << shifted[i];
	}
	emit edited(all, added, tr("Copy %n item(s)", nullptr, int(added.size())));
}

void GlobCanvas::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.fillRect(rect(), QColor(12, 12, 16));
	if (!world_)
	{
		p.setPen(Qt::gray);
		p.drawText(rect(), Qt::AlignCenter, tr("Open a glob, or make a new one."));
		return;
	}
	p.translate(width() / 2.0, height() / 2.0);
	p.scale(zoom_, zoom_);
	p.translate(-center_);
	auto grid = [&](const QColor &c, int from, int to, int step) {
		p.setPen(QPen(c, 1 / zoom_));
		for (int v = from; v <= to; v += step)
		{
			p.drawLine(MapRender::toScreen(v, 0, 0), MapRender::toScreen(v, Region, 0));
			p.drawLine(MapRender::toScreen(0, v, 0), MapRender::toScreen(Region, v, 0));
		}
	};
	grid(QColor(60, 60, 72), 128, Region - 128, 128);
	p.setRenderHint(QPainter::SmoothPixmapTransform, zoom_ < 1);
	const QVector<MapItem> shown = drag_ == Move && dragged_ ? moved(dx_, dy_, dz_) : items_;
	const std::vector<MapRender::Entry> entries = MapRender::arrange(world_->shapes(), shown);
	for (const MapRender::Entry &e : entries)
		MapRender::paintEntry(p, e, 1);
	p.setRenderHint(QPainter::Antialiasing, true);
	grid(QColor(255, 170, 60), 0, Region, Region);
	p.setBrush(Qt::NoBrush);
	p.setPen(QPen(QColor(255, 255, 0), 2 / zoom_));
	for (const MapRender::Entry &e : entries)
		if (selection_.contains(e.item))
			MapRender::paintBox(p, e);
	if (placing_)
	{
		p.setPen(QPen(QColor(120, 220, 255), 1.5 / zoom_));
		for (const MapRender::Entry &e : MapRender::arrange(world_->shapes(), placement()))
		{
			MapRender::paintEntry(p, e, 0.7);
			MapRender::paintBox(p, e);
		}
	}
	else if (items_.isEmpty())
	{
		p.resetTransform();
		p.setPen(Qt::gray);
		p.drawText(rect().adjusted(20, 20, -20, -20), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
			tr("This glob is empty. Double-click a shape in Shapes, then click here to put it down."));
	}
}

void GlobCanvas::mousePressEvent(QMouseEvent *e)
{
	if (!world_)
		return;
	setFocus();
	if (placing_)
	{
		if (e->button() == Qt::RightButton)
			stopPlacing();
		else if (e->button() == Qt::LeftButton)
		{
			updatePlacement(e->position());
			const QVector<MapItem> added = placement();
			if (added.isEmpty())
				return;
			QVector<int> select;
			for (int i = 0; i < added.size(); i++)
				select << int(items_.size()) + i;
			emit edited(items_ + added, select, tr("Add %n item(s)", nullptr, int(added.size())));
		}
		return;
	}
	pressAt_ = e->position();
	pressCenter_ = center_;
	dragged_ = false;
	dx_ = dy_ = dz_ = 0;
	drag_ = Pan;
	if (e->button() != Qt::LeftButton)
		return;
	const int item = pick(e->position());
	if (e->modifiers() & Qt::ControlModifier)
	{
		drag_ = None;
		if (item < 0)
			return;
		QVector<int> now = selection_;
		if (!now.removeAll(item))
			now << item;
		setSelection(now);
		return;
	}
	if (item >= 0)
	{
		drag_ = Move;
		if (!selection_.contains(item))
			setSelection({item});
	}
}

void GlobCanvas::mouseMoveEvent(QMouseEvent *e)
{
	if (placing_)
	{
		updatePlacement(e->position());
		update();
		return;
	}
	if (drag_ == None || !world_)
		return;
	const QPointF by = e->position() - pressAt_;
	if (!dragged_ && by.manhattanLength() < 4)
		return;
	dragged_ = true;
	if (drag_ == Pan)
	{
		fitted_ = false;
		center_ = pressCenter_ - by / zoom_;
	}
	else
	{
		// As on the map: Shift moves up and down, Alt goes without the snap.
		const QPointF d = by / zoom_;
		const int snap = e->modifiers() & Qt::AltModifier ? 2 : std::max(2, snap_);
		auto step = [](qreal v, int s) { return int(std::lround(v / s)) * s; };
		dx_ = dy_ = dz_ = 0;
		if (e->modifiers() & Qt::ShiftModifier)
			dz_ = step(-d.y(), e->modifiers() & Qt::AltModifier || snap_ < 8 ? 1 : 8);
		else
		{
			dx_ = step(4 * (d.y() + d.x() / 2), snap);
			dy_ = step(4 * (d.y() - d.x() / 2), snap);
		}
		emit status(tr("Move by %1, %2, %3 (Shift: up and down; Alt: without the snap)").arg(dx_).arg(dy_).arg(dz_));
	}
	update();
}

void GlobCanvas::mouseReleaseEvent(QMouseEvent *e)
{
	const Drag was = drag_;
	drag_ = None;
	if (was == Move && dragged_)
		moveSelected(dx_, dy_, dz_);
	else if (was == Pan && !dragged_ && e->button() == Qt::LeftButton)
		setSelection({});
	else if (was == Move && !dragged_)
		setSelection({pick(e->position())});
	dragged_ = false;
	update();
}

void GlobCanvas::wheelEvent(QWheelEvent *e)
{
	const int turn = e->angleDelta().y() ? e->angleDelta().y() : e->angleDelta().x();
	if (!turn)
		return;
	if (placing_ && !(e->modifiers() & Qt::ControlModifier))
	{
		lift_ = std::clamp(lift_ + (turn > 0 ? 1 : -1) * (e->modifiers() & Qt::ShiftModifier ? 1 : 8), -250, 250);
		updatePlacement(e->position());
		update();
		return;
	}
	const QPointF at = toRegion(e->position());
	zoom_ = std::clamp(zoom_ * std::pow(1.25, turn / 120.0), 0.25, 8.0);
	center_ += at - toRegion(e->position());
	fitted_ = false;
	update();
}

void GlobCanvas::keyPressEvent(QKeyEvent *e)
{
	const bool ctrl = e->modifiers() & Qt::ControlModifier, shift = e->modifiers() & Qt::ShiftModifier;
	const bool alt = e->modifiers() & Qt::AltModifier;
	const int s = alt ? 2 : std::max(2, snap_), up = shift || alt ? 1 : 8;
	if (e->key() == Qt::Key_Escape)
	{
		if (placing_)
			stopPlacing();
		else
			setSelection({});
		return;
	}
	switch (placing_ ? 0 : e->key())
	{
	case Qt::Key_Left: moveSelected(-s, 0, 0); return;
	case Qt::Key_Right: moveSelected(s, 0, 0); return;
	case Qt::Key_Up: moveSelected(0, -s, 0); return;
	case Qt::Key_Down: moveSelected(0, s, 0); return;
	case Qt::Key_PageUp: moveSelected(0, 0, up); return;
	case Qt::Key_PageDown: moveSelected(0, 0, -up); return;
	case Qt::Key_Delete:
	case Qt::Key_Backspace: deleteSelected(); return;
	case Qt::Key_BracketLeft:
	case Qt::Key_BracketRight:
	{
		if (!world_ || selection_.isEmpty())
			return;
		QVector<MapItem> now = items_;
		for (int i : selection_)
			if (const int n = world_->shapes().frameCount(now[i].shape); n > 0)
				now[i].frame = uint8_t((now[i].frame + (e->key() == Qt::Key_BracketRight ? 1 : n - 1)) % n);
		emit edited(now, selection_, tr("Change the frame"));
		return;
	}
	case Qt::Key_D:
		if (ctrl)
		{
			copySelected();
			return;
		}
		break;
	case Qt::Key_A:
		if (ctrl)
		{
			QVector<int> all;
			for (int i = 0; i < items_.size(); i++)
				all << i;
			setSelection(all);
			return;
		}
		break;
	case Qt::Key_0: fit(); return;
	}
	QWidget::keyPressEvent(e);
}

void GlobCanvas::resizeEvent(QResizeEvent *)
{
	if (fitted_)
		fit();
}

void GlobCanvas::leaveEvent(QEvent *)
{
	placeValid_ = false;
	update();
}

// ---- The tab ----

GlobEditor::GlobEditor(Editor *editor, QWidget *parent) : QWidget(parent), editor_(editor)
{
	canvas_ = new GlobCanvas;
	number_ = new QSpinBox;
	number_->setPrefix(tr("Glob "));
	number_->setKeyboardTracking(false);
	number_->setRange(1, 1);
	auto button = [this](const QString &text, const QString &tip) {
		auto *b = new QPushButton(text);
		b->setToolTip(tip);
		return b;
	};
	auto *all = button(tr("All Globs..."), tr("Every glob as a picture, to open one"));
	auto *fresh = button(tr("New"), tr("An empty glob, in a number nothing uses"));
	copy_ = button(tr("New as a Copy"), tr("A new glob with the same items, to change without changing this one"));
	copyForEgg_ = button(tr("Copy for the Selected Egg"), tr("Gives the glob egg selected on the map a copy of its own, "
		"so changes show at that egg only"));
	place_ = button(tr("Place on the Map"), tr("Puts a glob egg with this glob where you click on the map"));
	info_ = new QLabel;
	info_->setWordWrap(true);
	list_ = new QTreeWidget;
	list_->setHeaderLabels({tr("Shape"), tr("Name"), tr("X"), tr("Y"), tr("Height")});
	list_->setRootIsDecorated(false);
	list_->setUniformRowHeights(true);
	list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
	list_->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
	auto *box = new QGroupBox(tr("Item"));
	auto *form = new QFormLayout(box);
	const QString labels[5] = {tr("Shape"), tr("Frame"), tr("X"), tr("Y"), tr("Height")};
	const QString tips[5] = {tr("What it looks like and is"), tr("Which of the shape's pictures it shows ([ and ])"),
		tr("From the region's corner, down and to the right, in steps of 2"),
		tr("From the region's corner, down and to the left, in steps of 2"), tr("Above the egg's own height")};
	for (int i = 0; i < 5; i++)
	{
		fields_[i] = new QSpinBox;
		fields_[i]->setKeyboardTracking(false);
		fields_[i]->setRange(i == 0 ? 1 : 0, i == 0 ? 2047 : i == 1 || i == 4 ? 255 : Region - 2);
		fields_[i]->setSingleStep(i == 2 || i == 3 ? 2 : 1);
		fields_[i]->setToolTip(tips[i]);
		form->addRow(labels[i], fields_[i]);
		connect(fields_[i], &QSpinBox::valueChanged, this, [this, i](int v) { fieldChanged(i, v); });
	}
	duplicate_ = button(tr("Copy"), tr("Copies the selected items (Ctrl+D)"));
	remove_ = button(tr("Delete"), tr("Deletes the selected items (Delete)"));

	connect(number_, &QSpinBox::valueChanged, this, [this](int g) {
		if (!filling_)
			openGlob(g);
	});
	connect(all, &QPushButton::clicked, this, &GlobEditor::pickRequested);
	connect(fresh, &QPushButton::clicked, this, [this] { newGlob(false); });
	connect(copy_, &QPushButton::clicked, this, [this] { newGlob(true); });
	connect(copyForEgg_, &QPushButton::clicked, this, &GlobEditor::copyForEggRequested);
	connect(place_, &QPushButton::clicked, this, [this] {
		if (glob_ > 0)
			emit placeRequested(glob_);
	});
	connect(duplicate_, &QPushButton::clicked, canvas_, &GlobCanvas::copySelected);
	connect(remove_, &QPushButton::clicked, canvas_, &GlobCanvas::deleteSelected);
	connect(canvas_, &GlobCanvas::edited, this, &GlobEditor::change);
	connect(canvas_, &GlobCanvas::status, this, &GlobEditor::status);
	connect(canvas_, &GlobCanvas::selectionChanged, this, [this] {
		if (!filling_)
			updateFields();
	});
	connect(list_, &QTreeWidget::itemSelectionChanged, this, [this] {
		if (filling_)
			return;
		QVector<int> now;
		for (QTreeWidgetItem *row : list_->selectedItems())
			now << row->data(0, Qt::UserRole).toInt();
		canvas_->setSelection(now);
	});

	auto *top = new FlowLayout;
	for (QWidget *w : std::initializer_list<QWidget *>{number_, all, fresh, copy_, copyForEgg_, place_})
		top->addWidget(w);
	auto *buttons = new QHBoxLayout;
	buttons->addWidget(duplicate_);
	buttons->addWidget(remove_);
	auto *side = new QWidget;
	auto *sideLayout = new QVBoxLayout(side);
	sideLayout->setContentsMargins(0, 0, 0, 0);
	sideLayout->addWidget(list_, 1);
	sideLayout->addWidget(box);
	sideLayout->addLayout(buttons);
	auto *split = new QSplitter;
	split->addWidget(canvas_);
	split->addWidget(side);
	split->setStretchFactor(0, 3);
	split->setStretchFactor(1, 1);
	split->setSizes({700, 300});
	auto *v = new QVBoxLayout(this);
	v->addLayout(top);
	v->addWidget(info_);
	v->addWidget(split, 1);
	reload();
}

void GlobEditor::setWorld(const World *world)
{
	world_ = world;
	glob_ = egg_ = eggMap_ = -1;
	filling_ = true;
	number_->setMaximum(world_ ? std::max(1, world_->globCount() - 1) : 1);
	filling_ = false;
	canvas_->stopPlacing();
	canvas_->setSelection({});
	reload();
}

void GlobEditor::openGlob(int glob, int item)
{
	if (!world_ || glob <= 0 || glob >= world_->globCount())
		return;
	const bool other = glob != glob_;
	glob_ = glob;
	if (other)
	{
		canvas_->stopPlacing();
		canvas_->setSelection({});
	}
	reload();
	if (other)
		canvas_->fit();
	if (item >= 0)
		canvas_->setSelection({item});
}

bool GlobEditor::newGlob(bool copy)
{
	if (!world_)
		return false;
	// One with nothing in it that no egg names; the one open is passed over, so that New twice
	// gives two.
	const int free = world_->freeGlob(glob_);
	if (free < 0)
	{
		emit status(tr("GLOB.FLX has no free glob left (every one of its %1 is used).").arg(world_->globCount()));
		return false;
	}
	if (copy && glob_ > 0)
	{
		const QVector<MapItem> items = canvas_->items();
		if (!editor_->editGlob(free, items, tr("New glob %1 from %2").arg(free).arg(glob_)))
			return false;
	}
	openGlob(free);
	return true;
}

void GlobEditor::setEgg(int map, int egg)
{
	eggMap_ = map;
	egg_ = egg;
	const bool its = world_ && egg_ >= 0 && glob_ > 0 && world_->map(eggMap_).items[egg_].quality == glob_;
	copyForEgg_->setEnabled(its && !canvas_->items().isEmpty());
}

void GlobEditor::reload()
{
	const bool open = world_ && glob_ > 0;
	canvas_->setItems(open ? world_ : nullptr, open ? world_->globItems(glob_, MapItem()) : QVector<MapItem>());
	filling_ = true;
	if (open)
		number_->setValue(glob_);
	filling_ = false;
	number_->setEnabled(world_);
	copy_->setEnabled(open && !canvas_->items().isEmpty());
	place_->setEnabled(open);
	setEgg(eggMap_, egg_);
	QString text = tr("Open a glob from All Globs, or with Edit the Glob in a glob egg's Item window; or make a new one.");
	if (open)
	{
		const int uses = world_->globUses().value(glob_);
		text = tr("%n item(s). ", nullptr, int(canvas_->items().size()));
		if (uses == 0)
			text += tr("No egg puts it down yet: Place on the Map adds one.");
		else if (uses == 1)
			text += tr("One glob egg puts it down.");
		else
			text += tr("%1 glob eggs put it down: a change shows at every one of them. For just one, make a copy.").arg(uses);
	}
	info_->setText(text);
	fillList();
	updateFields();
}

void GlobEditor::fillList()
{
	filling_ = true;
	list_->clear();
	QList<QTreeWidgetItem *> rows;
	const QVector<MapItem> &items = canvas_->items();
	for (int i = 0; i < items.size(); i++)
	{
		const MapItem &it = items[i];
		auto *row = new QTreeWidgetItem({QStringLiteral("%1:%2").arg(it.shape).arg(it.frame),
			world_->usecode().className(it.shape), QString::number(it.x - 1), QString::number(it.y - 1), QString::number(it.z)});
		row->setData(0, Qt::UserRole, i);
		rows << row;
	}
	list_->addTopLevelItems(rows);
	filling_ = false;
}

void GlobEditor::updateFields()
{
	filling_ = true;
	const QVector<int> &chosen = canvas_->selection();
	list_->clearSelection();
	for (int i : chosen)
		if (QTreeWidgetItem *row = list_->topLevelItem(i))
			row->setSelected(true);
	if (!chosen.isEmpty())
		list_->scrollToItem(list_->topLevelItem(chosen.last()));
	const bool one = chosen.size() == 1;
	if (one)
	{
		const MapItem &it = canvas_->items()[chosen.first()];
		fields_[1]->setMaximum(std::max(int(it.frame), world_->shapes().frameCount(it.shape) - 1));
		const int values[5] = {it.shape, it.frame, it.x - 1, it.y - 1, it.z};
		for (int i = 0; i < 5; i++)
			fields_[i]->setValue(values[i]);
	}
	for (QSpinBox *f : fields_)
		f->setEnabled(one);
	duplicate_->setEnabled(!chosen.isEmpty());
	remove_->setEnabled(!chosen.isEmpty());
	filling_ = false;
}

void GlobEditor::fieldChanged(int field, int value)
{
	if (filling_ || canvas_->selection().size() != 1)
		return;
	const int i = canvas_->selection().first();
	QVector<MapItem> items = canvas_->items();
	MapItem &it = items[i];
	switch (field)
	{
	case 0:
		it.shape = uint16_t(value);
		it.frame = uint8_t(std::min<int>(it.frame, std::max(0, world_->shapes().frameCount(value) - 1)));
		break;
	case 1: it.frame = uint8_t(value); break;
	case 2: it.x = gridded(value + 1); break;
	case 3: it.y = gridded(value + 1); break;
	case 4: it.z = uint8_t(value); break;
	}
	change(items, {i}, tr("Change an item"));
}

void GlobEditor::change(const QVector<MapItem> &items, const QVector<int> &select, const QString &what)
{
	if (glob_ <= 0)
		return;
	if (editor_->editGlob(glob_, items, tr("%1 in glob %2").arg(what).arg(glob_)))
		canvas_->setSelection(select);
	else
		reload();	// the fields go back to what it is
}
