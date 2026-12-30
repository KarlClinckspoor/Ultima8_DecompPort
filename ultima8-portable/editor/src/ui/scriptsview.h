// The scripts of the running game, as it tells them (docs/LIVE-VIEW.md): each one's class, the line it is at,
// and whose it is. In the Usecode tab.
#pragma once

#include <QVector>
#include <QWidget>

#include <functional>

class QLabel;
class QTreeWidget;
class QTreeWidgetItem;

class ScriptsView : public QWidget
{
	Q_OBJECT

public:
	struct Script
	{
		int classId = 0, offset = 0, item = 0;
		int pid = 0;		// the game's number for it

		bool operator==(const Script &o) const { return classId == o.classId && offset == o.offset && item == o.item && pid == o.pid; }
	};
	// Words for the list: the class's name, the line at an offset, whose an item's script is.
	struct Words
	{
		std::function<QString(int classId)> name;
		std::function<QString(int classId, int offset)> line;
		std::function<QString(int item)> whose;
	};

	explicit ScriptsView(QWidget *parent = nullptr);
	void setWords(const Words &words) { words_ = words; }
	void setScripts(const QVector<Script> &scripts, bool connected);
	const QVector<Script> &scripts() const { return scripts_; }
	QTreeWidget *list() const { return list_; }

signals:
	void showPlace(int classId, int offset);

private:
	Words words_;
	QVector<Script> scripts_;
	QTreeWidget *list_;
	QLabel *state_;
};
