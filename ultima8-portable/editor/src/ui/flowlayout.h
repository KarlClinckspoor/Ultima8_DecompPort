// A row of widgets that goes on in another row when it is too narrow for them all, so that a page of many
// buttons does not keep the panels beside it from being widened.
#pragma once

#include <QLayout>
#include <QList>

class FlowLayout : public QLayout
{
public:
	explicit FlowLayout(QWidget *parent = nullptr) : QLayout(parent) {}
	~FlowLayout() override;
	void addItem(QLayoutItem *item) override { items_ << item; }
	int count() const override { return int(items_.size()); }
	QLayoutItem *itemAt(int i) const override { return items_.value(i); }
	QLayoutItem *takeAt(int i) override { return i >= 0 && i < items_.size() ? items_.takeAt(i) : nullptr; }
	Qt::Orientations expandingDirections() const override { return {}; }
	bool hasHeightForWidth() const override { return true; }
	int heightForWidth(int width) const override { return place(QRect(0, 0, width, 0), false); }
	void setGeometry(const QRect &rect) override;
	// All in one row.
	QSize sizeHint() const override;
	// As wide as the widest widget.
	QSize minimumSize() const override;

private:
	// Puts the widgets in rect's rows, or (move false) only measures; the height they take.
	int place(const QRect &rect, bool move) const;
	int gap() const;

	QList<QLayoutItem *> items_;
};
