#include "ui/scriptsview.h"

#include <QAction>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QSplitter>
#include <QToolButton>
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
	pause_ = new QAction(tr("&Pause in a Script"), this);
	pause_->setShortcut(QKeySequence(Qt::Key_F8));
	connect(pause_, &QAction::triggered, this, [this] {
		if (stopped_.frames.isEmpty())
			emit pauseAsked();
		else
			emit continueAsked();
	});
	calls_ = new QTreeWidget;
	calls_->setColumnCount(2);
	calls_->setHeaderLabels({tr("Called"), tr("Line")});
	calls_->setRootIsDecorated(false);
	calls_->header()->resizeSection(0, 150);
	calls_->setToolTip(tr("Where the stopped script is, and what called that. Click one to see its variables"));
	connect(calls_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *it) {
		if (!it)
			return;
		showVariables();
		emit frameChosen();
	});
	variables_ = new QTreeWidget;
	variables_->setColumnCount(3);
	variables_->setHeaderLabels({tr("Variable"), tr("Value"), tr("Type")});
	variables_->setRootIsDecorated(false);
	variables_->header()->resizeSection(0, 120);
	variables_->header()->resizeSection(1, 300);
	auto *bar = new QHBoxLayout;
	buttons_ = bar;
	auto *button = new QToolButton;
	button->setDefaultAction(pause_);
	button->setToolButtonStyle(Qt::ToolButtonTextOnly);
	bar->addWidget(button);
	bar->addWidget(state_, 1);
	auto *split = new QSplitter;
	split->addWidget(list_);
	split->addWidget(calls_);
	split->addWidget(variables_);
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(0, 0, 0, 0);
	v->addLayout(bar);
	v->addWidget(split, 1);
	setScripts({}, false);
	setStopped(nullptr);
}

void ScriptsView::setScripts(const QVector<Script> &scripts, bool connected)
{
	const bool had = scripts_.isEmpty();
	scripts_ = scripts;
	if (connected != connected_ || had != scripts.isEmpty())
	{
		connected_ = connected;
		showState();
	}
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
		// One that waits is just past the line it waits at; the one stopped has its line still to run.
		const int offset = s.offset + (s.pid == stopped_.pid);
		if (fresh || row->data(0, ClassRole).toInt() != s.classId || row->data(0, OffsetRole).toInt() != offset)
		{
			row->setData(0, ClassRole, s.classId);
			row->setData(0, OffsetRole, offset);
			row->setText(0, title(s.classId));
			row->setText(1, words_.line ? words_.line(s.classId, offset) : QString());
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

QString ScriptsView::title(int classId) const
{
	const QString name = words_.name ? words_.name(classId) : QString();
	return name.isEmpty() ? QString::number(classId) : QStringLiteral("%1 (%2)").arg(name).arg(classId);
}

void ScriptsView::say(const QString &text)
{
	state_->setText(text);
}

QString ScriptsView::said() const
{
	return state_->text();
}

void ScriptsView::showState()
{
	const bool stopped = !stopped_.frames.isEmpty();
	pause_->setText(stopped ? tr("&Continue") : tr("&Pause in a Script"));
	pause_->setToolTip(stopped ? tr("Let the game go on (F8)") : tr("Stop the game at the next line of usecode it runs (F8)"));
	pause_->setEnabled(connected_);
	if (stopped)
		say((stopped_.why == QLatin1String("break") ? tr("The game is stopped at a breakpoint, in %1, for %2.")
			: tr("The game is stopped in %1, for %2.")).arg(title(stopped_.frames[0].classId), words_.whose ? words_.whose(stopped_.item) : QString::number(stopped_.item)));
	else
		say(!connected_ ? tr("No game is running. Play > Start (F5) starts one.")
			: scripts_.isEmpty() ? tr("The game has no script going now, or the live view is off.") : QString());
}

void ScriptsView::setStopped(const StoppedScript *stopped)
{
	stopped_ = stopped ? *stopped : StoppedScript();
	calls_->setVisible(stopped);
	variables_->setVisible(stopped);
	{
		const QSignalBlocker hold(calls_);
		calls_->clear();
		for (int k = 0; k < stopped_.frames.size(); k++)
		{
			const StoppedScript::Frame &f = stopped_.frames[k];
			// One that called another is just past the call.
			auto *row = new QTreeWidgetItem({title(f.classId), words_.line ? words_.line(f.classId, k ? f.offset : f.offset + 1) : QString()});
			row->setToolTip(1, row->text(1));
			calls_->addTopLevelItem(row);
		}
		calls_->setCurrentItem(calls_->topLevelItem(0));
	}
	showVariables();
	setScripts(QVector<Script>(scripts_), connected_);
	showState();
}

int ScriptsView::frame() const
{
	return calls_->currentItem() ? calls_->indexOfTopLevelItem(calls_->currentItem()) : -1;
}

void ScriptsView::showVariables()
{
	variables_->clear();
	if (frame() < 0 || !words_.values)
		return;
	for (const StoppedScript::Value &v : words_.values(stopped_, frame()))
	{
		auto *row = new QTreeWidgetItem({v.name, v.pointsAt > 0 && words_.whose ? tr("points at %1").arg(words_.whose(v.pointsAt)) : v.text, v.type});
		row->setToolTip(1, row->text(1));
		variables_->addTopLevelItem(row);
	}
}
