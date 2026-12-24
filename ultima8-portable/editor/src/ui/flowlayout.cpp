#include "ui/flowlayout.h"

#include <QStyle>
#include <QWidget>

FlowLayout::~FlowLayout()
{
	qDeleteAll(items_);
}

int FlowLayout::gap() const
{
	return spacing() >= 0 ? spacing() : 6;
}

void FlowLayout::setGeometry(const QRect &rect)
{
	QLayout::setGeometry(rect);
	place(rect, true);
}

QSize FlowLayout::sizeHint() const
{
	QSize s;
	int shown = 0;
	for (const QLayoutItem *item : items_)
	{
		if (item->isEmpty())
			continue;
		const QSize h = item->sizeHint();
		s = QSize(s.width() + h.width() + (shown++ ? gap() : 0), std::max(s.height(), h.height()));
	}
	const QMargins m = contentsMargins();
	return s + QSize(m.left() + m.right(), m.top() + m.bottom());
}

QSize FlowLayout::minimumSize() const
{
	QSize s;
	for (const QLayoutItem *item : items_)
		if (!item->isEmpty())
			s = s.expandedTo(item->minimumSize());
	const QMargins m = contentsMargins();
	return s + QSize(m.left() + m.right(), m.top() + m.bottom());
}

int FlowLayout::place(const QRect &rect, bool move) const
{
	const QMargins m = contentsMargins();
	const QRect r = rect.marginsRemoved(m);
	QList<QLayoutItem *> row;
	int x = 0, y = 0, height = 0;
	auto endRow = [&] {
		int at = r.x();
		for (QLayoutItem *item : row)
		{
			const QSize h = item->sizeHint().boundedTo(QSize(std::max(r.width(), item->minimumSize().width()), QWIDGETSIZE_MAX));
			if (move)
			{
				const QRect place(at, r.y() + y + (height - h.height()) / 2, h.width(), h.height());
				item->setGeometry(QStyle::visualRect(parentWidget() ? parentWidget()->layoutDirection() : Qt::LeftToRight, r, place));
			}
			at += h.width() + gap();
		}
		row.clear();
	};
	for (QLayoutItem *item : items_)
	{
		if (item->isEmpty())
			continue;
		const QSize h = item->sizeHint();
		if (!row.isEmpty() && x + h.width() > r.width())
		{
			endRow();
			y += height + gap();
			x = height = 0;
		}
		row << item;
		x += h.width() + gap();
		height = std::max(height, h.height());
	}
	endRow();
	return y + height + m.top() + m.bottom();
}
