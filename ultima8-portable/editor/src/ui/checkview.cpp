#include "ui/checkview.h"

#include <QApplication>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "data/world.h"
#include "ui/names.h"

enum { KindColumn, WhereColumn, WhatColumn };

CheckView::CheckView(QWidget *parent) : QWidget(parent)
{
	count_ = new QLabel;
	count_->setWordWrap(true);
	all_ = new QCheckBox(tr("Also what the original game has"));
	all_->setToolTip(tr("The game as it was sold has eggs that lead nowhere and the like. They are left out unless this is on"));
	again_ = new QPushButton(tr("Check Again"));
	list_ = new QTreeWidget;
	list_->setColumnCount(3);
	list_->setHeaderLabels({tr("Kind"), tr("Where"), tr("What")});
	list_->setRootIsDecorated(false);
	list_->setAlternatingRowColors(true);
	list_->setUniformRowHeights(true);
	list_->header()->setSectionResizeMode(WhatColumn, QHeaderView::Stretch);
	list_->setToolTip(tr("Double-click to go there"));
	auto *bar = new QHBoxLayout;
	bar->addWidget(count_, 1);
	bar->addWidget(all_);
	bar->addWidget(again_);
	auto *v = new QVBoxLayout(this);
	v->addLayout(bar);
	v->addWidget(list_, 1);
	connect(again_, &QPushButton::clicked, this, &CheckView::run);
	connect(all_, &QCheckBox::toggled, this, &CheckView::fill);
	connect(list_, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *row) {
		emit chosen(found_[row->data(KindColumn, Qt::UserRole).toInt()]);
	});
	setWorld(nullptr);
}

void CheckView::setWorld(const World *world)
{
	world_ = world;
	known_ = false;
	original_.clear();
	found_.clear();
	list_->clear();
	count_->clear();
	again_->setEnabled(world_);
}

void CheckView::run()
{
	if (!world_)
		return;
	QApplication::setOverrideCursor(Qt::WaitCursor);
	if (!known_)
	{
		trouble_.clear();
		known_ = Check::original(world_->dataDir(), world_->saveSource(), &original_, &trouble_);
	}
	found_ = Check::find(*world_);
	fill();
	QApplication::restoreOverrideCursor();
}

QVector<Problem> CheckView::listed() const
{
	QVector<Problem> out;
	for (const Problem &p : found_)
		if (all_->isChecked() || !original_.contains(p.key))
			out << p;
	return out;
}

void CheckView::fill()
{
	list_->clear();
	int counts[3] = {}, old = 0;
	for (int i = 0; i < found_.size(); i++)
	{
		const Problem &p = found_[i];
		const bool had = original_.contains(p.key);
		old += had;
		if (had && !all_->isChecked())
			continue;
		counts[p.severity]++;
		auto *row = new QTreeWidgetItem(list_);
		row->setText(KindColumn, Check::severityName(p.severity));
		row->setForeground(KindColumn, p.severity == Problem::Error ? QColor(240, 110, 100)
			: p.severity == Problem::Warning ? QColor(235, 190, 90) : QColor(150, 170, 200));
		QString where = p.map >= 0 ? Names::mapShort(p.map) : QString();
		if (p.item >= 0)
			where += QStringLiteral(": ") + world_->describe(world_->map(p.map).items[p.item]);
		row->setText(WhereColumn, where);
		row->setText(WhatColumn, p.text);
		row->setToolTip(WhatColumn, p.text);
		row->setToolTip(WhereColumn, where);
		row->setData(KindColumn, Qt::UserRole, i);
		if (had)
			row->setForeground(WhatColumn, QColor(150, 150, 150));
	}
	list_->resizeColumnToContents(KindColumn);
	list_->setColumnWidth(WhereColumn, 260);
	const int shown = counts[0] + counts[1] + counts[2];
	QString said = shown ? tr("%1 errors, %2 warnings, %3 notes.").arg(counts[0]).arg(counts[1]).arg(counts[2])
		: tr("Nothing wrong was found.");
	if (!trouble_.isEmpty())
		said += tr(" The original game could not be read to compare with: %1").arg(trouble_);
	else if (old && !all_->isChecked())
		said += tr(" %1 more are in the original game too.").arg(old);
	count_->setText(said);
}
