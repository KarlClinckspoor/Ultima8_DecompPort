#include "ui/searchpanel.h"

#include <QApplication>
#include <QCheckBox>
#include <QElapsedTimer>
#include <QSettings>
#include <QTimer>
#include <QToolButton>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "data/world.h"
#include "ui/names.h"

enum { NameColumn, MapColumn, ShapeColumn, PositionColumn, InsideColumn };
enum { MapRole = Qt::UserRole, ItemRole, SortRole };
static const int MaxResults = 3000;

// Maps sort by number, the rest as text. The name's tooltip is made when it is first asked
// for: a search may list thousands of rows, and each tooltip runs the item's usecode.
class ResultRow : public QTreeWidgetItem
{
public:
	explicit ResultRow(const World *world) : world_(world) {}

	bool operator<(const QTreeWidgetItem &o) const override
	{
		const int c = treeWidget() ? treeWidget()->sortColumn() : NameColumn;
		if (c == MapColumn)
			return data(c, SortRole).toInt() < o.data(c, SortRole).toInt();
		return QTreeWidgetItem::operator<(o);
	}

	QVariant data(int column, int role) const override
	{
		if (role == Qt::ToolTipRole && column == NameColumn && world_)
		{
			const int map = QTreeWidgetItem::data(NameColumn, MapRole).toInt();
			const int item = QTreeWidgetItem::data(NameColumn, ItemRole).toInt();
			if (item >= 0 && size_t(item) < world_->map(map).items.size())
				return Names::itemTooltip(*world_, map, item);
		}
		return QTreeWidgetItem::data(column, role);
	}

private:
	const World *world_;
};

// A search under way: where it has got to and what it has found.
struct SearchPanel::Job
{
	ItemQuery query;
	QVector<int> maps;
	int mapIndex = 0;
	size_t item = 0;
	bool inside = true;
	int kinds = ItemQuery::AllKinds;
	int found = 0;
	QList<QTreeWidgetItem *> rows;
};

bool SearchPanel::matches(const World &world, int map, int item, const QString &query, QString *error)
{
	QString why;
	const ItemQuery q = ItemQuery::parse(query, &why);
	if (error)
		*error = why;
	if (!q.valid() || q.empty())
		return false;
	return q.matches(world, map, world.map(map).items[item]);
}

KindButtons::KindButtons(int kinds, QWidget *parent) : QWidget(parent), kinds_(kinds & ItemQuery::AllKinds)
{
	const struct { ItemQuery::Kind kind; const char *name, *tip; } rows[] = {
		{ItemQuery::Fixed, QT_TR_NOOP("Fixed"), QT_TR_NOOP("Fixed items: land, walls, buildings and eggs (FIXED.DAT)")},
		{ItemQuery::Globs, QT_TR_NOOP("Globs"), QT_TR_NOOP("The floors and scenery glob eggs put down: most of the items on "
			"many maps")},
		{ItemQuery::Movable, QT_TR_NOOP("Movable"), QT_TR_NOOP("Movable items (NONFIXED.DAT, or the saved game's item cache)")},
		{ItemQuery::Npcs, QT_TR_NOOP("NPCs"), QT_TR_NOOP("NPCs and what they carry")},
	};
	auto *row = new QHBoxLayout(this);
	row->setContentsMargins(0, 0, 0, 0);
	row->setSpacing(2);
	row->addWidget(new QLabel(tr("Look in:")));
	for (int k = 0; k < 4; k++)
	{
		auto *b = new QToolButton;
		b->setText(tr(rows[k].name));
		b->setToolTip(tr(rows[k].tip));
		b->setCheckable(true);
		b->setChecked(kinds_ & rows[k].kind);
		b->setAutoRaise(true);
		const int kind = rows[k].kind;
		connect(b, &QToolButton::toggled, this, [this, kind](bool on) {
			kinds_ = on ? (kinds_ | kind) : (kinds_ & ~kind);
			emit kindsChanged(kinds_);
		});
		buttons_[k] = b;
		row->addWidget(b);
	}
	row->addStretch();
}

void KindButtons::setKinds(int kinds)
{
	kinds_ = kinds & ItemQuery::AllKinds;
	const int order[] = {ItemQuery::Fixed, ItemQuery::Globs, ItemQuery::Movable, ItemQuery::Npcs};
	for (int k = 0; k < 4; k++)
	{
		const QSignalBlocker hold(buttons_[k]);
		buttons_[k]->setChecked(kinds_ & order[k]);
	}
}

SearchPanel::SearchPanel(QWidget *parent) : QWidget(parent)
{
	query_ = new QLineEdit;
	query_->setPlaceholderText(tr("Find items in every map: words, shape:82, q:9, key:9, is:door..."));
	query_->setClearButtonEnabled(true);
	query_->setToolTip(tr("<p>Words match what items go by: their names, usecode classes, families and the "
		"names given to shapes. A number alone is a shape. Every term must match.</p>"
		"<p><b>shape:</b>N, <b>frame:</b>N, <b>q:</b>N (quality), <b>npc:</b>N, <b>mapnum:</b>N<br>"
		"<b>id:</b>N: a teleport egg's teleport id, a usecode egg's egg id, a monster egg's monster id<br>"
		"<b>key:</b>N: the keys of quality N and the doors they open<br>"
		"<b>family:</b>word, <b>class:</b>word<br>"
		"<b>is:</b>door, key, locked, egg, npc, invisible, contained, fixed, movable</p>"
		"<p>\"quoted words\" stay together. Numbers may be written 0x...</p>"));
	contents_ = new QCheckBox(tr("Inside containers"));
	contents_->setChecked(true);
	contents_->setToolTip(tr("Also what containers and NPCs hold"));
	go_ = new QPushButton(tr("Find"));
	go_->setToolTip(tr("Find (Enter); while a search runs, stop it"));
	kinds_ = QSettings().value(QStringLiteral("search/kinds"), int(ItemQuery::AllKinds)).toInt() & ItemQuery::AllKinds;
	kindButtons_ = new KindButtons(kinds_);
	connect(kindButtons_, &KindButtons::kindsChanged, this, &SearchPanel::setKinds);
	count_ = new QLabel;
	count_->setWordWrap(true);

	results_ = new QTreeWidget;
	results_->setColumnCount(5);
	results_->setHeaderLabels({tr("Name"), tr("Map"), tr("Shape"), tr("Position"), tr("Inside")});
	results_->setRootIsDecorated(false);
	results_->setAlternatingRowColors(true);
	results_->setSortingEnabled(true);
	results_->setUniformRowHeights(true);
	results_->header()->setSectionResizeMode(NameColumn, QHeaderView::Stretch);
	results_->setToolTip(tr("Double-click a result to show it"));
	connect(results_, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *it) {
		emit goToItem(it->data(NameColumn, MapRole).toInt(), it->data(NameColumn, ItemRole).toInt());
	});

	connect(query_, &QLineEdit::returnPressed, this, &SearchPanel::search);
	connect(go_, &QPushButton::clicked, this, [this] {
		if (searching())
			stop();
		else
			search();
	});

	auto *row = new QHBoxLayout;
	row->addWidget(query_, 1);
	row->addWidget(go_);
	auto *row2 = new QHBoxLayout;
	row2->addWidget(kindButtons_);
	row2->addWidget(contents_);
	row2->addStretch();
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(4, 4, 4, 4);
	v->addLayout(row);
	v->addLayout(row2);
	v->addWidget(count_);
	v->addWidget(results_, 1);
}

SearchPanel::~SearchPanel()
{
	if (!job_)
		return;
	qDeleteAll(job_->rows);
	delete job_;
	QApplication::restoreOverrideCursor();
}

void SearchPanel::setWorld(const World *world)
{
	end(true);
	world_ = world;
	results_->clear();
	count_->clear();
	found_ = 0;
}

void SearchPanel::setKinds(int kinds)
{
	kinds &= ItemQuery::AllKinds;
	if (kinds_ != kinds)
	{
		kinds_ = kinds;
		QSettings().setValue(QStringLiteral("search/kinds"), kinds_);
	}
	if (kindButtons_->kinds() != kinds_)
		kindButtons_->setKinds(kinds_);
	if (!query_->text().trimmed().isEmpty() && world_)
		search();
}

void SearchPanel::focusQuery()
{
	query_->setFocus();
	query_->selectAll();
}

void SearchPanel::run(const QString &query)
{
	query_->setText(query);
	search();
}

void SearchPanel::search()
{
	end(true);
	results_->clear();
	found_ = 0;
	if (!world_)
		return;
	QString error;
	const ItemQuery query = ItemQuery::parse(query_->text(), &error);
	if (!query.valid())
	{
		count_->setText(error);
		return;
	}
	if (query.empty())
	{
		count_->clear();
		return;
	}
	if (!kinds_)
	{
		count_->setText(tr("Turn on at least one kind of item to look in."));
		return;
	}
	job_ = new Job;
	job_->query = query;
	job_->maps = world_->mapNumbers();
	job_->inside = contents_->isChecked();
	job_->kinds = kinds_;
	go_->setText(tr("Stop"));
	QApplication::setOverrideCursor(Qt::BusyCursor);
	step();
}

void SearchPanel::step()
{
	if (!job_)
		return;
	Job &j = *job_;
	QElapsedTimer slice;
	slice.start();
	int checked = 0;
	while (j.mapIndex < j.maps.size())
	{
		const int map = j.maps[j.mapIndex];
		const MapData &m = world_->map(map);
		for (; j.item < m.items.size(); j.item++)
		{
			// The window answers between slices of about 30 ms.
			if ((++checked & 255) == 0 && slice.elapsed() > 30)
			{
				count_->setText(tr("Searching map %1 (%2 of %3): %n found so far...", nullptr, j.found)
					.arg(Names::mapShort(map)).arg(j.mapIndex + 1).arg(j.maps.size()));
				QTimer::singleShot(0, this, &SearchPanel::step);
				return;
			}
			const MapItem &it = m.items[j.item];
			if (it.deleted || (!it.onMap() && !(j.inside && it.contained())) || !(ItemQuery::kindOf(it) & j.kinds))
				continue;
			if (!j.query.matches(*world_, map, it) || ++j.found > MaxResults)
				continue;
			const int i = int(j.item);
			auto *row = new ResultRow(world_);
			row->setText(NameColumn, Names::itemName(*world_, map, it));
			row->setData(NameColumn, MapRole, map);
			row->setData(NameColumn, ItemRole, i);
			row->setText(MapColumn, Names::mapShort(map));
			row->setData(MapColumn, SortRole, map);
			row->setText(ShapeColumn, QStringLiteral("%1:%2").arg(it.shape).arg(it.frame));
			if (it.contained())
			{
				const MapItem &r = m.items[m.root(i)];
				row->setText(PositionColumn, QStringLiteral("%1, %2, %3").arg(r.x).arg(r.y).arg(r.z));
				row->setText(InsideColumn, Names::itemName(*world_, map, m.items[it.parent]));
			}
			else
				row->setText(PositionColumn, QStringLiteral("%1, %2, %3").arg(it.x).arg(it.y).arg(it.z));
			j.rows << row;
		}
		j.mapIndex++;
		j.item = 0;
	}
	end(false);
}

void SearchPanel::stop()
{
	end(true);
}

// Lists what the search found and says how much; stopped says it did not get to the end.
void SearchPanel::end(bool stopped)
{
	if (!job_)
		return;
	Job *j = job_;
	job_ = nullptr;
	found_ = j->found;
	results_->setSortingEnabled(false);
	results_->addTopLevelItems(j->rows);
	results_->setSortingEnabled(true);
	results_->sortByColumn(MapColumn, Qt::AscendingOrder);
	for (int c : {MapColumn, ShapeColumn, PositionColumn})
		results_->resizeColumnToContents(c);
	QApplication::restoreOverrideCursor();
	go_->setText(tr("Find"));
	QString text;
	if (j->found > MaxResults)
		text = tr("%1 found; the first %2 are listed.").arg(j->found).arg(MaxResults);
	else
		text = tr("%n found", nullptr, j->found) + tr(" in %n map(s)", nullptr, int(j->maps.size()));
	if (stopped)
		text = tr("Stopped at map %1 of %2. ").arg(qMin(j->mapIndex + 1, int(j->maps.size()))).arg(j->maps.size()) + text;
	if (j->kinds != ItemQuery::AllKinds)
		text += tr(" (some kinds of item left out)");
	count_->setText(text);
	delete j;
	emit finished();
}
