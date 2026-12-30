#include "ui/scriptsview.h"

#include <QAction>
#include <QHash>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QShortcut>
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
	list_->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(list_, &QWidget::customContextMenuRequested, this, [this](const QPoint &at) {
		const QTreeWidgetItem *it = list_->itemAt(at);
		const int item = it ? it->data(0, ItemRole).toInt() : 0;
		if (item <= 0)
			return;
		QMenu menu;
		menu.addAction(tr("&Stop in Every Script for %1").arg(it->text(2)), this, [this, item] { emit itemAsked(item); });
		menu.exec(list_->viewport()->mapToGlobal(at));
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
	variables_->setEditTriggers(QAbstractItemView::NoEditTriggers);
	variables_->setToolTip(tr("What the call's variables hold, then the item the script is for, and the flags the routine uses.\n"
		"Double-click a value to change it. Right-click one to stop when it changes"));
	auto edit = [this](QTreeWidgetItem *it) {
		if (it && it->flags() & Qt::ItemIsEditable)
			variables_->editItem(it, 1);
	};
	connect(variables_, &QTreeWidget::itemDoubleClicked, this, edit);
	auto *f2 = new QShortcut(QKeySequence(Qt::Key_F2), variables_);
	f2->setContext(Qt::WidgetShortcut);
	connect(f2, &QShortcut::activated, this, [this, edit] { edit(variables_->currentItem()); });
	connect(variables_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *it, int column) {
		const StoppedScript::Value v = values_.value(variables_->indexOfTopLevelItem(it));
		if (!filling_ && column == 1 && it->text(1) != v.text)
			emit changeAsked(v, it->text(1));
	});
	variables_->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(variables_, &QWidget::customContextMenuRequested, this, [this, edit](const QPoint &at) {
		QTreeWidgetItem *it = variables_->itemAt(at);
		if (!it)
			return;
		const StoppedScript::Value v = values_.value(variables_->indexOfTopLevelItem(it));
		if (v.place.kind == DebugPlace::None)
			return;
		QMenu menu;
		menu.addAction(tr("&Stop When %1 Changes").arg(v.name), this, [this, v] { emit watchAsked(v); });
		if (it->flags() & Qt::ItemIsEditable)
			menu.addAction(tr("&Change the Value"), this, [edit, it] { edit(it); });
		menu.exec(variables_->viewport()->mapToGlobal(at));
	});
	auto *bar = new QHBoxLayout;
	const struct { QString text, tip; QKeySequence key; } steps[] = {
		{tr("Step &Into"), tr("Run this line, and stop at the first line of what it calls or starts (F11)"), QKeySequence(Qt::Key_F11)},
		{tr("Step &Over"), tr("Run this line with all it calls, and stop at the next (F10)"), QKeySequence(Qt::Key_F10)},
		{tr("Step O&ut"), tr("Run to the end of this routine, and stop in what called it (Shift+F11)"), QKeySequence(Qt::SHIFT | Qt::Key_F11)},
	};
	QList<QAction *> actions{pause_};
	for (int k : {Into, Over, Out})
	{
		steps_[k] = new QAction(steps[k].text, this);
		steps_[k]->setToolTip(steps[k].tip);
		steps_[k]->setShortcut(steps[k].key);
		connect(steps_[k], &QAction::triggered, this, [this, k] { emit stepAsked(k); });
		actions << steps_[k];
	}
	for (QAction *a : std::as_const(actions))
	{
		auto *button = new QToolButton;
		button->setDefaultAction(a);
		button->setToolButtonStyle(Qt::ToolButtonTextOnly);
		bar->addWidget(button);
	}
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
	for (QAction *a : steps_)
		a->setEnabled(stopped);
	if (stopped && stopped_.why == QLatin1String("watch"))
		say(tr("The game is stopped: %1 was %2 and is %3. It was changed by %4.").arg(words_.point ? words_.point(stopped_.point) : QString(), stopped_.old, stopped_.now,
			stopped_.byEngine ? tr("the game itself, between two lines of usecode")
				: title(stopped_.by.classId) + QStringLiteral(", ") + (words_.line ? words_.line(stopped_.by.classId, stopped_.by.offset + 1) : QString())));
	else if (stopped)
		say((stopped_.why == QLatin1String("break") ? tr("The game is stopped at a breakpoint, in %1, for %2.")
			: tr("The game is stopped in %1, for %2.")).arg(title(stopped_.frames[0].classId), words_.whose ? words_.whose(stopped_.item) : QString::number(stopped_.item)));
	else if (connected_ && stepping_)
		say(tr("The script waits for something, and the game stops when it goes on. If it has ended, the game plays on."));
	else
		say(!connected_ ? tr("No game is running. Play > Start (F5) starts one.")
			: scripts_.isEmpty() ? tr("The game has no script going now, or the live view is off.") : QString());
}

void ScriptsView::setStopped(const StoppedScript *stopped)
{
	const int looked = frame();
	const QVector<StoppedScript::Frame> before = stopped_.frames;
	stopped_ = stopped ? *stopped : StoppedScript();
	// After a change of a value the same call stays looked at.
	bool same = before.size() == stopped_.frames.size();
	for (int k = 0; same && k < before.size(); k++)
		same = before[k].classId == stopped_.frames[k].classId && before[k].offset == stopped_.frames[k].offset && before[k].bp == stopped_.frames[k].bp;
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
		calls_->setCurrentItem(calls_->topLevelItem(same ? qMax(0, looked) : 0));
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
	filling_ = true;
	variables_->clear();
	values_ = frame() < 0 || !words_.values ? QVector<StoppedScript::Value>() : words_.values(stopped_, frame());
	for (const StoppedScript::Value &v : std::as_const(values_))
	{
		auto *row = new QTreeWidgetItem({v.name, v.pointsAt > 0 && words_.whose ? tr("points at %1").arg(words_.whose(v.pointsAt)) : v.text, v.type});
		row->setToolTip(1, row->text(1));
		// The port changes no place, shape, status and what an item of the game's own lists is.
		static const QStringList fixed{QStringLiteral("item.x"), QStringLiteral("item.y"), QStringLiteral("item.z"), QStringLiteral("item.shape"), QStringLiteral("item.status")};
		if (v.place.kind != DebugPlace::None && !fixed.contains(v.name))
			row->setFlags(row->flags() | Qt::ItemIsEditable);
		variables_->addTopLevelItem(row);
	}
	filling_ = false;
}
