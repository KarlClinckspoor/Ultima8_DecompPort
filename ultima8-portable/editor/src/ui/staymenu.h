// A menu that stays open when one of its switches is clicked, so several can be set at one go.
#pragma once

#include <QAction>
#include <QMenu>
#include <QMouseEvent>

class StayMenu : public QMenu
{
public:
	using QMenu::QMenu;

protected:
	void mouseReleaseEvent(QMouseEvent *e) override
	{
		QAction *a = actionAt(e->position().toPoint());
		if (a && a->isEnabled() && a->isCheckable())
			a->trigger();
		else
			QMenu::mouseReleaseEvent(e);
	}
};
