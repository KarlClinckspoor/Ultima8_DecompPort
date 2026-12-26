// The Animations tab: what characters and monsters do (ANIM.DAT), played, changed step by step, and copied to another
// shape; and where the Avatar's hands hold each weapon in them (WPNOVLAY.DAT).
#pragma once

#include <QTimer>

#include "data/anims.h"
#include "ui/fileview.h"

class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTreeWidget;

class AnimView : public FileView
{
	Q_OBJECT

public:
	explicit AnimView(QWidget *parent = nullptr);
	QStringList paths() const override { return {QStringLiteral("STATIC/ANIM.DAT"), QStringLiteral("STATIC/WPNOVLAY.DAT")}; }
	bool select(int shape, int set = -1);
	int shape() const;
	int set() const;
	void play(bool on);
	int step() const { return step_; }
	// ANIM.DAT with a change; empty with why it cannot be.
	QByteArray copied(int to, QString *error) const;		// all the shape's animations to another shape
	QByteArray withSteps(int count, QString *error) const;
	QByteArray withStep(int step, const Anims::Step &s) const;	// in the direction shown
	QImage picture(int step) const;

protected:
	void fill() override;
	void hideEvent(QHideEvent *e) override;

private:
	void fillSets();
	void fillSteps();
	void showStep();
	void edited(int row, int column);
	QByteArray with(int shape, int set, const QByteArray &anim) const;
	// Where the weapon chosen is in a step: x, y and the picture; false when it is not drawn.
	bool weaponAt(int step, int *x, int *y, int *frame) const;

	Anims::All all_;
	QListWidget *shapes_;
	QTreeWidget *sets_;
	QTableWidget *steps_;
	QComboBox *direction_, *weapon_;
	QSpinBox *count_;
	QLabel *picture_, *about_;
	QPushButton *play_, *copy_, *add_, *delete_;
	QTimer timer_;
	int step_ = 0;
	bool filling_ = false;
};
