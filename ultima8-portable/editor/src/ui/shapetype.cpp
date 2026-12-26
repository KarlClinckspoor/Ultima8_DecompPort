#include "ui/shapetype.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QSpinBox>
#include <QVBoxLayout>

#include "data/world.h"

ShapeTypeDialog::ShapeTypeDialog(const World &world, int shape, int frame, QWidget *parent)
	: QDialog(parent), world_(world), shape_(shape), frame_(frame), original_(world.shapes().type(shape))
{
	setWindowTitle(tr("Shape %1 Properties").arg(shape));
	const TypeInfo &t = original_;

	auto spin = [&](int value, int max, const QString &tip, const QString &suffix = QString()) {
		auto *s = new QSpinBox;
		s->setRange(0, max);
		s->setValue(value);
		s->setToolTip(tip);
		s->setSuffix(suffix);
		connect(s, &QSpinBox::valueChanged, this, &ShapeTypeDialog::updatePreview);
		return s;
	};
	x_ = spin(t.xSize, 15, tr("The footpad along the world's x (down and right on screen), in steps of 32 units"), tr(" x 32"));
	y_ = spin(t.ySize, 15, tr("The footpad along the world's y (down and left on screen), in steps of 32 units"), tr(" x 32"));
	z_ = spin(t.zSize, 15, tr("The height, in steps of 8 units; an item stands on another at its bottom plus this"), tr(" x 8"));
	weight_ = spin(t.weight, 255, tr("Weight (what the Avatar can carry; scaled by the family for quantities)"));
	volume_ = spin(t.volume, 255, tr("Volume (what a container can hold)"));
	if (t.family == FamilyQuantity || t.family == FamilyReagent)
		for (QSpinBox *s : {weight_, volume_})
		{
			s->setMinimum(1);
			s->setToolTip(s->toolTip() + tr(". At least 1: the game divides by it when some of several are picked up"));
		}
	equip_ = spin(t.equipType, 15, tr("Where it is worn: the equipment slot + 1, or 0"));
	animType_ = spin(t.animType, 15, tr("Animation: 0 none, 1 driven by the clock, 2 random"));
	animData_ = spin(t.animData, 15, tr("Animation data (how many frames, or the chance)"));
	animSpeed_ = spin(t.animSpeed, 15, tr("Animation speed"));

	auto check = [&](const QString &text, bool on, const QString &tip) {
		auto *c = new QCheckBox(text);
		c->setChecked(on);
		c->setToolTip(tip);
		connect(c, &QCheckBox::toggled, this, &ShapeTypeDialog::updatePreview);
		return c;
	};
	solid_ = check(tr("Solid"), t.solid, tr("Blocks movement: nothing can move into its box"));
	land_ = check(tr("Land"), t.land, tr("Can be stood on, and jumped to"));
	sea_ = check(tr("Sea"), t.sea, tr("Water"));
	roof_ = check(tr("Roof"), t.roof, tr("A roof: hidden when the Avatar is under it"));
	draw_ = check(tr("Draw"), t.draw, tr("Drawn even above the roof cut-off"));
	trans_ = check(tr("Translucent"), t.trans, tr("Palette colours 8 to 14 blend with what is behind (XFORMPAL.DAT)"));
	occl_ = check(tr("Occludes"), t.occl, tr("Hides what is behind it from the drawing (an optimisation)"));
	noisy_ = check(tr("Noisy"), t.noisy, tr("Gets the enter and leave fast area events, which start its usecode loops"));
	damaging_ = check(tr("Damaging"), t.damaging, tr("Hurts what touches it"));
	bag_ = check(tr("Bag"), t.bag, tr("A bag (drawn as one in containers)"));

	editor_ = check(tr("Editor only"), t.editor, tr("Not shown in the window of a container that holds it"));
	explode_ = check(tr("Explodes"), t.explode, tr("Explodes when it is hit, unless its script does something else"));
	top_ = check(tr("On top"), t.unknown1, tr("Drawn over an item it shares its place with, where the boxes do not say which is in front"));
	fixed_ = check(tr("Fixed"), t.fixed, tr("Part of the map, kept in FIXED.DAT; else it can be moved, and is kept in the saved game"));
	family_ = new QComboBox;
	for (int f = 0; f < 16; f++)
		family_->addItem(familyName(f));
	family_->setCurrentIndex(t.family);
	connect(family_, &QComboBox::currentIndexChanged, this, [this](int f) {
		for (QSpinBox *s : {weight_, volume_})
			s->setMinimum(f == FamilyQuantity || f == FamilyReagent ? 1 : 0);
		updatePreview();
	});
	const QString use = world.shapeUse(shape);
	fixed_->setEnabled(use.isEmpty());
	family_->setEnabled(use.isEmpty());

	preview_ = new QLabel;
	preview_->setMinimumSize(260, 220);
	preview_->setAlignment(Qt::AlignCenter);
	preview_->setStyleSheet("background: #101014; border: 1px solid #333;");
	summary_ = new QLabel;
	summary_->setWordWrap(true);

	auto *size = new QGroupBox(tr("Size: the box the game moves, collides and sorts by"));
	auto *sizeForm = new QFormLayout(size);
	sizeForm->addRow(tr("x (footpad)"), x_);
	sizeForm->addRow(tr("y (footpad)"), y_);
	sizeForm->addRow(tr("z (height)"), z_);

	auto *flags = new QGroupBox(tr("Flags"));
	auto *grid = new QGridLayout(flags);
	const QList<QCheckBox *> boxes = {solid_, land_, sea_, roof_, draw_, trans_, occl_, noisy_, damaging_, bag_, editor_, explode_, top_, fixed_};
	for (int i = 0; i < boxes.size(); i++)
		grid->addWidget(boxes[i], i / 2, i % 2);

	auto *more = new QGroupBox(tr("Other"));
	auto *moreForm = new QFormLayout(more);
	moreForm->addRow(tr("Family"), family_);
	moreForm->addRow(tr("Weight"), weight_);
	moreForm->addRow(tr("Volume"), volume_);
	moreForm->addRow(tr("Equip slot"), equip_);
	auto *anim = new QHBoxLayout;
	anim->addWidget(animType_);
	anim->addWidget(animData_);
	anim->addWidget(animSpeed_);
	moreForm->addRow(tr("Animation"), anim);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

	auto *left = new QVBoxLayout;
	left->addWidget(preview_, 1);
	left->addWidget(summary_);
	auto *right = new QVBoxLayout;
	right->addWidget(size);
	right->addWidget(flags);
	right->addWidget(more);
	right->addStretch();
	auto *top = new QHBoxLayout;
	top->addLayout(left, 1);
	top->addLayout(right);
	auto *v = new QVBoxLayout(this);
	v->addLayout(top, 1);
	auto *note = new QLabel((use.isEmpty() ? tr("Nothing in this game is of this shape yet, so its family and Fixed can be chosen; "
		"other saved games may have some. ") : tr("The family and Fixed stay, for %1: items are kept in FIXED.DAT or in the saved game by it, "
		"and the game would lose or double those in the wrong one. ").arg(use))
		+ tr("What is set here is written to STATIC/TYPEFLAG.DAT and holds for every item of this shape, in every map; the original "
		"is kept as TYPEFLAG.DAT.orig."));
	note->setWordWrap(true);
	v->addWidget(note);
	v->addWidget(buttons);
	updatePreview();
}

TypeInfo ShapeTypeDialog::type() const
{
	TypeInfo t = original_;
	t.xSize = uint8_t(x_->value());
	t.ySize = uint8_t(y_->value());
	t.zSize = uint8_t(z_->value());
	t.weight = uint8_t(weight_->value());
	t.volume = uint8_t(volume_->value());
	t.equipType = uint8_t(equip_->value());
	t.animType = uint8_t(animType_->value());
	t.animData = uint8_t(animData_->value());
	t.animSpeed = uint8_t(animSpeed_->value());
	t.solid = solid_->isChecked();
	t.land = land_->isChecked();
	t.sea = sea_->isChecked();
	t.roof = roof_->isChecked();
	t.draw = draw_->isChecked();
	t.trans = trans_->isChecked();
	t.occl = occl_->isChecked();
	t.noisy = noisy_->isChecked();
	t.damaging = damaging_->isChecked();
	t.bag = bag_->isChecked();
	t.editor = editor_->isChecked();
	t.explode = explode_->isChecked();
	t.unknown1 = top_->isChecked();
	t.fixed = fixed_->isChecked();
	t.family = uint8_t(family_->currentIndex());
	return t;
}

// The frame at twice its size, its hot spot (where the item's position is drawn) marked, and the
// box as the game sees it: the footpad from the hot spot back along -x and -y, raised by the height.
void ShapeTypeDialog::updatePreview()
{
	const TypeInfo t = type();
	const Frame *f = world_.shapes().frame(shape_, frame_);
	const qreal xd = t.xSize * 8, yd = t.ySize * 8, zd = t.zSize * 8;
	// Everything to draw, in screen pixels about the hot spot.
	QRectF area(-xd, -xd / 2 - yd / 2 - zd, xd + yd, xd / 2 + yd / 2 + zd);
	if (f)
		area |= QRectF(f->left(false), f->top(), f->width, f->height);
	area.adjust(-8, -8, 8, 8);
	const QSize box = preview_->size() - QSize(4, 4);
	const qreal scale = std::clamp(std::min(box.width() / area.width(), box.height() / area.height()), 0.25, 3.0);
	QPixmap pic(box);
	pic.fill(QColor(16, 16, 20));
	QPainter p(&pic);
	p.translate(pic.width() / 2.0, pic.height() / 2.0);
	p.scale(scale, scale);
	p.translate(-area.center());
	if (f)
		p.drawImage(QPointF(f->left(false), f->top()), f->image);
	p.setRenderHint(QPainter::Antialiasing, true);
	auto at = [&](qreal dx, qreal dy, qreal dz) { return QPointF(dx, dy - dz); };
	const QPointF b0 = at(0, 0, 0), bx = at(-xd, -xd / 2, 0), by = at(yd, -yd / 2, 0), bxy = at(-xd + yd, -xd / 2 - yd / 2, 0);
	const QPointF t0 = at(0, 0, zd), tx = at(-xd, -xd / 2, zd), ty = at(yd, -yd / 2, zd), txy = at(-xd + yd, -xd / 2 - yd / 2, zd);
	const qreal pen = 1.2 / scale;
	p.setPen(QPen(QColor(80, 160, 255, 160), pen, Qt::DashLine));
	p.drawLine(bx, bxy);
	p.drawLine(by, bxy);
	p.drawLine(bxy, txy);
	p.setPen(QPen(t.solid ? QColor(255, 160, 60) : QColor(120, 190, 255), pen * 1.4));
	p.setBrush(Qt::NoBrush);
	p.drawPolygon(QPolygonF() << t0 << tx << txy << ty);
	p.drawLine(b0, bx);
	p.drawLine(b0, by);
	p.drawLine(b0, t0);
	p.drawLine(bx, tx);
	p.drawLine(by, ty);
	p.setPen(QPen(Qt::white, pen));
	p.drawEllipse(QPointF(0, 0), 2.5 / scale, 2.5 / scale);
	p.end();
	preview_->setPixmap(pic);
	QString text = tr("Box: %1 x %2 x %3 world units. ").arg(t.xSize * 32).arg(t.ySize * 32).arg(t.zSize * 8);
	if (f)
		text += tr("Frame %1 is %2 x %3 pixels. ").arg(frame_).arg(f->width).arg(f->height);
	text += tr("The white dot is the item's position: the corner of the box nearest the viewer, at its bottom.");
	summary_->setText(text);
}
