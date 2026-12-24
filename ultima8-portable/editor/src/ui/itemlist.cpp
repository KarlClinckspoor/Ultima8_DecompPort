#include "ui/itemlist.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QSettings>
#include <QTimer>
#include <QTreeView>
#include <QVBoxLayout>

#include <algorithm>

#include "data/world.h"
#include "ui/flowlayout.h"
#include "ui/itemquery.h"
#include "ui/names.h"
#include "ui/searchpanel.h"

void ItemListModel::setItems(const World *world, int map, QVector<int> items)
{
	beginResetModel();
	world_ = world;
	map_ = map;
	items_ = std::move(items);
	endResetModel();
	sort(sortColumn_, sortOrder_);
}

void ItemListModel::reindex()
{
	rows_.clear();
	rows_.reserve(items_.size());
	for (int r = 0; r < items_.size(); r++)
		rows_.insert(items_[r], r);
}

int ItemListModel::rowCount(const QModelIndex &parent) const
{
	return parent.isValid() ? 0 : int(items_.size());
}

int ItemListModel::columnCount(const QModelIndex &parent) const
{
	return parent.isValid() ? 0 : ColumnCount;
}

QVariant ItemListModel::headerData(int section, Qt::Orientation orientation, int role) const
{
	if (orientation != Qt::Horizontal || role != Qt::DisplayRole)
		return {};
	switch (section)
	{
	case NameColumn: return tr("Name");
	case ShapeColumn: return tr("Shape");
	case PositionColumn: return tr("Position");
	case InsideColumn: return tr("Inside");
	}
	return {};
}

QVariant ItemListModel::data(const QModelIndex &index, int role) const
{
	if (!world_ || !index.isValid() || index.row() >= items_.size())
		return {};
	const MapData &m = world_->map(map_);
	const int i = items_[index.row()];
	if (i < 0 || size_t(i) >= m.items.size())
		return {};
	const MapItem &it = m.items[i];
	if (role == Qt::ToolTipRole && index.column() == NameColumn)
		return Names::itemTooltip(*world_, map_, i);
	if (role != Qt::DisplayRole)
		return {};
	switch (index.column())
	{
	case NameColumn: return Names::itemName(*world_, map_, it);
	case ShapeColumn: return QStringLiteral("%1:%2").arg(it.shape).arg(it.frame);
	case PositionColumn:
	{
		const MapItem &r = it.contained() ? m.items[m.root(i)] : it;
		return QStringLiteral("%1, %2, %3").arg(r.x).arg(r.y).arg(r.z);
	}
	case InsideColumn:
		return it.contained() && it.parent >= 0 ? Names::itemName(*world_, map_, m.items[it.parent]) : QString();
	}
	return {};
}

// Sorting by name asks every item for its name, which runs usecode the first time; the other
// columns sort by numbers.
void ItemListModel::sort(int column, Qt::SortOrder order)
{
	sortColumn_ = column;
	sortOrder_ = order;
	if (!world_)
		return;
	emit layoutAboutToBeChanged();
	const MapData &m = world_->map(map_);
	auto where = [&](int i) -> const MapItem & { return m.items[m.items[i].contained() ? m.root(i) : i]; };
	if (column == NameColumn || column == InsideColumn)
	{
		QHash<int, QString> text;
		for (int i : items_)
		{
			const MapItem &it = m.items[i];
			text.insert(i, column == NameColumn ? Names::itemName(*world_, map_, it)
				: (it.contained() && it.parent >= 0 ? Names::itemName(*world_, map_, m.items[it.parent]) : QString()));
		}
		std::stable_sort(items_.begin(), items_.end(), [&](int a, int b) {
			return text.value(a).compare(text.value(b), Qt::CaseInsensitive) < 0;
		});
	}
	else if (column == ShapeColumn)
		std::stable_sort(items_.begin(), items_.end(), [&](int a, int b) {
			const MapItem &x = m.items[a], &y = m.items[b];
			return x.shape != y.shape ? x.shape < y.shape : x.frame < y.frame;
		});
	else
		std::stable_sort(items_.begin(), items_.end(), [&](int a, int b) {
			const MapItem &x = where(a), &y = where(b);
			return std::tie(x.x, x.y, x.z) < std::tie(y.x, y.y, y.z);
		});
	if (order == Qt::DescendingOrder)
		std::reverse(items_.begin(), items_.end());
	reindex();
	emit layoutChanged();
}

ItemList::ItemList(QWidget *parent) : QWidget(parent)
{
	filter_ = new QLineEdit;
	filter_->setPlaceholderText(tr("Filter this map's items: words, shape:82, q:9, is:door..."));
	filter_->setClearButtonEnabled(true);
	filter_->setToolTip(tr("<p>The items of the open map that match, as you type. The terms are the search's: "
		"words match names, classes, families and shape names; a number alone is a shape; <b>shape:</b>, "
		"<b>frame:</b>, <b>q:</b>, <b>npc:</b>, <b>mapnum:</b>, <b>id:</b>, <b>key:</b>, <b>family:</b>, "
		"<b>class:</b>, <b>is:</b>door, key, locked, egg, npc, invisible, contained, fixed, movable.</p>"
		"<p>Edit > Search the Game looks in every map.</p>"));
	kinds_ = new KindButtons(QSettings().value(QStringLiteral("itemList/kinds"), int(ItemQuery::AllKinds)).toInt());
	contents_ = new QCheckBox(tr("Inside containers"));
	contents_->setChecked(QSettings().value(QStringLiteral("itemList/contents"), false).toBool());
	contents_->setToolTip(tr("Also list what containers and NPCs hold"));
	count_ = new QLabel;
	count_->setWordWrap(true);

	model_ = new ItemListModel;
	model_->setParent(this);
	view_ = new QTreeView;
	view_->setModel(model_);
	view_->setRootIsDecorated(false);
	view_->setAlternatingRowColors(true);
	view_->setUniformRowHeights(true);
	view_->setSortingEnabled(true);
	view_->sortByColumn(ItemListModel::ShapeColumn, Qt::AscendingOrder);
	view_->setSelectionMode(QAbstractItemView::SingleSelection);
	view_->setSelectionBehavior(QAbstractItemView::SelectRows);
	view_->header()->setSectionResizeMode(ItemListModel::NameColumn, QHeaderView::Stretch);
	view_->setToolTip(tr("Click an item to select it on the map"));
	connect(view_->selectionModel(), &QItemSelectionModel::currentRowChanged, this, [this](const QModelIndex &now) {
		if (!showing_ && now.isValid())
			emit itemChosen(model_->itemAt(now.row()));
	});

	refill_ = new QTimer(this);
	refill_->setSingleShot(true);
	refill_->setInterval(200);
	connect(refill_, &QTimer::timeout, this, &ItemList::refill);
	connect(filter_, &QLineEdit::textChanged, refill_, qOverload<>(&QTimer::start));
	connect(filter_, &QLineEdit::returnPressed, this, &ItemList::refill);
	connect(kinds_, &KindButtons::kindsChanged, this, [this](int kinds) {
		QSettings().setValue(QStringLiteral("itemList/kinds"), kinds);
		refill();
	});
	connect(contents_, &QCheckBox::toggled, this, [this](bool on) {
		QSettings().setValue(QStringLiteral("itemList/contents"), on);
		refill();
	});

	auto *row = new FlowLayout;
	row->addWidget(kinds_);
	row->addWidget(contents_);
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(4, 4, 4, 4);
	v->addWidget(filter_);
	v->addLayout(row);
	v->addWidget(count_);
	v->addWidget(view_, 1);
}

void ItemList::setWorld(const World *world)
{
	world_ = world;
	map_ = -1;
	model_->setItems(nullptr, -1, {});
	count_->clear();
}

void ItemList::setMap(int map)
{
	if (map == map_)
		return;
	map_ = map;
	refill();
}

void ItemList::itemsChanged()
{
	refill_->start();
}

void ItemList::focusFilter()
{
	filter_->setFocus();
	filter_->selectAll();
}

int ItemList::rows() const
{
	return model_->rowCount();
}

int ItemList::itemAt(int row) const
{
	return model_->itemAt(row);
}

void ItemList::setFilter(const QString &text)
{
	filter_->setText(text);
	refill();
}

void ItemList::setKinds(int kinds)
{
	kinds_->setKinds(kinds);
	QSettings().setValue(QStringLiteral("itemList/kinds"), kinds_->kinds());
	refill();
}

void ItemList::refill()
{
	refill_->stop();
	if (!world_ || map_ < 0)
	{
		model_->setItems(nullptr, -1, {});
		count_->clear();
		return;
	}
	QString error;
	const ItemQuery query = ItemQuery::parse(filter_->text(), &error);
	if (!query.valid())
	{
		count_->setText(error);
		return;
	}
	const int kinds = kinds_->kinds();
	const bool inside = contents_->isChecked();
	const MapData &m = world_->map(map_);
	QVector<int> items;
	int all = 0;
	for (size_t i = 0; i < m.items.size(); i++)
	{
		const MapItem &it = m.items[i];
		if (it.deleted || (!it.onMap() && !(inside && it.contained())))
			continue;
		all++;
		if ((ItemQuery::kindOf(it) & kinds) && query.matches(*world_, map_, it))
			items << int(i);
	}
	const int current = model_->itemAt(view_->currentIndex().row());
	showing_ = true;
	model_->setItems(world_, map_, std::move(items));
	if (current >= 0 && model_->rowOf(current) >= 0)
		view_->setCurrentIndex(model_->index(model_->rowOf(current), 0));
	showing_ = false;
	count_->setText(tr("%1 of %2 items").arg(model_->rowCount()).arg(all));
}

void ItemList::showSelected(int item)
{
	const int row = model_->rowOf(item);
	showing_ = true;
	if (row >= 0)
	{
		const QModelIndex index = model_->index(row, 0);
		view_->setCurrentIndex(index);
		view_->scrollTo(index);
	}
	else
		view_->clearSelection();
	showing_ = false;
}
