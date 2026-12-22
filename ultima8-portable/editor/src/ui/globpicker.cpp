#include "ui/globpicker.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QPainter>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

#include "data/world.h"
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

void GlobModel::fill(const QString &text, Order order)
{
	beginResetModel();
	globs_.clear();
	uses_.clear();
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
		if (order != ByNumber)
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
	list_ = new QListView;
	list_->setModel(model_);
	list_->setViewMode(QListView::IconMode);
	list_->setIconSize(QSize(GlobIcon, GlobIcon));
	list_->setGridSize(QSize(GlobIcon + 14, GlobIcon + 42));
	list_->setResizeMode(QListView::Adjust);
	list_->setMovement(QListView::Static);
	list_->setUniformItemSizes(true);
	list_->setSelectionMode(QAbstractItemView::SingleSelection);
	count_ = new QLabel;
	info_ = new QLabel;
	info_->setWordWrap(true);
	place_ = new QPushButton(tr("Place on the Map"));
	place_->setToolTip(tr("Then click on the map to put a glob egg with this glob there; right-click or Esc to stop. "
		"Double-click a glob does the same."));
	use_ = new QPushButton(tr("Give to the Selected Egg"));
	use_->setToolTip(tr("The glob egg selected on the map puts this glob down instead of its own"));
	edit_ = new QPushButton(tr("Edit..."));
	edit_->setToolTip(tr("Change what this glob puts down, in the Glob Editor"));
	auto *fresh = new QPushButton(tr("New..."));
	fresh->setToolTip(tr("An empty glob, in the Glob Editor"));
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
	top->addWidget(count_);
	auto *bottom = new QHBoxLayout;
	bottom->addWidget(info_, 1);
	bottom->addWidget(fresh);
	bottom->addWidget(edit_);
	bottom->addWidget(use_);
	bottom->addWidget(place_);
	auto *v = new QVBoxLayout(this);
	v->addLayout(top);
	v->addWidget(list_, 1);
	v->addLayout(bottom);
	updateInfo();
}

void GlobPicker::setWorld(const World *world)
{
	later_->stop();
	world_ = world;
	glob_ = egg_ = eggMap_ = -1;
	model_->setWorld(world);
	if (world_ && isVisible())
		refill();
	updateInfo();
}

void GlobPicker::refill()
{
	later_->stop();
	const int keep = glob_;
	model_->fill(filter_->text(), GlobModel::Order(order_->currentData().toInt()));
	count_->setText(tr("%n glob(s)", nullptr, model_->rowCount()));
	const int row = model_->rowOf(keep);
	glob_ = row >= 0 ? keep : -1;
	if (row >= 0)
	{
		list_->setCurrentIndex(model_->index(row));
		list_->scrollTo(model_->index(row), QAbstractItemView::PositionAtCenter);
	}
	updateInfo();
}

void GlobPicker::showGlob(int glob)
{
	glob_ = glob;
	refill();
	if (glob_ < 0 && glob > 0 && !filter_->text().isEmpty())
	{
		filter_->clear();
		glob_ = glob;
		refill();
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
	if (egg_ >= 0)
		text += (text.isEmpty() ? QString() : QStringLiteral(" ")) + tr("A glob egg is selected on map %1.").arg(eggMap_);
	info_->setText(text);
	place_->setEnabled(world_ && glob_ > 0);
	edit_->setEnabled(world_ && glob_ > 0);
	use_->setEnabled(world_ && glob_ > 0 && egg_ >= 0);
}
