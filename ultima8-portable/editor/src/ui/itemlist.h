// The items of the open map, as a list: filtered as it is typed into (the terms of ItemQuery)
// and by kind (Fixed, Globs, Movable, NPCs). Clicking a row selects the item on the map; the
// map's selection is shown in the list. Searching every map is Edit > Search the Game.
#pragma once

#include <QAbstractTableModel>
#include <QWidget>

class KindButtons;
class QCheckBox;
class QLabel;
class QLineEdit;
class QTimer;
class QTreeView;
class World;

class ItemListModel : public QAbstractTableModel
{
	Q_OBJECT

public:
	enum Column { NameColumn, ShapeColumn, PositionColumn, InsideColumn, ColumnCount };

	void setItems(const World *world, int map, QVector<int> items);
	int itemAt(int row) const { return row >= 0 && row < items_.size() ? items_[row] : -1; }
	int rowOf(int item) const { return rows_.value(item, -1); }

	int rowCount(const QModelIndex &parent = QModelIndex()) const override;
	int columnCount(const QModelIndex &parent = QModelIndex()) const override;
	QVariant data(const QModelIndex &index, int role) const override;
	QVariant headerData(int section, Qt::Orientation orientation, int role) const override;
	void sort(int column, Qt::SortOrder order) override;

private:
	void reindex();

	const World *world_ = nullptr;
	int map_ = -1;
	QVector<int> items_;
	QHash<int, int> rows_;
	int sortColumn_ = ShapeColumn;
	Qt::SortOrder sortOrder_ = Qt::AscendingOrder;
};

class ItemList : public QWidget
{
	Q_OBJECT

public:
	explicit ItemList(QWidget *parent = nullptr);
	void setWorld(const World *world);
	void setMap(int map);
	// The map's items changed: list them again (soon, once edits settle).
	void itemsChanged();
	// Shows the map's selected item as the current row.
	void showSelected(int item);
	void focusFilter();
	int rows() const;
	int itemAt(int row) const;
	void setFilter(const QString &text);
	void setKinds(int kinds);

signals:
	void itemChosen(int item);

private:
	void refill();

	const World *world_ = nullptr;
	int map_ = -1;
	bool showing_ = false;
	QLineEdit *filter_;
	KindButtons *kinds_;
	QCheckBox *contents_;
	QLabel *count_;
	QTreeView *view_;
	ItemListModel *model_;
	QTimer *refill_;
};
