#include "ui/animview.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "data/usecode.h"
#include "data/world.h"
#include "ui/flowlayout.h"

static const char Animations[] = "STATIC/ANIM.DAT", Weapons[] = "STATIC/WPNOVLAY.DAT";
enum { Avatar = 1, WeaponBytes = 4 };
enum Column { FrameColumn, MovesColumn, RisesColumn, SoundColumn, ReachColumn, FlippedColumn, GroundColumn, ScriptColumn, SpecialColumn, WeaponX, WeaponY, WeaponFrame, Columns };

// The shapes the weapons' pictures are, in WPNOVLAY.DAT's order (WeaponCache::typeArray).
static const struct { int shape; const char *name; } held[] = {{241, QT_TRANSLATE_NOOP("AnimView", "mace")}, {243, QT_TRANSLATE_NOOP("AnimView", "sword")},
	{244, QT_TRANSLATE_NOOP("AnimView", "axe")}, {245, QT_TRANSLATE_NOOP("AnimView", "dagger")}, {0x18e, QT_TRANSLATE_NOOP("AnimView", "earth glow")},
	{0x18f, QT_TRANSLATE_NOOP("AnimView", "air glow")}, {0x190, QT_TRANSLATE_NOOP("AnimView", "fire glow")}};

AnimView::AnimView(QWidget *parent) : FileView(parent)
{
	shapes_ = new QListWidget;
	shapes_->setIconSize(QSize(40, 40));
	sets_ = new QTreeWidget;
	sets_->setHeaderLabels({tr("Number"), tr("For"), tr("Steps")});
	sets_->setRootIsDecorated(false);
	steps_ = new QTableWidget(0, Columns);
	steps_->setHorizontalHeaderLabels({tr("Frame"), tr("Moves"), tr("Rises"), tr("Sound"), tr("Strikes"), tr("Flipped"), tr("Ground"), tr("Script"),
		tr("Special"), tr("Weapon X"), tr("Weapon Y"), tr("Weapon frame")});
	const char *tips[] = {QT_TR_NOOP("The shape's picture"), QT_TR_NOOP("How far it goes on, in steps of 4 units"), QT_TR_NOOP("How far it goes up; less than 0: down"),
		QT_TR_NOOP("A sound effect's number (Sound > Effects); 0: none"), QT_TR_NOOP("How far an attack strikes, 0 to 7; 0: this step does not"),
		QT_TR_NOOP("The picture is mirrored"), QT_TR_NOOP("It must stand on something here"), QT_TR_NOOP("The shape's usecode hears of it"),
		QT_TR_NOOP("The game does something of its own for the shape here"), QT_TR_NOOP("Where the weapon's picture is, from the Avatar's place"),
		QT_TR_NOOP("Where the weapon's picture is, from the Avatar's place"), QT_TR_NOOP("The picture of the weapon's shape")};
	for (int c = 0; c < Columns; c++)
		steps_->horizontalHeaderItem(c)->setToolTip(tr(tips[c]));
	steps_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
	direction_ = new QComboBox;
	direction_->addItems({tr("North"), tr("North east"), tr("East"), tr("South east"), tr("South"), tr("South west"), tr("West"), tr("North west")});
	direction_->setCurrentIndex(4);
	weapon_ = new QComboBox;
	weapon_->addItem(tr("No weapon"));
	for (const auto &w : held)
		weapon_->addItem(tr(w.name));
	count_ = new QSpinBox;
	count_->setRange(1, Anims::MostSteps);
	count_->setKeyboardTracking(false);
	count_->setPrefix(tr("Steps "));
	picture_ = new QLabel;
	picture_->setMinimumSize(200, 200);
	picture_->setAlignment(Qt::AlignCenter);
	picture_->setStyleSheet("background: #101014; border: 1px solid #333;");
	about_ = new QLabel;
	about_->setWordWrap(true);
	play_ = new QPushButton(tr("&Play"));
	play_->setCheckable(true);
	copy_ = new QPushButton(tr("&Copy All to a Shape..."));
	copy_->setToolTip(tr("Gives another shape all of these animations, in place of its own"));
	add_ = new QPushButton(tr("&Add..."));
	add_->setToolTip(tr("Another animation for this shape, a copy of the one shown"));
	delete_ = new QPushButton(tr("&Delete"));

	auto *bar = new FlowLayout;
	for (QWidget *w : QList<QWidget *>{play_, direction_, weapon_, count_, add_, delete_, copy_})
		bar->addWidget(w);
	auto *right = new QWidget;
	auto *v = new QVBoxLayout(right);
	v->setContentsMargins(0, 0, 0, 0);
	v->addWidget(picture_, 1);
	v->addLayout(bar);
	v->addWidget(steps_, 1);
	v->addWidget(about_);
	auto *split = new QSplitter;
	split->addWidget(shapes_);
	split->addWidget(sets_);
	split->addWidget(right);
	split->setSizes({200, 240, 700});
	split->setStretchFactor(2, 1);
	auto *h = new QVBoxLayout(this);
	h->setContentsMargins(4, 4, 4, 4);
	h->addWidget(split);

	timer_.setInterval(100);
	connect(&timer_, &QTimer::timeout, this, [this] {
		if (const int n = Anims::steps(all_.value(shape()).value(set())); n > 0)
		{
			step_ = (step_ + 1) % n;
			showStep();
		}
	});
	connect(shapes_, &QListWidget::currentRowChanged, this, [this] { if (!filling_) fillSets(); });
	connect(sets_, &QTreeWidget::currentItemChanged, this, [this] { if (!filling_) fillSteps(); });
	connect(direction_, &QComboBox::currentIndexChanged, this, &AnimView::fillSteps);
	connect(weapon_, &QComboBox::currentIndexChanged, this, &AnimView::fillSteps);
	connect(steps_, &QTableWidget::currentCellChanged, this, [this](int row) {
		if (!filling_ && row >= 0)
		{
			step_ = row;
			showStep();
		}
	});
	connect(steps_, &QTableWidget::cellChanged, this, &AnimView::edited);
	connect(play_, &QPushButton::toggled, this, &AnimView::play);
	auto ask = [this](const QByteArray &file, const QString &error, const QString &what) {
		if (file.isEmpty())
			emit refused(error);
		else
			emit changeAsked(Animations, file, what);
	};
	connect(count_, &QSpinBox::valueChanged, this, [this, ask](int n) {
		if (filling_ || n == Anims::steps(all_.value(shape()).value(set())))
			return;
		QString error;
		ask(withSteps(n, &error), error, tr("Change how many steps animation %1 of shape %2 has").arg(set()).arg(shape()));
		fillSteps();
	});
	connect(copy_, &QPushButton::clicked, this, [this, ask] {
		bool ok = false;
		const int to = QInputDialog::getInt(this, tr("Copy the Animations"), tr("To shape"), 855, 1, 2047, 1, &ok);
		if (!ok)
			return;
		QString error;
		const int from = shape();
		ask(copied(to, &error), error, tr("Copy shape %1's animations to shape %2").arg(from).arg(to));
		if (error.isEmpty())
			select(to);
	});
	connect(add_, &QPushButton::clicked, this, [this, ask] {
		const Anims::Set mine = all_.value(shape());
		QStringList names;
		QVector<int> free;
		for (int n = 0; n < Anims::SetCount; n++)
			if (!mine.contains(n))
			{
				free << n;
				names << tr("%1 %2").arg(n).arg(Anims::name(n));
			}
		bool ok = false;
		const QString which = QInputDialog::getItem(this, tr("Add an Animation"), tr("The one the game uses for"), names, 0, false, &ok);
		if (!ok || mine.isEmpty())
			return;
		const int n = free[names.indexOf(which)], s = shape();
		ask(with(s, n, mine.value(set())), QString(), tr("Give shape %1 animation %2").arg(s).arg(n));
		select(s, n);
	});
	connect(delete_, &QPushButton::clicked, this, [this, ask] {
		if (shape() == Avatar)
			return emit refused(tr("The game needs the Avatar's animations."));
		ask(with(shape(), set(), QByteArray()), QString(), tr("Take animation %1 from shape %2").arg(set()).arg(shape()));
	});
	fill();
}

int AnimView::shape() const { return shapes_->currentItem() ? shapes_->currentItem()->data(Qt::UserRole).toInt() : -1; }
int AnimView::set() const { return sets_->currentItem() ? sets_->currentItem()->data(0, Qt::UserRole).toInt() : -1; }

bool AnimView::select(int shape, int set)
{
	for (int i = 0; i < shapes_->count(); i++)
		if (shapes_->item(i)->data(Qt::UserRole).toInt() == shape)
		{
			shapes_->setCurrentRow(i);
			for (int k = 0; k < sets_->topLevelItemCount(); k++)
				if (sets_->topLevelItem(k)->data(0, Qt::UserRole).toInt() == set)
				{
					sets_->setCurrentItem(sets_->topLevelItem(k));
					return true;
				}
			return set < 0;
		}
	return false;
}

void AnimView::fill()
{
	const int was = shape(), animation = set();
	filling_ = true;
	shapes_->clear();
	all_.clear();
	QString error;
	if (world_ && !world_->media(Animations).isNull() && !Anims::read(world_->media(Animations), &all_, &error))
		about_->setText(tr("ANIM.DAT: %1").arg(error));
	for (auto s = all_.cbegin(); s != all_.cend(); ++s)
	{
		const Frame *f = world_->shapes().frame(s.key(), 0);
		const QString name = s.key() == Avatar ? tr("the Avatar") : world_->usecode().className(s.key()).toLower();
		auto *item = new QListWidgetItem(f ? QIcon(QPixmap::fromImage(f->image)) : QIcon(), tr("%1 %2").arg(s.key()).arg(name), shapes_);
		item->setData(Qt::UserRole, s.key());
	}
	filling_ = false;
	if (!select(was, animation))
		shapes_->setCurrentRow(std::max(0, shapes_->currentRow()));
	fillSets();
	select(was, animation);
}

void AnimView::fillSets()
{
	const int was = set();
	filling_ = true;
	sets_->clear();
	const Anims::Set mine = all_.value(shape());
	for (auto a = mine.cbegin(); a != mine.cend(); ++a)
	{
		auto *item = new QTreeWidgetItem(sets_, {QString::number(a.key()), Anims::name(a.key()), QString::number(Anims::steps(a.value()))});
		item->setData(0, Qt::UserRole, a.key());
		if (a.key() == was)
			sets_->setCurrentItem(item);
	}
	if (!sets_->currentItem() && sets_->topLevelItemCount())
		sets_->setCurrentItem(sets_->topLevelItem(0));
	weapon_->setVisible(shape() == Avatar);
	copy_->setEnabled(shape() >= 0);
	filling_ = false;
	fillSteps();
}

void AnimView::fillSteps()
{
	const QByteArray anim = all_.value(shape()).value(set());
	const int n = Anims::steps(anim), d = direction_->currentIndex();
	filling_ = true;
	int x = 0, y = 0, frame = 0;
	const bool weapon = weaponAt(0, &x, &y, &frame);
	for (int c = WeaponX; c <= WeaponFrame; c++)
		steps_->setColumnHidden(c, !weapon);
	steps_->setRowCount(n);
	for (int i = 0; i < n; i++)
	{
		const Anims::Step s = Anims::step(anim, d, i);
		const int numbers[] = {s.frame, s.distance, s.dz, s.sound, s.reach};
		const bool marks[] = {s.flipped, s.onGround, s.callsScript, s.special};
		steps_->setVerticalHeaderItem(i, new QTableWidgetItem(QString::number(i)));
		for (int c = 0; c < 5; c++)
			steps_->setItem(i, c, new QTableWidgetItem(QString::number(numbers[c])));
		for (int c = 0; c < 4; c++)
		{
			auto *item = new QTableWidgetItem;
			item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
			item->setCheckState(marks[c] ? Qt::Checked : Qt::Unchecked);
			steps_->setItem(i, FlippedColumn + c, item);
		}
		if (weapon && weaponAt(i, &x, &y, &frame))
		{
			steps_->setItem(i, WeaponX, new QTableWidgetItem(QString::number(x)));
			steps_->setItem(i, WeaponY, new QTableWidgetItem(QString::number(y)));
			steps_->setItem(i, WeaponFrame, new QTableWidgetItem(QString::number(frame)));
		}
	}
	count_->setValue(std::max(1, n));
	for (QWidget *w : QList<QWidget *>{count_, play_, add_, delete_, direction_})
		w->setEnabled(n > 0);
	step_ = std::clamp(step_, 0, std::max(0, n - 1));
	filling_ = false;
	if (n)
		about_->setText(tr("Shape %1 has %2 pictures. The numbers can be typed over; a change holds for this direction only.")
			.arg(shape()).arg(world_->shapes().frameCount(shape())));
	showStep();
}

QImage AnimView::picture(int n) const
{
	QImage out(200, 200, QImage::Format_ARGB32_Premultiplied);
	out.fill(QColor(16, 16, 20));
	if (!world_ || shape() < 0)
		return out;
	QPainter p(&out);
	p.translate(100, 150);
	p.scale(1.5, 1.5);
	const Anims::Step s = Anims::step(all_.value(shape()).value(set()), direction_->currentIndex(), n);
	if (const Frame *f = world_->shapes().frame(shape(), s.frame))
		p.drawImage(QPoint(f->left(s.flipped), f->top()), s.flipped ? f->flipped : f->image);
	int x = 0, y = 0, frame = 0;
	if (weaponAt(n, &x, &y, &frame))
		if (const Frame *f = world_->shapes().frame(held[weapon_->currentIndex() - 1].shape, frame))
			p.drawImage(QPoint(x + f->left(false), y + f->top()), f->image);
	return out;
}

void AnimView::showStep() { picture_->setPixmap(QPixmap::fromImage(picture(step_))); }

void AnimView::play(bool on)
{
	play_->setChecked(on);
	on ? timer_.start() : timer_.stop();
}

void AnimView::hideEvent(QHideEvent *e)
{
	play(false);
	QWidget::hideEvent(e);
}

bool AnimView::weaponAt(int n, int *x, int *y, int *frame) const
{
	Flex flex;
	const int which = weapon_->currentIndex() - 1, steps = Anims::steps(all_.value(shape()).value(set()));
	if (which < 0 || shape() != Avatar || n < 0 || n >= steps || !flex.setData(world_->media(Weapons), Weapons, nullptr) || set() >= flex.count())
		return false;
	const int at = ((which * Anims::Directions + direction_->currentIndex()) * steps + n) * WeaponBytes;
	if (at + WeaponBytes > flex.size(set()))
		return false;
	const char *p = flex.data(set()) + at;
	*x = int8_t(p[0]);
	*y = int8_t(p[1]);
	*frame = read16(p + 2);
	return true;
}

QByteArray AnimView::with(int shape, int set, const QByteArray &anim) const
{
	Anims::All all = all_;
	if (anim.isEmpty())
		all[shape].remove(set);
	else
		all[shape].insert(set, anim);
	return Anims::write(all);
}

QByteArray AnimView::withStep(int n, const Anims::Step &s) const
{
	QByteArray anim = all_.value(shape()).value(set());
	Anims::setStep(&anim, direction_->currentIndex(), n, s);
	return with(shape(), set(), anim);
}

QByteArray AnimView::withSteps(int count, QString *error) const
{
	Flex flex;
	if (shape() == Avatar && flex.setData(world_->media(Weapons), Weapons, nullptr) && set() < flex.count() && flex.size(set()))
	{
		*error = tr("The Avatar holds a weapon in this one, and the game has its place for so many steps only.");
		return QByteArray();
	}
	return with(shape(), set(), Anims::resized(all_.value(shape()).value(set()), count));
}

QByteArray AnimView::copied(int to, QString *error) const
{
	const Anims::Set mine = all_.value(shape());
	int last = -1;
	for (const QByteArray &a : mine)
		last = std::max(last, Anims::lastFrame(a));
	const int has = world_ ? world_->shapes().frameCount(to) : 0;
	if (mine.isEmpty() || to == shape())
		*error = tr("Choose another shape.");
	else if (to == Avatar)
		*error = tr("The Avatar's animations go with where the weapons are held, so they stay.");
	else if (last >= has)
		*error = tr("They show pictures up to %1, and shape %2 has %3: give it its pictures first (Shapes > Sprite).").arg(last).arg(to).arg(has);
	else
	{
		Anims::All all = all_;
		all[to] = mine;
		return Anims::write(all);
	}
	return QByteArray();
}

// What was typed or ticked in the table.
void AnimView::edited(int row, int column)
{
	if (filling_ || row < 0)
		return;
	const QTableWidgetItem *item = steps_->item(row, column);
	const bool mark = column >= FlippedColumn && column <= SpecialColumn, on = item->checkState() == Qt::Checked;
	bool ok = true;
	const int v = mark ? 0 : item->text().trimmed().toInt(&ok);
	QString why;
	const auto range = [&](int from, int to) {
		if (!ok || v < from || v > to)
			why = tr("%1 goes from %2 to %3.").arg(steps_->horizontalHeaderItem(column)->text()).arg(from).arg(to);
		return why.isEmpty();
	};
	const int n = Anims::steps(all_.value(shape()).value(set()));
	if (column >= WeaponX)
	{
		Flex flex;
		int x, y, frame;
		const int which = weapon_->currentIndex() - 1;
		if (weaponAt(row, &x, &y, &frame) && flex.setData(world_->media(Weapons), Weapons, nullptr)
			&& range(column == WeaponFrame ? 0 : -128, column == WeaponFrame ? world_->shapes().frameCount(held[which].shape) - 1 : 127))
		{
			QVector<QByteArray> records;
			for (int i = 0; i < flex.count(); i++)
				records << flex.record(i);
			char *p = records[set()].data() + ((which * Anims::Directions + direction_->currentIndex()) * n + row) * WeaponBytes;
			if (column == WeaponFrame)
			{
				p[2] = char(v & 0xff);
				p[3] = char(v >> 8);
			}
			else
				p[column - WeaponX] = char(v);
			return emit changeAsked(Weapons, buildFlex(flex.bytes(), records, false), tr("Move the %1 in animation %2").arg(tr(held[which].name)).arg(set()));
		}
	}
	else
	{
		Anims::Step s = Anims::step(all_.value(shape()).value(set()), direction_->currentIndex(), row);
		switch (column)
		{
		case FrameColumn: if (range(0, std::min(0x7ff, world_->shapes().frameCount(shape()) - 1))) s.frame = v; break;
		case MovesColumn: if (range(-256, 255)) s.distance = v; break;
		case RisesColumn: if (range(-128, 127)) s.dz = v; break;
		case SoundColumn: if (range(0, 255)) s.sound = v; break;
		case ReachColumn: if (range(0, 7)) s.reach = v; break;
		case FlippedColumn: s.flipped = on; break;
		case GroundColumn: s.onGround = on; break;
		case ScriptColumn: s.callsScript = on; break;
		case SpecialColumn: s.special = on; break;
		}
		if (why.isEmpty())
			return emit changeAsked(Animations, withStep(row, s), tr("Change animation %1 of shape %2").arg(set()).arg(shape()));
	}
	if (!why.isEmpty())
		emit refused(why);
	fillSteps();
}
