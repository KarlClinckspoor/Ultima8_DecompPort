#include "ui/workspaces.h"

#include <QHBoxLayout>
#include <QStackedWidget>
#include <QTabBar>
#include <QVBoxLayout>
#include <QVariant>

Workspaces::Workspaces(QWidget *parent) : QWidget(parent)
{
	bar_ = new QTabBar;
	views_ = new QTabBar;
	for (QTabBar *b : {bar_, views_})
	{
		b->setDocumentMode(true);
		b->setDrawBase(false);
		b->setExpanding(false);
	}
	QFont strong = bar_->font();
	strong.setBold(true);
	bar_->setFont(strong);
	stack_ = new QStackedWidget;
	auto *top = new QHBoxLayout;
	top->setContentsMargins(0, 0, 0, 0);
	top->addWidget(bar_);
	top->addSpacing(16);
	top->addWidget(views_);
	top->addStretch(1);
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(0, 0, 0, 0);
	v->setSpacing(0);
	v->addLayout(top);
	v->addWidget(stack_, 1);
	connect(bar_, &QTabBar::currentChanged, this, [this](int space) {
		if (!filling_ && space >= 0)
			setCurrentIndex(last_[space]);
	});
	connect(views_, &QTabBar::currentChanged, this, [this](int tab) {
		if (!filling_ && tab >= 0)
			setCurrentIndex(views_->tabData(tab).toInt());
	});
	connect(stack_, &QStackedWidget::currentChanged, this, [this](int i) {
		if (i < 0 || filling_)
			return;
		last_[spaceOf_[i]] = i;
		showBars();
		emit currentChanged(i);
	});
}

void Workspaces::add(const QString &workspace, const QString &name, QWidget *view)
{
	filling_ = true;
	const int i = int(names_.size());
	if (bar_->count() == 0 || bar_->tabText(bar_->count() - 1) != workspace)
	{
		bar_->addTab(workspace);
		last_ << i;
	}
	names_ << name;
	spaceOf_ << bar_->count() - 1;
	stack_->addWidget(view);
	filling_ = false;
	showBars();
}

int Workspaces::count() const { return stack_->count(); }
QWidget *Workspaces::widget(int i) const { return stack_->widget(i); }
QString Workspaces::workspace(int i) const { return i >= 0 && i < spaceOf_.size() ? bar_->tabText(spaceOf_[i]) : QString(); }
int Workspaces::currentIndex() const { return stack_->currentIndex(); }
void Workspaces::setCurrentIndex(int i) { stack_->setCurrentIndex(i); }

void Workspaces::setCurrentWidget(QWidget *w)
{
	for (int i = 0; i < stack_->count(); i++)
		if (stack_->widget(i) == w || stack_->widget(i)->isAncestorOf(w))
			return stack_->setCurrentIndex(i);
}

// The view bar has the open workspace's views; with only one there is nothing to choose.
void Workspaces::showBars()
{
	const int now = stack_->currentIndex();
	if (now < 0)
		return;
	filling_ = true;
	bar_->setCurrentIndex(spaceOf_[now]);
	while (views_->count())
		views_->removeTab(0);
	for (int i = 0; i < names_.size(); i++)
		if (spaceOf_[i] == spaceOf_[now])
		{
			const int tab = views_->addTab(names_[i]);
			views_->setTabData(tab, i);
			if (i == now)
				views_->setCurrentIndex(tab);
		}
	views_->setVisible(views_->count() > 1);
	filling_ = false;
}
