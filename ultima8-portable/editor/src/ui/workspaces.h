// The middle of the window: a few workspaces (World, Story, Art...), each with one or more views. The views
// are numbered through, so the rest of the editor asks for a view and need not know which workspace has it.
#pragma once

#include <QVector>
#include <QWidget>

class QStackedWidget;
class QTabBar;

class Workspaces : public QWidget
{
	Q_OBJECT

public:
	explicit Workspaces(QWidget *parent = nullptr);
	// Views of one workspace are added one after the other.
	void add(const QString &workspace, const QString &name, QWidget *view);
	int count() const;
	QWidget *widget(int i) const;
	QString tabText(int i) const { return i >= 0 && i < names_.size() ? names_[i] : QString(); }
	QString workspace(int i) const;
	int currentIndex() const;
	void setCurrentIndex(int i);
	QWidget *currentWidget() const { return widget(currentIndex()); }
	// The view, or the one that holds this widget.
	void setCurrentWidget(QWidget *w);
	QTabBar *workspaceBar() const { return bar_; }
	QTabBar *viewBar() const { return views_; }

signals:
	void currentChanged(int index);

private:
	void showBars();

	QTabBar *bar_, *views_;
	QStackedWidget *stack_;
	QStringList names_;
	QVector<int> spaceOf_;		// the workspace of each view
	QVector<int> last_;		// the view each workspace was left at
	bool filling_ = false;
};
