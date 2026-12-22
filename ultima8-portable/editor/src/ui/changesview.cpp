#include "ui/changesview.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "data/world.h"
#include "ui/names.h"

enum { WhatColumn, KindColumn, HowColumn };

ChangesView::ChangesView(QWidget *parent) : QWidget(parent)
{
	count_ = new QLabel;
	count_->setWordWrap(true);
	search_ = new QLineEdit;
	search_->setPlaceholderText(tr("Find in the list"));
	search_->setClearButtonEnabled(true);
	search_->setMaximumWidth(220);
	again_ = new QPushButton(tr("Compare Again"));
	export_ = new QPushButton(tr("Export the Mod..."));
	export_->setToolTip(tr("Writes these changes to a file, to put on another copy of the game"));
	list_ = new QTreeWidget;
	list_->setColumnCount(3);
	list_->setHeaderLabels({tr("What"), tr("Change"), tr("How")});
	list_->setAlternatingRowColors(true);
	list_->setUniformRowHeights(true);
	list_->header()->setSectionResizeMode(HowColumn, QHeaderView::Stretch);
	list_->setToolTip(tr("Double-click to go there"));
	auto *bar = new QHBoxLayout;
	bar->addWidget(count_, 1);
	bar->addWidget(search_);
	bar->addWidget(again_);
	bar->addWidget(export_);
	auto *v = new QVBoxLayout(this);
	v->addLayout(bar);
	v->addWidget(list_, 1);
	connect(again_, &QPushButton::clicked, this, &ChangesView::run);
	connect(export_, &QPushButton::clicked, this, &ChangesView::exportWanted);
	connect(search_, &QLineEdit::textChanged, this, &ChangesView::filter);
	connect(list_, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *row) {
		if (row->parent())
			emit chosen(found_[row->data(WhatColumn, Qt::UserRole).toInt()]);
	});
	setWorld(nullptr);
}

void ChangesView::setWorld(const World *world)
{
	world_ = world;
	found_.clear();
	list_->clear();
	count_->clear();
	again_->setEnabled(world_);
	export_->setEnabled(world_);
}

void ChangesView::run()
{
	if (!world_)
		return;
	QApplication::setOverrideCursor(Qt::WaitCursor);
	QString error;
	found_.clear();
	const bool ok = Changes::find(*world_, &found_, &error);
	fill();
	if (!ok)
		count_->setText(tr("The original game could not be read to compare with: %1").arg(error));
	QApplication::restoreOverrideCursor();
}

void ChangesView::fill()
{
	list_->clear();
	QHash<QString, QTreeWidgetItem *> groups;
	for (int i = 0; i < found_.size(); i++)
	{
		const Change &c = found_[i];
		QTreeWidgetItem *&group = groups[c.group];
		if (!group)
		{
			group = new QTreeWidgetItem(list_);
			group->setText(WhatColumn, c.map >= 0 && c.placed ? Names::mapLabel(c.map) : c.group);
			group->setFirstColumnSpanned(false);
		}
		auto *row = new QTreeWidgetItem(group);
		row->setText(WhatColumn, c.what);
		row->setText(KindColumn, Changes::kindName(c.kind));
		row->setForeground(KindColumn, c.kind == Change::Added ? QColor(120, 200, 120) : c.kind == Change::Removed ? QColor(240, 110, 100)
			: QColor(235, 190, 90));
		row->setText(HowColumn, c.text);
		row->setToolTip(WhatColumn, c.what);
		row->setToolTip(HowColumn, c.text);
		row->setData(WhatColumn, Qt::UserRole, i);
	}
	for (QTreeWidgetItem *g : groups)
		g->setText(KindColumn, QString::number(g->childCount()));
	if (found_.size() <= 200)
		list_->expandAll();
	list_->setColumnWidth(WhatColumn, 300);
	list_->resizeColumnToContents(KindColumn);
	count_->setText(found_.isEmpty() ? tr("Nothing is changed from the original game.") : tr("%n change(s) from the original game.", nullptr,
		int(found_.size())));
	filter();
}

void ChangesView::filter()
{
	const QString want = search_->text().trimmed();
	for (int g = 0; g < list_->topLevelItemCount(); g++)
	{
		QTreeWidgetItem *group = list_->topLevelItem(g);
		const bool all = want.isEmpty() || group->text(WhatColumn).contains(want, Qt::CaseInsensitive);
		int shown = 0;
		for (int i = 0; i < group->childCount(); i++)
		{
			QTreeWidgetItem *row = group->child(i);
			bool match = all;
			for (int c = 0; c < 3 && !match; c++)
				match = row->text(c).contains(want, Qt::CaseInsensitive);
			row->setHidden(!match);
			shown += match;
		}
		group->setHidden(!shown);
		if (shown && !want.isEmpty())
			group->setExpanded(true);
	}
}
