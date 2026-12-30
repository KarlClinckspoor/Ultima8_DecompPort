#include "ui/scriptsview.h"

#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QTreeWidget>
#include <QVBoxLayout>

enum { PidRole = Qt::UserRole, ClassRole, OffsetRole, ItemRole };

ScriptsView::ScriptsView(QWidget *parent) : QWidget(parent)
{
	state_ = new QLabel;
	state_->setWordWrap(true);
	list_ = new QTreeWidget;
	list_->setColumnCount(3);
	list_->setHeaderLabels({tr("Class"), tr("Line"), tr("For")});
	list_->setRootIsDecorated(false);
	list_->setUniformRowHeights(true);
	list_->header()->resizeSection(0, 170);
	list_->header()->resizeSection(1, 460);
	list_->setToolTip(tr("The scripts the running game has going, and the line each one waits at. Double-click to show it"));
	connect(list_, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *it) {
		emit showPlace(it->data(0, ClassRole).toInt(), it->data(0, OffsetRole).toInt());
	});
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(0, 0, 0, 0);
	v->addWidget(state_);
	v->addWidget(list_, 1);
	setScripts({}, false);
}

void ScriptsView::setScripts(const QVector<Script> &scripts, bool connected)
{
	state_->setText(!connected ? tr("No game is running. Play > Start (F5) starts one.")
		: scripts.isEmpty() ? tr("The game has no script going now, or the live view is off.") : QString());
	state_->setVisible(!state_->text().isEmpty());
	scripts_ = scripts;
	// A script keeps its row, so that a selection stays while others come and go.
	QHash<int, QTreeWidgetItem *> rows;
	for (int i = 0; i < list_->topLevelItemCount(); i++)
		rows.insert(list_->topLevelItem(i)->data(0, PidRole).toInt(), list_->topLevelItem(i));
	for (const Script &s : scripts)
	{
		QTreeWidgetItem *row = rows.take(s.pid);
		const bool fresh = !row;
		if (fresh)
		{
			row = new QTreeWidgetItem(list_);
			row->setData(0, PidRole, s.pid);
		}
		if (fresh || row->data(0, ClassRole).toInt() != s.classId || row->data(0, OffsetRole).toInt() != s.offset)
		{
			row->setData(0, ClassRole, s.classId);
			row->setData(0, OffsetRole, s.offset);
			const QString name = words_.name ? words_.name(s.classId) : QString();
			row->setText(0, name.isEmpty() ? QString::number(s.classId) : QStringLiteral("%1 (%2)").arg(name).arg(s.classId));
			row->setText(1, words_.line ? words_.line(s.classId, s.offset) : QString());
			row->setToolTip(1, row->text(1));
		}
		if (fresh || row->data(0, ItemRole).toInt() != s.item)
		{
			row->setData(0, ItemRole, s.item);
			row->setText(2, words_.whose ? words_.whose(s.item) : QString());
		}
	}
	qDeleteAll(rows);
}
