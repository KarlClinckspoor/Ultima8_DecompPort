// The mods that come with the editor, each with what it does and whether the open game has it, to choose
// from: Mod > Mods That Come with It, and "Mods, in u8edit" in the port's settings screen.
#pragma once

#include <QDialog>
#include <QStringList>

class QCheckBox;
class QPushButton;
class World;

class ModList : public QDialog
{
	Q_OBJECT

public:
	ModList(const World &world, const QString &folder, QWidget *parent);
	// The files of those ticked that were not on already.
	QStringList chosen() const;

private:
	struct Row
	{
		QString path;
		QCheckBox *box;
	};
	QVector<Row> rows_;
	QPushButton *put_;
};
