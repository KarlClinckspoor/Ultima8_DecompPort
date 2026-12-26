// A shape's properties: its TYPEFLAG.DAT record (item/type.h). The size is the box the game moves,
// collides and sorts the drawing by: x and y in steps of 32 world units, the height in steps of 8.
// Shown over the shape's picture, so the box can be fitted to it. What it changes holds for every
// item of the shape, in every map.
#pragma once

#include <QDialog>

#include "data/shapes.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QSpinBox;
class World;

class ShapeTypeDialog : public QDialog
{
	Q_OBJECT

public:
	ShapeTypeDialog(const World &world, int shape, int frame, QWidget *parent = nullptr);
	TypeInfo type() const;

private:
	void updatePreview();

	const World &world_;
	int shape_;
	int frame_;
	TypeInfo original_;
	QSpinBox *x_, *y_, *z_, *weight_, *volume_, *animType_, *animData_, *animSpeed_, *equip_;
	QCheckBox *solid_, *land_, *sea_, *roof_, *draw_, *trans_, *occl_, *noisy_, *damaging_, *bag_, *editor_, *explode_, *top_, *fixed_;
	QComboBox *family_;
	QLabel *preview_;
	QLabel *summary_;
};
