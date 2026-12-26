#include "ui/globpicker.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

#include "data/world.h"
#include "ui/flowlayout.h"
#include "ui/maprender.h"

static const int GlobIcon = 128;

void GlobModel::setWorld(const World *world)
{
	beginResetModel();
	world_ = world;
	globs_.clear();
	uses_.clear();
	icons_.clear();
	endResetModel();
}

void GlobModel::setFits(const QVector<GlobFit::Choice> &fits, int sides)
{
	// A glob that fits at two heights is listed once, at the better.
	fits_.clear();
	QSet<int> seen;
	for (const auto &c : fits)
		if (!seen.contains(c.glob))
		{
			seen << c.glob;
			fits_ << c;
		}
	sides_ = sides;
}

const GlobFit::Choice *GlobModel::fitOf(int glob) const
{
	if (shown_ == Fits)
		for (const auto &c : fits_)
			if (c.glob == glob)
				return &c;
	return nullptr;
}

void GlobModel::fill(const QString &text, Order order)
{
	beginResetModel();
	globs_.clear();
	uses_.clear();
	shown_ = order;
	if (world_)
	{
		uses_ = world_->globUses();
		const QString want = text.trimmed();
		bool isNumber = false, isShape = false;
		const int number = want.toInt(&isNumber);
		const int shape = want.startsWith(QLatin1String("shape:"), Qt::CaseInsensitive) ? want.mid(6).toInt(&isShape) : -1;
		QHash<int, int> sizes;
		// The game takes glob 0 for none.
		for (int g = 1; g < world_->globCount(); g++)
		{
			const QVector<MapItem> items = world_->globItems(g, MapItem());
			if (items.isEmpty())
				continue;
			bool match = want.isEmpty() || (isNumber && g == number);
			for (int i = 0; i < items.size() && !match && !isNumber; i++)
				match = isShape ? items[i].shape == shape
					: world_->usecode().className(items[i].shape).contains(want, Qt::CaseInsensitive);
			if (!match)
				continue;
			globs_ << g;
			sizes[g] = int(items.size());
		}
		if (order == Fits)
		{
			const QSet<int> match(globs_.begin(), globs_.end());
			globs_.clear();
			for (const auto &c : fits_)
				if (match.contains(c.glob))
					globs_ << c.glob;
		}
		else if (order != ByNumber)
		{
			const QHash<int, int> &by = order == MostUsed ? uses_ : sizes;
			std::stable_sort(globs_.begin(), globs_.end(), [&](int a, int b) { return by.value(a) > by.value(b); });
		}
	}
	endResetModel();
}

int GlobModel::rowCount(const QModelIndex &parent) const
{
	return parent.isValid() ? 0 : int(globs_.size());
}

QVariant GlobModel::data(const QModelIndex &index, int role) const
{
	const int glob = globAt(index.row());
	if (glob < 0 || !world_)
		return QVariant();
	switch (role)
	{
	case Qt::DisplayRole:
		if (const auto *c = fitOf(glob))
			return tr("%1\nfits %2 of %3").arg(glob).arg(c->sides).arg(sides_);
		return tr("%1\nused %2×").arg(glob).arg(uses(glob));
	case Qt::ToolTipRole:
		return tr("Glob %1: %n item(s), put down by %2 eggs", nullptr, int(world_->globItems(glob, MapItem()).size()))
			.arg(glob).arg(uses(glob));
	case Qt::DecorationRole:
	{
		const QByteArray record = world_->globRecord(glob);
		auto it = icons_.find(record);
		if (it == icons_.end())
			it = icons_.insert(record, QPixmap::fromImage(MapRender::picture(world_->shapes(),
				world_->globItems(glob, MapItem()), QSize(GlobIcon, GlobIcon))));
		return *it;
	}
	}
	return QVariant();
}

GlobPicker::GlobPicker(QWidget *parent) : QWidget(parent)
{
	model_ = new GlobModel(this);
	filter_ = new QLineEdit;
	filter_->setPlaceholderText(tr("Glob number, shape:82, or the name of a shape in it"));
	filter_->setClearButtonEnabled(true);
	order_ = new QComboBox;
	order_->addItem(tr("By number"), GlobModel::ByNumber);
	order_->addItem(tr("Most used first"), GlobModel::MostUsed);
	order_->addItem(tr("Most items first"), GlobModel::MostItems);
	order_->addItem(tr("What fits the square"), GlobModel::Fits);
	order_->setItemData(order_->count() - 1, tr("What the maps have beside the globs around a square: the selected glob "
		"egg's, or the one F was pressed over while painting. The likeliest first"), Qt::ToolTipRole);
	list_ = new QListView;
	list_->setModel(model_);
	list_->setViewMode(QListView::IconMode);
	list_->setIconSize(QSize(GlobIcon, GlobIcon));
	list_->setGridSize(QSize(GlobIcon + 14, GlobIcon + 42));
	list_->setResizeMode(QListView::Adjust);
	list_->setMovement(QListView::Static);
	list_->setUniformItemSizes(true);
	list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
	count_ = new QLabel;
	info_ = new QLabel;
	info_->setWordWrap(true);
	place_ = new QPushButton(tr("Place on the Map"));
	place_->setToolTip(tr("Then click on the map to put a glob egg with this glob there; right-click or Esc to stop. "
		"Double-click a glob does the same."));
	paint_ = new QPushButton(tr("Paint on the Map"));
	paint_->setCheckable(true);
	paint_->setToolTip(tr("Then drag over the map: each 512-unit square passed gets one glob egg, with Shift each in the "
		"rectangle. Ctrl+click on the map takes the glob and height from there; right-click or Esc to stop.\n"
		"Choose several globs here (Ctrl or Shift and click) and each square gets one of them by chance."));
	height_ = new QSpinBox;
	height_->setRange(0, 250);
	height_->setSingleStep(8);
	height_->setToolTip(tr("How high the painted glob eggs are; the wheel over the map changes it too"));
	keep_ = new QCheckBox(tr("Only empty squares"));
	keep_->setToolTip(tr("Leave squares that have a glob as they are. Otherwise painting gives them the new one."));
	match_ = new QCheckBox(tr("Fit the neighbours"));
	match_->setToolTip(tr("Each square gets a glob, and the height, that the maps have beside those around it: one of the "
		"chosen globs when there are several, else any. The first square, with nothing around it, gets the chosen one."));
	use_ = new QPushButton(tr("Give to the Selected Egg"));
	use_->setToolTip(tr("The glob egg selected on the map puts this glob down instead of its own"));
	edit_ = new QPushButton(tr("Edit..."));
	edit_->setToolTip(tr("Change what this glob puts down, in the Globs tab"));
	auto *fresh = new QPushButton(tr("New..."));
	fresh->setToolTip(tr("An empty glob, in the Globs tab"));
	connect(edit_, &QPushButton::clicked, this, [this] {
		if (glob_ > 0)
			emit editRequested(glob_);
	});
	connect(fresh, &QPushButton::clicked, this, &GlobPicker::newRequested);
	later_ = new QTimer(this);
	later_->setSingleShot(true);
	later_->setInterval(200);

	connect(later_, &QTimer::timeout, this, &GlobPicker::refill);
	connect(filter_, &QLineEdit::textChanged, later_, qOverload<>(&QTimer::start));
	connect(order_, &QComboBox::currentIndexChanged, this, &GlobPicker::refill);
	connect(list_->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &i) {
		if (i.isValid())
			glob_ = model_->globAt(i.row());
		updateInfo();
	});
	connect(list_->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this] {
		if (filling_)
			return;
		chosen_.clear();
		for (const QModelIndex &i : list_->selectionModel()->selectedIndexes())
			chosen_ << model_->globAt(i.row());
		std::sort(chosen_.begin(), chosen_.end());
		if (const int height = chosen_.isEmpty() ? -1 : fitHeight(chosen_.contains(glob_) ? glob_ : chosen_.first()); height >= 0)
			height_->setValue(height);
		updateInfo();
		emit paintChanged();
	});
	connect(match_, &QCheckBox::toggled, this, &GlobPicker::paintChanged);
	connect(paint_, &QPushButton::clicked, this, &GlobPicker::paintRequested);
	connect(height_, &QSpinBox::valueChanged, this, &GlobPicker::paintChanged);
	connect(keep_, &QCheckBox::toggled, this, &GlobPicker::paintChanged);
	// Also one that was chosen already, at another height.
	connect(list_, &QListView::clicked, this, [this](const QModelIndex &i) {
		if (const int height = fitHeight(model_->globAt(i.row())); height >= 0)
			height_->setValue(height);
	});
	connect(list_, &QListView::doubleClicked, this, [this](const QModelIndex &i) {
		if (model_->globAt(i.row()) >= 0)
			emit placeRequested(model_->globAt(i.row()));
	});
	connect(place_, &QPushButton::clicked, this, [this] {
		if (glob_ > 0)
			emit placeRequested(glob_);
	});
	connect(use_, &QPushButton::clicked, this, [this] {
		if (glob_ > 0)
			emit useRequested(glob_);
	});

	auto *top = new QHBoxLayout;
	top->addWidget(filter_, 1);
	top->addWidget(order_);
	auto *bottom = new FlowLayout;
	for (QPushButton *b : {place_, paint_, use_, edit_, fresh})
		bottom->addWidget(b);
	how_ = new QWidget;
	auto *painting = new FlowLayout(how_);
	painting->setContentsMargins(0, 0, 0, 0);
	painting->addWidget(new QLabel(tr("Height")));
	painting->addWidget(height_);
	painting->addWidget(keep_);
	painting->addWidget(match_);
	how_->hide();
	connect(paint_, &QPushButton::toggled, how_, &QWidget::setVisible);
	auto *v = new QVBoxLayout(this);
	v->addLayout(top);
	v->addWidget(count_);
	v->addWidget(list_, 1);
	v->addWidget(info_);
	v->addLayout(bottom);
	v->addWidget(how_);
	updateInfo();
}

void GlobPicker::setWorld(const World *world)
{
	later_->stop();
	world_ = world;
	glob_ = egg_ = eggMap_ = -1;
	chosen_.clear();
	fitMap_ = fitSquare_ = -1;
	model_->setWorld(world);
	if (world_ && isVisible())
		refill();
	updateInfo();
}

void GlobPicker::refill()
{
	later_->stop();
	const int keep = glob_;
	const QVector<int> before = chosen_;
	filling_ = true;
	const auto order = GlobModel::Order(order_->currentData().toInt());
	const bool asked = order == GlobModel::Fits && world_ && fit_ && fitSquare_ >= 0;
	if (order == GlobModel::Fits)
	{
		const GlobFit::Sides sides = asked ? GlobFit::around(GlobFit::placed(*world_, fitMap_), fitSquare_) : GlobFit::Sides();
		model_->setFits(asked ? fit_->fits(sides) : QVector<GlobFit::Choice>(), GlobFit::count(sides));
	}
	model_->fill(filter_->text(), order);
	count_->setText(order == GlobModel::Fits && !asked ? tr("Select a glob egg, or press F over a square while painting")
		: asked ? tr("%n glob(s) for square %1, %2", nullptr, model_->rowCount()).arg(fitSquare_ & 63).arg(fitSquare_ >> 6)
		: tr("%n glob(s)", nullptr, model_->rowCount()));
	const int row = model_->rowOf(keep);
	glob_ = row >= 0 ? keep : -1;
	if (row >= 0)
	{
		list_->setCurrentIndex(model_->index(row));
		list_->scrollTo(model_->index(row), QAbstractItemView::PositionAtCenter);
	}
	// Those chosen stay so, but for any that are not listed now.
	chosen_.clear();
	for (int g : before)
		if (const int r = model_->rowOf(g); r >= 0)
		{
			list_->selectionModel()->select(model_->index(r), QItemSelectionModel::Select);
			chosen_ << g;
		}
	filling_ = false;
	updateInfo();
	if (chosen_ != before)
		emit paintChanged();
}

void GlobPicker::choose(const QVector<int> &globs)
{
	glob_ = globs.isEmpty() ? -1 : globs.first();
	chosen_ = globs;
	std::sort(chosen_.begin(), chosen_.end());
	refill();
	emit paintChanged();
}

bool GlobPicker::paintFits() const { return match_->isChecked(); }
void GlobPicker::setPaintFits(bool on) { match_->setChecked(on); }

void GlobPicker::showFits(int map, int square)
{
	fitMap_ = map;
	fitSquare_ = square;
	filter_->clear();
	const QSignalBlocker block(order_);
	order_->setCurrentIndex(order_->findData(GlobModel::Fits));
	refill();
	list_->scrollToTop();
}

int GlobPicker::fitHeight(int glob) const
{
	const GlobFit::Choice *c = model_->fitOf(glob);
	return c ? c->height : -1;
}

int GlobPicker::paintHeight() const { return height_->value(); }
void GlobPicker::setPaintHeight(int height) { height_->setValue(height); }
bool GlobPicker::paintReplaces() const { return !keep_->isChecked(); }
void GlobPicker::setPaintReplaces(bool on) { keep_->setChecked(!on); }
void GlobPicker::setPainting(bool on) { paint_->setChecked(on); }

void GlobPicker::showGlob(int glob)
{
	choose({glob});
	if (glob_ < 0 && glob > 0 && !filter_->text().isEmpty())
	{
		filter_->clear();
		choose({glob});
	}
}

void GlobPicker::setFilter(const QString &text)
{
	filter_->setText(text);
	refill();
}

void GlobPicker::setEgg(int map, int egg)
{
	eggMap_ = map;
	egg_ = egg;
	if (world_ && egg >= 0)
	{
		const MapItem &it = world_->map(map).items[egg];
		const int square = World::squareOf(it.x, it.y);
		const bool other = map != fitMap_ || square != fitSquare_;
		fitMap_ = map;
		fitSquare_ = square;
		if (other && order_->currentData().toInt() == GlobModel::Fits)
			changed();
	}
	updateInfo();
}

void GlobPicker::changed()
{
	if (isVisible())
		later_->start();
}

void GlobPicker::shapesChanged()
{
	model_->forgetPictures();
	changed();
}

void GlobPicker::showEvent(QShowEvent *)
{
	refill();
}

void GlobPicker::updateInfo()
{
	QString text;
	if (world_ && glob_ > 0)
		text = tr("Glob %1: %n item(s), put down by %2 eggs.", nullptr, int(world_->globItems(glob_, MapItem()).size()))
			.arg(glob_).arg(model_->uses(glob_));
	if (chosen_.size() > 1)
		text = tr("%n globs are chosen: painting puts down one of them by chance in each square.", nullptr, int(chosen_.size()));
	if (egg_ >= 0)
		text += (text.isEmpty() ? QString() : QStringLiteral(" ")) + tr("A glob egg is selected on map %1.").arg(eggMap_);
	info_->setText(text);
	place_->setEnabled(world_ && glob_ > 0);
	paint_->setEnabled(world_ && (!chosen_.isEmpty() || paint_->isChecked()));
	edit_->setEnabled(world_ && glob_ > 0);
	use_->setEnabled(world_ && glob_ > 0 && egg_ >= 0);
}
