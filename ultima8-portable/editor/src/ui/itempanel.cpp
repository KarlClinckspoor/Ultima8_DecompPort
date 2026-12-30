#include "ui/itempanel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QLineEdit>
#include <QMenu>
#include <QToolButton>
#include <QIcon>
#include <QEvent>
#include <QSet>
#include <QSettings>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

#include "data/ucode.h"
#include "ui/flowlayout.h"
#include "ui/names.h"

enum { MapRole = Qt::UserRole, ItemRole, ClassRole, EventRole };

ItemPanel::ItemPanel(QWidget *parent) : QWidget(parent)
{
	picture_ = new QLabel;
	picture_->setFixedSize(112, 112);
	picture_->setAlignment(Qt::AlignCenter);
	picture_->setStyleSheet("background: #101014; border: 1px solid #333;");
	title_ = new QLabel;
	title_->setWordWrap(true);
	title_->setTextInteractionFlags(Qt::TextSelectableByMouse);
	QFont big = title_->font();
	big.setPointSizeF(big.pointSizeF() * 1.25);
	big.setBold(true);
	title_->setFont(big);

	tree_ = new QTreeWidget;
	tree_->setColumnCount(2);
	tree_->setHeaderLabels({tr("Field"), tr("Value")});
	tree_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
	tree_->setAlternatingRowColors(true);
	tree_->setRootIsDecorated(true);
	tree_->setToolTip(tr("Double-click a linked item to show it"));
	connect(tree_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *it) {
		const QVariant m = it->data(0, MapRole);
		if (m.isValid())
			emit goToItem(m.toInt(), it->data(0, ItemRole).toInt());
		else if (it->data(0, ClassRole).isValid())
			emit showUsecode(it->data(0, ClassRole).toInt(), it->data(0, EventRole).toInt());
	});

	editPage_ = new QWidget;
	editLayout_ = new QVBoxLayout(editPage_);
	readOnly_ = new QLabel;
	readOnly_->setWordWrap(true);
	readOnly_->setStyleSheet("color: #e0b050;");
	auto *scroll = new QScrollArea;
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setWidget(editPage_);

	tabs_ = new QTabWidget;
	tabs_->addTab(scroll, tr("Edit"));
	tabs_->addTab(tree_, tr("Details"));

	selectionNote_ = new QLabel;
	selectionNote_->setWordWrap(true);
	selectionNote_->setStyleSheet("color: #e8c860;");
	selectionNote_->hide();

	auto *inGame = new QGroupBox(tr("In the Running Game"));
	inGame->setObjectName("inGame");
	inGame->setStyleSheet("#inGame { border: 1px solid #5aff78; margin-top: 8px; padding-top: 6px; } "
		"#inGame::title { subcontrol-origin: margin; left: 8px; color: #5aff78; }");
	inGame_ = inGame;
	inGameWhere_ = new QLabel;
	inGameWhere_->setWordWrap(true);
	inGameHolds_ = new QTreeWidget;
	inGameHolds_->setHeaderHidden(true);
	inGameHolds_->setMinimumHeight(70);
	inGameHolds_->setMaximumHeight(170);
	inGameHolds_->setToolTip(tr("What it holds in the running game now. To change that, choose Running Game above the map"));
	auto *inGameBox = new QVBoxLayout(inGame);
	inGameBox->addWidget(inGameWhere_);
	inGameBox->addWidget(inGameHolds_);
	inGame->hide();

	center_ = new QPushButton(tr("Show on map"));
	connect(center_, &QPushButton::clicked, this, [this] { emit goToItem(map_, item_); });
	follow_ = new QPushButton;
	connect(follow_, &QPushButton::clicked, this, [this] {
		if (followMap_ >= 0 && !follow_->menu())
			emit goToItem(followMap_, followItem_);
	});
	findButton_ = new QPushButton;
	findButton_->hide();
	connect(findButton_, &QPushButton::clicked, this, [this] { emit find(findQuery_); });
	duplicate_ = new QPushButton(tr("Copy"));
	duplicate_->setToolTip(tr("A copy beside it (Ctrl+D on the map)"));
	connect(duplicate_, &QPushButton::clicked, this, [this] { emit duplicateItem(map_, item_); });
	delete_ = new QPushButton(tr("Delete"));
	delete_->setToolTip(tr("Delete it and what it holds (Delete on the map)"));
	connect(delete_, &QPushButton::clicked, this, [this] { emit deleteItem(map_, item_); });

	auto *head = new QHBoxLayout;
	head->addWidget(picture_);
	head->addWidget(title_, 1);
	auto *buttons = new FlowLayout;
	buttons->addWidget(center_);
	buttons->addWidget(follow_);
	buttons->addWidget(findButton_);
	usecode_ = new QPushButton(tr("Usecode"));
	usecode_->setToolTip(tr("The usecode class this item runs, in the Usecode tab; one can be made there if it has none"));
	connect(usecode_, &QPushButton::clicked, this, [this] {
		if (world_ && item_ >= 0)
			emit showUsecode(world_->classOf(world_->map(map_).items[item_]), -1);
	});
	buttons->addWidget(usecode_);
	buttons->addWidget(duplicate_);
	buttons->addWidget(delete_);
	auto *v = new QVBoxLayout(this);
	v->addLayout(head);
	v->addWidget(selectionNote_);
	v->addWidget(inGame_);
	v->addWidget(tabs_, 1);
	v->addLayout(buttons);
	showItem(nullptr, -1, -1);
}

void ItemPanel::setInGame(const QString &where, const ItemCacheFile *game, int holder)
{
	const bool holds = world_ && game && holder > 0 && world_->shapes().type(game->slot(holder).shape).family == FamilyContainer;
	QByteArray now = where.toUtf8();
	std::function<void(int, int)> list = [&](int slot, int depth) {
		for (int c : game->contents(slot, world_->shapes()))
		{
			const MapItem it = game->slot(c);
			now += QByteArray::number(depth) + ' ' + QByteArray::number(c) + ' ' + QByteArray::number(it.shape) + ' ' +
				QByteArray::number(it.frame) + ' ' + QByteArray::number(it.quality) + '\n';
			if (depth < 20)
				list(c, depth + 1);
		}
	};
	if (holds)
		list(holder, 0);
	if (now == inGameNow_)
		return;
	inGameNow_ = now;
	inGame_->setVisible(!where.isEmpty());
	inGameWhere_->setText(where);
	inGameHolds_->setVisible(holds);
	inGameHolds_->clear();
	if (!holds)
		return;
	std::function<void(QTreeWidgetItem *, int, int)> add = [&](QTreeWidgetItem *parent, int slot, int depth) {
		for (int c : game->contents(slot, world_->shapes()))
		{
			const MapItem it = game->slot(c);
			const int family = world_->shapes().type(it.shape).family;
			QString name = Names::itemName(*world_, map_, it);
			if ((family == FamilyQuantity || family == FamilyReagent) && it.quality > 1)
				name += QStringLiteral(" \u00d7 %1").arg(it.quality);
			auto *row = new QTreeWidgetItem({name});
			if (const Frame *f = world_->shapes().frame(it.shape, it.frame))
				row->setIcon(0, QIcon(QPixmap::fromImage(f->image)));
			row->setToolTip(0, tr("shape %1, frame %2; slot %3").arg(it.shape).arg(it.frame).arg(c));
			parent ? parent->addChild(row) : inGameHolds_->addTopLevelItem(row);
			if (depth < 20)
				add(row, c, depth + 1);
		}
	};
	add(nullptr, holder, 0);
	if (!inGameHolds_->topLevelItemCount())
		inGameHolds_->addTopLevelItem(new QTreeWidgetItem({tr("(nothing)")}));
	inGameHolds_->expandAll();
}

QTreeWidgetItem *ItemPanel::section(const QString &title)
{
	auto *s = new QTreeWidgetItem(tree_, {title});
	QFont f = s->font(0);
	f.setBold(true);
	s->setFont(0, f);
	s->setFirstColumnSpanned(true);
	s->setExpanded(true);
	return s;
}

// MonsterEgg::hatch's table.
static QString chanceText(int k)
{
	static const int percent[8] = {5, 10, 20, 35, 50, 65, 80, 100};
	return k >= 0 && k < 8 ? QObject::tr("%1 percent").arg(percent[k]) : QString::number(k);
}

static QString activityText(int k)
{
	return k == 0 ? QObject::tr("loiter") : k == 1 ? QObject::tr("fight") : k == 2 ? QObject::tr("stand") : QString::number(k);
}

// What a field of the Details tab means, for its tooltip.
static QString fieldHelp(const QString &field)
{
	static const QHash<QString, QString> help{
		{QObject::tr("Map"), QObject::tr("The map the item is on")},
		{QObject::tr("Index"), QObject::tr("The editor's number for the item on this map (not saved)")},
		{QObject::tr("From"), QObject::tr("The file the item is kept in, and its place there")},
		{QObject::tr("Depth"), QObject::tr("A contained item's x: how deep it is in its container's list")},
		{QObject::tr("Position"), QObject::tr("World x, y and z of the footpad's corner nearest the viewer; the top is z plus the shape's height")},
		{QObject::tr("Shape"), QObject::tr("The shape (U8SHAPES.FLX); it decides the item's type flags and usecode class")},
		{QObject::tr("Frame"), QObject::tr("The picture of the shape it shows; usecode often keeps states in it")},
		{QObject::tr("Status"), QObject::tr("The item's flag bits: invisible, flipped, owned, contained...")},
		{QObject::tr("Quality"), QObject::tr("A number whose meaning depends on the shape: a quantity, a key number, an egg's settings...")},
		{QObject::tr("npcNum"), QObject::tr("The NPC the item belongs to; for eggs, the hatch ranges")},
		{QObject::tr("mapNum"), QObject::tr("For eggs, the egg id (a teleport egg's destination map)")},
		{QObject::tr("Class"), QObject::tr("The usecode class the item runs: an NPC's own, a usecode egg's, or its shape's")},
		{QObject::tr("Has code"), QObject::tr("Whether EUSECODE.FLX has code for the class")},
		{QObject::tr("Family"), QObject::tr("The shape's family (TYPEFLAG.DAT): how the game treats quality, containers and eggs")},
		{QObject::tr("Footpad"), QObject::tr("The box the item takes up, in world units (32 a footpad step in x and y, 8 in z)")},
		{QObject::tr("Flags"), QObject::tr("The shape's type flags from TYPEFLAG.DAT; see the manual (Help > Manual)")},
		{QObject::tr("Weight, volume"), QObject::tr("From TYPEFLAG.DAT: what it weighs, and how much room it takes in a container")},
		{QObject::tr("Hatch range"), QObject::tr("The egg hatches when the Avatar comes within these steps of 32 units either side")},
		{QObject::tr("Teleport id"), QObject::tr("A sending egg goes to the receiving egg with this id on its destination map")},
		{QObject::tr("Goes to"), QObject::tr("The receiving egg this one sends the Avatar to; double-click to go there")},
		{QObject::tr("Senders"), QObject::tr("How many eggs and scripts send the Avatar to this egg")},
		{QObject::tr("Key number"), QObject::tr("A key opens the doors whose quality's low byte is its quality")},
		{QObject::tr("Locked"), QObject::tr("Door quality bit 0x400")},
		{QObject::tr("Open"), QObject::tr("Door quality bit 0x100")},
	};
	return help.value(field);
}

QTreeWidgetItem *ItemPanel::row(QTreeWidgetItem *parent, const QString &field, const QString &value, int map, int item)
{
	auto *r = new QTreeWidgetItem(parent, {field, value});
	const QString help = fieldHelp(field);
	if (!help.isEmpty())
		r->setToolTip(0, help);
	if (map >= 0 && item >= 0)
	{
		r->setData(0, MapRole, map);
		r->setData(0, ItemRole, item);
		r->setForeground(1, QColor(110, 170, 255));
	}
	r->setToolTip(1, value);
	return r;
}

static QString sourceName(const MapItem &it)
{
	switch (it.source)
	{
	case MapItem::Fixed: return it.record >= 0 ? QObject::tr("FIXED.DAT, record %1").arg(it.record) : QObject::tr("FIXED.DAT, new");
	case MapItem::NonFixed: return it.record >= 0 ? QObject::tr("NONFIXED.DAT, record %1").arg(it.record) : QObject::tr("NONFIXED.DAT, new");
	case MapItem::Glob: return QObject::tr("glob, item %1").arg(it.record);
	case MapItem::Npc:
		if (it.parent >= 0)
			return it.record > 0 ? QObject::tr("carried, item slot %1").arg(it.record) : QObject::tr("carried, new");
		return QObject::tr("NPC slot %1").arg(it.record);
	}
	return QString();
}

static QString hex(int v, int digits)
{
	return QStringLiteral("%1 (0x%2)").arg(v).arg(v, digits, 16, QLatin1Char('0'));
}

void ItemPanel::showItem(const World *world, int map, int item)
{
	world_ = world;
	map_ = map;
	item_ = item;
	const bool valid = world && item >= 0 && item < int(world->map(map).items.size()) &&
		!world->map(map).items[item].deleted;
	center_->setEnabled(valid);
	usecode_->setEnabled(valid);
	if (!valid)
	{
		item_ = -1;
		tree_->clear();
		picture_->clear();
		title_->setText(tr("Click an item on the map."));
		follow_->hide();
		findButton_->hide();
		duplicate_->setEnabled(false);
		delete_->setEnabled(false);
		fields_.clear();
		npcFields_.clear();
		editorKey_.clear();
		buildEditor();
		return;
	}
	refresh();
}

QString ItemPanel::titleOf(const MapItem &it) const
{
	return Names::itemLabel(*world_, map_, it);
}

void ItemPanel::setSelectionCount(int n)
{
	selectionCount_ = n;
	selectionNote_->setVisible(n > 1);
	selectionNote_->setText(tr("%1 items are selected: moves, Copy, Delete and flipping apply to them all; "
		"the fields below change only this one.").arg(n));
}

void ItemPanel::setFollow(const QString &text, const QVector<QPair<int, int>> &targets)
{
	if (QMenu *old = follow_->menu())
	{
		follow_->setMenu(nullptr);
		old->deleteLater();
	}
	followMap_ = followItem_ = -1;
	if (targets.isEmpty())
	{
		follow_->hide();
		return;
	}
	follow_->setText(text);
	follow_->show();
	if (targets.size() == 1)
	{
		followMap_ = targets.first().first;
		followItem_ = targets.first().second;
		follow_->setToolTip(Names::mapLabel(followMap_));
		return;
	}
	auto *menu = new QMenu(follow_);
	for (const auto &t : targets)
	{
		const MapItem &it = world_->map(t.first).items[t.second];
		QAction *a = menu->addAction(tr("%1: %2 at %3, %4, %5").arg(Names::mapLabel(t.first),
			Names::itemName(*world_, t.first, it)).arg(it.x).arg(it.y).arg(it.z));
		const int m = t.first, i = t.second;
		connect(a, &QAction::triggered, this, [this, m, i] { emit goToItem(m, i); });
	}
	follow_->setMenu(menu);
	follow_->setToolTip(QString());
}

void ItemPanel::refresh()
{
	if (!world_ || item_ < 0 || item_ >= int(world_->map(map_).items.size()) || world_->map(map_).items[item_].deleted)
	{
		showItem(world_, map_, -1);
		return;
	}
	const MapItem &it = world_->map(map_).items[item_];
	const Shapes &shapes = world_->shapes();
	title_->setText(titleOf(it));
	// The frame, up to twice its size.
	QPixmap pic(picture_->size() - QSize(2, 2));
	pic.fill(QColor(16, 16, 20));
	if (const Frame *f = shapes.frame(it.shape, it.frame))
	{
		QPainter p(&pic);
		const QImage &img = it.flipped() ? f->flipped : f->image;
		qreal s = std::min<qreal>(2, std::min(pic.width() / qreal(f->width), pic.height() / qreal(f->height)));
		QSizeF size = QSizeF(f->width, f->height) * s;
		p.setRenderHint(QPainter::SmoothPixmapTransform, s < 1);
		p.drawImage(QRectF(QPointF((pic.width() - size.width()) / 2, (pic.height() - size.height()) / 2), size), img);
	}
	picture_->setPixmap(pic);
	fillDetails();
	const bool editable = world_->readOnlyReason(map_, item_).isEmpty();
	const bool character = it.source == MapItem::Npc && it.parent < 0;
	const bool handled = editable || world_->running();
	duplicate_->setEnabled(handled && !character);
	delete_->setEnabled(handled && !character);
	// The editor is made again only when what it shows changes: the item, its kind, or whether
	// it can be changed; otherwise its values are updated, so typing is not lost.
	const QString key = QStringLiteral("%1/%2/%3/%4/%5/%6").arg(map_).arg(item_)
		.arg(shapes.type(it.shape).family).arg(editable).arg(it.frame == 0).arg(world_->running());
	if (key != editorKey_)
	{
		editorKey_ = key;
		buildEditor();
	}
	updateEditor();
}

void ItemPanel::fillDetails()
{
	const World *world = world_;
	const int map = map_, item = item_;
	tree_->clear();
	setFollow(QString(), {});
	findButton_->hide();
	const MapData &m = world->map(map);
	const MapItem &it = m.items[item];
	const Shapes &shapes = world->shapes();
	const TypeInfo &t = shapes.type(it.shape);
	title_->setText(titleOf(it));

	// The frame, up to twice its size.
	QPixmap pic(picture_->size() - QSize(2, 2));
	pic.fill(QColor(16, 16, 20));
	if (const Frame *f = shapes.frame(it.shape, it.frame))
	{
		QPainter p(&pic);
		const QImage &img = it.flipped() ? f->flipped : f->image;
		qreal s = std::min<qreal>(2, std::min(pic.width() / qreal(f->width), pic.height() / qreal(f->height)));
		QSizeF size = QSizeF(f->width, f->height) * s;
		p.setRenderHint(QPainter::SmoothPixmapTransform, s < 1);
		p.drawImage(QRectF(QPointF((pic.width() - size.width()) / 2, (pic.height() - size.height()) / 2), size), img);
	}
	picture_->setPixmap(pic);

	QTreeWidgetItem *s = section(tr("Item"));
	row(s, tr("Map"), Names::mapLabel(map));
	row(s, tr("Index"), QString::number(item));
	row(s, tr("From"), sourceName(it));
	if (it.contained())
		row(s, tr("Depth"), QString::number(it.x));
	else
		row(s, tr("Position"), tr("x %1, y %2, z %3 (top %4)").arg(it.x).arg(it.y).arg(it.z).arg(it.z + t.zSize * 8));
	row(s, tr("Shape"), QString::number(it.shape));
	row(s, tr("Frame"), QString::number(it.frame));
	row(s, tr("Status"), QStringLiteral("0x%1: %2").arg(it.flags, 4, 16, QLatin1Char('0')).arg(flagNames(it.flags)));
	row(s, tr("Quality"), hex(it.quality, 4));
	row(s, tr("npcNum"), hex(it.npcNum, 2));
	row(s, tr("mapNum"), hex(it.mapNum, 2));
	if (it.parent >= 0)
	{
		const MapItem &par = m.items[it.parent];
		row(s, it.source == MapItem::Glob ? tr("Glob egg") : tr("Container"), titleOf(par), map, it.parent);
	}

	const int cls = world->classOf(it);
	s = section(tr("Usecode"));
	QString clsName = world->usecode().className(cls);
	row(s, tr("Class"), clsName.isEmpty() ? QString::number(cls) : QStringLiteral("%1 (%2)").arg(clsName).arg(cls));
	row(s, tr("Has code"), world->usecode().hasClass(cls) ? tr("yes") : tr("no"));
	usecode_->setEnabled(true);
	// Each event the class handles leads to its routine.
	for (int e = 0; e < Ucode::EventCount; e++)
		if (world->usecode().eventOffset(cls, e))
		{
			QTreeWidgetItem *r = row(s, tr("Event %1").arg(e),
				Ucode::eventName(e).isEmpty() ? tr("(never sent)") : Ucode::eventName(e));
			r->setData(0, ClassRole, cls);
			r->setData(0, EventRole, e);
			r->setForeground(1, QColor(110, 170, 255));
			r->setToolTip(1, tr("Double-click for its routine in the Usecode tab"));
		}

	s = section(tr("Type"));
	row(s, tr("Family"), familyName(t.family));
	row(s, tr("Footpad"), tr("%1 x %2 x %3 (world units)").arg(t.worldX()).arg(t.worldY()).arg(t.worldZ()));
	QStringList bits;
	auto add = [&](bool on, const char *name) { if (on) bits << QString::fromLatin1(name); };
	add(t.fixed, "fixed"); add(t.solid, "solid"); add(t.sea, "sea"); add(t.land, "land");
	add(t.occl, "occludes"); add(t.bag, "bag"); add(t.damaging, "damaging"); add(t.noisy, "noisy");
	add(t.draw, "always drawn"); add(t.ignore, "ignore"); add(t.roof, "roof"); add(t.trans, "translucent");
	add(t.editor, "editor only"); add(t.explode, "explodes"); add(t.unknown1, "on top"); add(t.unknown2, "unknown2");
	row(s, tr("Flags"), bits.isEmpty() ? tr("none") : bits.join(", "));
	row(s, tr("Weight, volume"), QStringLiteral("%1, %2").arg(t.weight).arg(t.volume));
	if (t.equipType)
		row(s, tr("Equips as"), QString::number(t.equipType));
	if (t.animType)
		row(s, tr("Animation"), tr("type %1, data %2, speed %3").arg(t.animType).arg(t.animData).arg(t.animSpeed));
	row(s, tr("Frames"), QString::number(shapes.frameCount(it.shape)));

	switch (t.family)
	{
	case FamilyTeleportEgg:
		s = section(tr("Teleport egg"));
		row(s, tr("Hatch range"), tr("%1 x %2 (x32 units either side)").arg(EggInfo::xRange(it)).arg(EggInfo::yRange(it)));
		row(s, tr("Teleport id"), QString::number(EggInfo::teleportId(it)));
		if (EggInfo::sends(it))
		{
			row(s, tr("Role"), tr("sends the avatar"));
			row(s, tr("Fade"), (it.quality >> 8) ? tr("yes") : tr("no"));
			const int dm = EggInfo::destMap(it);
			const int de = world->map(dm).receivingEgg(shapes, EggInfo::teleportId(it));
			row(s, tr("Goes to"), de >= 0 ? tr("%1, egg #%2").arg(Names::mapLabel(dm)).arg(EggInfo::teleportId(it))
				: tr("%1, egg #%2 (not found!)").arg(Names::mapLabel(dm)).arg(EggInfo::teleportId(it)), de >= 0 ? dm : -1, de);
			if (de >= 0)
				setFollow(dm == map ? tr("Go to destination (this map)") : tr("Go to destination"), {qMakePair(dm, de)});
		}
		else
		{
			row(s, tr("Role"), tr("receives the avatar (frame 1)"));
			// Every egg (or script) that sends the avatar here.
			QVector<QPair<int, int>> from;
			for (const Transition &tr : world->transitions())
				if (tr.toMap == map && tr.toItem == item && tr.fromMap >= 0 && tr.fromItem >= 0 &&
					!from.contains(qMakePair(tr.fromMap, tr.fromItem)))
					from << qMakePair(tr.fromMap, tr.fromItem);
			row(s, tr("Senders"), from.isEmpty() ? tr("none found") : QString::number(from.size()));
			setFollow(from.size() == 1 ? tr("Go to sender") : tr("Go to sender (%1)").arg(from.size()), from);
		}
		break;
	case FamilyMonsterEgg:
	{
		s = section(tr("Monster egg"));
		row(s, tr("Hatch range"), tr("%1 x %2 (x32 units either side)").arg(EggInfo::xRange(it)).arg(EggInfo::yRange(it)));
		const int ms = EggInfo::monsterShape(it);
		QString mn = world->usecode().className(ms);
		QTreeWidgetItem *monster = row(s, tr("Monster shape"), mn.isEmpty() ? QString::number(ms) : QStringLiteral("%1 (%2)").arg(mn).arg(ms));
		if (world->usecode().hasClass(ms))
		{
			monster->setData(0, ClassRole, ms);
			monster->setData(0, EventRole, -1);
			monster->setForeground(1, QColor(110, 170, 255));
			monster->setToolTip(1, tr("Double-click for the monster's usecode"));
		}
		row(s, tr("Count"), QString::number(EggInfo::monsterCount(it)));
		row(s, tr("Chance"), chanceText(EggInfo::monsterProb(it)));
		row(s, tr("Activity"), activityText(EggInfo::monsterActivity(it)));
		row(s, tr("Monster id"), QString::number(EggInfo::monsterId(it)));
		break;
	}
	case FamilyUsecodeEgg:
		s = section(tr("Usecode egg"));
		row(s, tr("Hatch range"), tr("%1 x %2 (x32 units either side)").arg(EggInfo::xRange(it)).arg(EggInfo::yRange(it)));
		row(s, tr("Egg id"), QString::number(it.mapNum));
		row(s, tr("Runs"), tr("class %1, event 7 (hatch)").arg(cls));
		break;
	case FamilyGlobEgg:
	{
		s = section(tr("Glob egg"));
		row(s, tr("Glob"), QString::number(it.quality));
		int n = 0;
		for (const MapItem &g : m.items)
			if (!g.deleted && g.source == MapItem::Glob && g.parent == item)
				n++;
		row(s, tr("Items"), QString::number(n));
		break;
	}
	}

	fillLocks(it);

	// Ways in and out that involve this item.
	QTreeWidgetItem *ways = nullptr;
	for (const Transition &tr : world->transitions())
	{
		const bool out = tr.fromMap == map && tr.fromItem == item;
		const bool in = tr.toMap == map && tr.toItem == item;
		if (!out && !in)
			continue;
		if (!ways)
			ways = section(QObject::tr("Transitions"));
		QString how = tr.kind == Transition::TeleportEgg ? QObject::tr("teleport egg")
			: QStringLiteral("%1 (%2)").arg(world->usecode().className(tr.classId),
				tr.kind == Transition::UsecodeToEgg ? QStringLiteral("teleportToEgg") : QStringLiteral("Npc::teleport"));
		if (out)
		{
			QString where = tr.toEgg >= 0 ? QObject::tr("%1, egg #%2").arg(Names::mapLabel(tr.toMap)).arg(tr.toEgg)
				: QObject::tr("%1 at %2, %3, %4").arg(Names::mapLabel(tr.toMap)).arg(tr.x).arg(tr.y).arg(tr.z);
			row(ways, QObject::tr("To"), QStringLiteral("%1 by %2").arg(where, how), tr.toItem >= 0 ? tr.toMap : -1, tr.toItem);
		}
		if (in)
		{
			QString from = tr.fromMap >= 0 ? Names::mapLabel(tr.fromMap) : QObject::tr("usecode anywhere");
			row(ways, QObject::tr("From"), QStringLiteral("%1 by %2").arg(from, how), tr.fromMap, tr.fromItem);
		}
	}

	int held = 0;
	for (int k : it.contents)
		held += !m.items[k].deleted;
	if (held)
	{
		s = section(tr("Contents (%1)").arg(held));
		std::function<void(QTreeWidgetItem *, const MapItem &)> addKids = [&](QTreeWidgetItem *parent, const MapItem &c) {
			for (int k : c.contents)
			{
				const MapItem &kid = m.items[k];
				if (kid.deleted)
					continue;
				QString extra = kid.quality ? QStringLiteral(", quality %1").arg(kid.quality) : QString();
				QTreeWidgetItem *r = row(parent, titleOf(kid), tr("index %1%2").arg(k).arg(extra), map, k);
				addKids(r, kid);
			}
		};
		addKids(s, it);
	}
	tree_->resizeColumnToContents(0);
}

void ItemPanel::fillLocks(const MapItem &it)
{
	const World *world = world_;
	auto where = [&](int m, int i) {
		const MapData &d = world->map(m);
		const MapItem &x = d.items[i];
		const int root = d.root(i);
		const MapItem &r = d.items[root];
		QString text = tr("%1 at %2, %3, %4").arg(Names::mapLabel(m)).arg(r.x).arg(r.y).arg(r.z);
		if (x.contained())
			text += tr(", in %1").arg(Names::itemName(*world, m, d.items[x.parent]));
		return text;
	};
	// Every item anywhere for which want says yes.
	auto findAll = [&](const std::function<bool(const MapItem &)> &want) {
		QVector<QPair<int, int>> out;
		for (int m : world->mapNumbers())
		{
			const MapData &d = world->map(m);
			for (size_t i = 0; i < d.items.size(); i++)
				if (!d.items[i].deleted && want(d.items[i]))
					out << qMakePair(m, int(i));
		}
		return out;
	};
	auto listDoors = [&](QTreeWidgetItem *s, int key) {
		const auto doors = findAll([key](const MapItem &d) { return DoorInfo::isDoor(d.shape) && DoorInfo::keyOf(d) == key; });
		for (const auto &d : doors)
		{
			const MapItem &door = world->map(d.first).items[d.second];
			row(s, DoorInfo::locked(door) ? tr("Locked door") : tr("Door"), where(d.first, d.second), d.first, d.second);
		}
		if (doors.isEmpty())
			row(s, tr("Doors"), tr("none with key number %1").arg(key));
	};
	if (DoorInfo::isKey(it.shape))
	{
		QTreeWidgetItem *s = section(tr("Key"));
		row(s, tr("Key number"), it.quality ? QString::number(it.quality) : tr("0 (a blank)"));
		if (it.quality)
		{
			listDoors(s, it.quality);
			findQuery_ = QStringLiteral("key:%1").arg(it.quality);
			findButton_->setText(tr("Find key %1").arg(it.quality));
			findButton_->setToolTip(tr("Search every map for this key number's keys and doors"));
			findButton_->show();
		}
	}
	else if (it.shape == DoorInfo::KeyringShape)
	{
		QTreeWidgetItem *s = section(tr("Keyring"));
		const MapData &m = world->map(map_);
		bool any = false;
		for (int k : it.contents)
			if (!m.items[k].deleted && DoorInfo::isKey(m.items[k].shape) && m.items[k].quality)
			{
				any = true;
				row(s, tr("Key %1").arg(m.items[k].quality), Names::itemName(*world, map_, m.items[k]), map_, k);
				listDoors(s, m.items[k].quality);
			}
		if (!any)
			row(s, tr("Keys"), tr("none"));
	}
	else if (DoorInfo::isDoor(it.shape))
	{
		QTreeWidgetItem *s = section(tr("Door"));
		const int key = DoorInfo::keyOf(it);
		row(s, tr("Locked"), DoorInfo::locked(it) ? tr("yes") : tr("no"));
		row(s, tr("Open"), DoorInfo::open(it) ? tr("yes") : tr("no"));
		row(s, tr("Key number"), QString::number(key));
		const auto keys = findAll([key](const MapItem &k) { return DoorInfo::isKey(k.shape) && k.quality == key; });
		for (const auto &k : keys)
			row(s, tr("Key"), where(k.first, k.second), k.first, k.second);
		if (keys.isEmpty())
			row(s, tr("Keys"), key ? tr("none with number %1").arg(key) : tr("none (key number 0)"));
		findQuery_ = QStringLiteral("key:%1").arg(key);
		findButton_->setText(tr("Find key %1").arg(key));
		findButton_->setToolTip(tr("Search every map for this key number's keys and doors"));
		findButton_->show();
	}
}

// ---- The editor ----

static void clearLayout(QLayout *layout)
{
	while (QLayoutItem *child = layout->takeAt(0))
	{
		if (QWidget *w = child->widget())
		{
			w->hide();
			w->deleteLater();
		}
		else if (QLayout *l = child->layout())
			clearLayout(l);
		delete child;
	}
}

QString ItemPanel::monsterName(int shape) const
{
	QString name = Names::shapeName(shape);
	if (name.isEmpty())
		name = world_->usecode().className(shape).toLower().replace('_', ' ');
	return name.isEmpty() ? tr("shape %1").arg(shape) : tr("%1 (%2)").arg(name).arg(shape);
}

void ItemPanel::addChoice(Field &f, int value, const QString &text)
{
	QIcon icon;
	if (f.pictures)
		if (const Frame *p = world_->shapes().frame(value, 0); p && !p->image.isNull())
			icon = QIcon(QPixmap::fromImage(p->image));
	f.choice->addItem(icon, text, value);
}

bool ItemPanel::eventFilter(QObject *o, QEvent *e)
{
	if (e->type() == QEvent::Wheel && qobject_cast<QComboBox *>(o) && !static_cast<QComboBox *>(o)->hasFocus())
	{
		e->ignore();
		return true;
	}
	return QWidget::eventFilter(o, e);
}

// A character's statistics (NPCDATA.DAT).
void ItemPanel::buildStats(const MapItem &it)
{
	if (it.source == MapItem::Npc && it.parent < 0 && it.record > 0 && it.record < 256 && world_->hasNpcData() && !world_->running())
	{
		auto *box = new QGroupBox(tr("NPC %1").arg(it.record));
		auto *form = new QFormLayout(box);
		auto npc = [&](const QString &label, std::function<int(const NpcStats &)> get,
			std::function<void(NpcStats &, int)> set, int min, int max) {
			NpcField f{label, get, set, min, max};
			npcFields_.push_back(f);
		};
		npc(tr("Strength"), [](const NpcStats &s) { return s.str; }, [](NpcStats &s, int v) { s.str = v; }, 0, 127);
		npc(tr("Dexterity"), [](const NpcStats &s) { return s.dex; }, [](NpcStats &s, int v) { s.dex = v; }, 0, 127);
		npc(tr("Intelligence"), [](const NpcStats &s) { return s.intelligence; }, [](NpcStats &s, int v) { s.intelligence = v; }, 0, 127);
		npc(tr("Hit points"), [](const NpcStats &s) { return s.hp; }, [](NpcStats &s, int v) { s.hp = v; }, 0, 255);
		npc(tr("Mana"), [](const NpcStats &s) { return s.mana; }, [](NpcStats &s, int v) { s.mana = v; }, 0, 32767);
		npc(tr("Alignment"), [](const NpcStats &s) { return s.alignment & 0xf; },
			[](NpcStats &s, int v) { s.alignment = (s.alignment & 0xf0) | v; }, 0, 15);
		npc(tr("Enemies"), [](const NpcStats &s) { return s.alignment >> 4; },
			[](NpcStats &s, int v) { s.alignment = (s.alignment & 0x0f) | v << 4; }, 0, 15);
		auto bit = [&](const QString &label, bool second, int mask) {
			npc(label, [=](const NpcStats &s) { return ((second ? s.flags2 : s.flags1) & mask) ? 1 : 0; },
				[=](NpcStats &s, int v) {
					int &w = second ? s.flags2 : s.flags1;
					w = v ? (w | mask) : (w & ~mask);
				}, 0, 1);
		};
		bit(tr("Invincible"), false, NpcStats::Invincible);
		bit(tr("Immortal"), true, NpcStats::Immortal);
		bit(tr("Withstands death"), true, NpcStats::WithstandDeath);
		bit(tr("Poisoned"), true, NpcStats::Poisoned);
		bit(tr("Dead"), true, NpcStats::Dead);
		for (NpcField &f : npcFields_)
		{
			QWidget *w;
			if (f.max == 1)
			{
				f.check = new QCheckBox;
				w = f.check;
			}
			else
			{
				f.box = new QSpinBox;
				f.box->setRange(f.min, f.max);
				f.box->setKeyboardTracking(false);
				w = f.box;
			}
			form->addRow(f.label, w);
		}
		editLayout_->addWidget(box);
	}
}

void ItemPanel::buildEditor()
{
	readOnly_->setParent(nullptr);
	clearLayout(editLayout_);
	fields_.clear();
	npcFields_.clear();
	shapeName_ = nullptr;
	nudgeStep_ = nullptr;
	inside_ = nullptr;
	load_ = nullptr;
	if (!world_ || item_ < 0)
	{
		auto *hint = new QLabel(tr("Click an item on the map to change it, or pick a shape in the Shapes panel to place one."));
		hint->setWordWrap(true);
		editLayout_->addWidget(hint);
		editLayout_->addStretch();
		return;
	}
	const MapItem &it = world_->map(map_).items[item_];
	const TypeInfo &t = world_->shapes().type(it.shape);
	const QString why = world_->readOnlyReason(map_, item_);
	const bool editable = why.isEmpty();
	const bool handled = editable || world_->running();		// moved about, and things put in it
	if (!editable)
	{
		readOnly_->setText(why);
		editLayout_->addWidget(readOnly_);
		readOnly_->show();
	}

	auto add = [&](std::vector<Field> &into, const QString &label, std::function<int(const MapItem &)> get,
		std::function<void(MapItem &, int)> set, int min, int max, const QString &tip = QString()) {
		Field f{label, get, set, min, max, tip};
		into.push_back(f);
	};
	std::vector<Field> item, special, raw;	// raw: numbers whose meaning the fields above give, when it is known
	const bool contained = it.contained();
	if (!contained)
	{
		add(item, tr("X"), [](const MapItem &i) { return int(i.x); }, [](MapItem &i, int v) { i.x = uint16_t(v); }, 0, 0x7fff,
			tr("World x: grows down and to the right"));
		add(item, tr("Y"), [](const MapItem &i) { return int(i.y); }, [](MapItem &i, int v) { i.y = uint16_t(v); }, 0, 0x7fff,
			tr("World y: grows down and to the left"));
		add(item, tr("Z"), [](const MapItem &i) { return int(i.z); }, [](MapItem &i, int v) { i.z = uint8_t(v); }, 0, 0xfa,
			tr("Height; 251 and up take an item out of play"));
	}
	add(item, tr("Shape"), [](const MapItem &i) { return int(i.shape); }, [](MapItem &i, int v) { i.shape = uint16_t(v); }, 1, 2047,
		tr("The shape: its picture, type flags and usecode class. Changing it may move the item between FIXED.DAT and NONFIXED.DAT"));
	add(item, tr("Frame"), [](const MapItem &i) { return int(i.frame); }, [](MapItem &i, int v) { i.frame = uint8_t(v); }, 0, -1,
		tr("Which of the shape's pictures it shows ([ and ] on the map); usecode often keeps states in it"));
	if (it.source != MapItem::Npc || !world_->holds(it))	// else the game keeps its first item there
		add(raw, tr("Quality"), [](const MapItem &i) { return int(i.quality); }, [](MapItem &i, int v) { i.quality = uint16_t(v); }, 0, 0xffff,
		tr("Its meaning depends on the shape: a key's lock, a quantity, an egg's settings..."));
	add(raw, tr("npcNum"), [](const MapItem &i) { return int(i.npcNum); }, [](MapItem &i, int v) { i.npcNum = uint8_t(v); }, 0, 254,
		tr("The NPC it belongs to; for eggs, the hatch ranges"));
	if (it.source == MapItem::Npc && it.parent < 0)
		add(item, tr("Map"), [](const MapItem &i) { return int(i.mapNum); }, [](MapItem &i, int v) { i.mapNum = uint8_t(v); }, 0, 255,
			tr("The map they are on. Type another to move them there, with all they carry, to the same x, y and z"));
	else
		add(raw, tr("mapNum"), [](const MapItem &i) { return int(i.mapNum); }, [](MapItem &i, int v) { i.mapNum = uint8_t(v); }, 0, 255,
		tr("For eggs, the egg id (a teleport egg's destination map)"));
	auto flag = [&](const QString &label, uint16_t bit, const QString &tip) {
		Field f{label, [bit](const MapItem &i) { return (i.flags & bit) ? 1 : 0; },
			[bit](MapItem &i, int v) { i.flags = uint16_t(v ? (i.flags | bit) : (i.flags & ~bit)); }, 0, 1, tip};
		item.push_back(f);
	};
	flag(tr("Flipped"), FlagFlipped, tr("Mirrored left to right, its footpad's x and y swapped (F on the map)"));
	flag(tr("Invisible"), FlagInvisible, tr("Not drawn in the game"));
	flag(tr("Owned"), FlagOwned, tr("Taking it is stealing"));

	QString specialTitle;
	auto ranges = [&]() {
		add(special, tr("X range"), [](const MapItem &i) { return EggInfo::xRange(i); },
			[](MapItem &i, int v) { i.npcNum = uint8_t((i.npcNum & 0x0f) | v << 4); }, 0, 15,
			tr("It hatches when the avatar is within this many 32-unit steps either side in x"));
		add(special, tr("Y range"), [](const MapItem &i) { return EggInfo::yRange(i); },
			[](MapItem &i, int v) { i.npcNum = uint8_t((i.npcNum & 0xf0) | v); }, 0, 15);
	};
	switch (t.family)
	{
	case FamilyTeleportEgg:
		specialTitle = tr("Teleport egg");
		add(special, tr("Sends"), [](const MapItem &i) { return i.frame == 0 ? 1 : 0; },
			[](MapItem &i, int v) { i.frame = v ? 0 : 1; }, 0, 1, tr("Frame 0 sends the avatar; frame 1 is where it arrives"));
		add(special, tr("Teleport id"), [](const MapItem &i) { return EggInfo::teleportId(i); },
			[](MapItem &i, int v) { i.quality = uint16_t((i.quality & 0xff00) | v); }, 0, 255,
			tr("A sender goes to the receiving egg with the same id on its destination map"));
		if (EggInfo::sends(it))
		{
			add(special, tr("Destination map"), [](const MapItem &i) { return EggInfo::destMap(i); },
				[](MapItem &i, int v) { i.mapNum = uint8_t(v); }, 0, 255);
			add(special, tr("Fade"), [](const MapItem &i) { return (i.quality >> 8) ? 1 : 0; },
				[](MapItem &i, int v) { i.quality = uint16_t((i.quality & 0xff) | (v ? 0x100 : 0)); }, 0, 1,
				tr("Fade the screen out and in"));
			ranges();
		}
		break;
	case FamilyMonsterEgg:
		specialTitle = tr("Monster egg");
		add(special, tr("Monster"), [](const MapItem &i) { return EggInfo::monsterShape(i); },
			[](MapItem &i, int v) { i.quality = uint16_t((i.quality & 0xf800) | v); }, 0, 2047,
			tr("What hatches. The list has the monsters with statistics; another can be given by its shape in Quality, under Advanced"));
		// the shape of each monster there are statistics for, by name
		{
			QSet<int> had;
			for (const MonsterStats &m : world_->exeTables().monsters)
				if (m.shape && !had.contains(m.shape))
				{
					had << m.shape;
					special.back().names << qMakePair(m.shape, monsterName(m.shape));
				}
			std::sort(special.back().names.begin(), special.back().names.end(), [](const auto &a, const auto &b) {
				return a.second.compare(b.second, Qt::CaseInsensitive) < 0; });
			special.back().pictures = true;
		}
		add(special, tr("Count"), [](const MapItem &i) { return EggInfo::monsterCount(i); },
			[](MapItem &i, int v) { i.npcNum = uint8_t((i.npcNum & 0xf8) | v); }, 0, 7,
			tr("Shares its bits with the y range"));
		add(special, tr("Chance"), [](const MapItem &i) { return EggInfo::monsterProb(i); },
			[](MapItem &i, int v) { i.quality = uint16_t((i.quality & 0x7ff) | v << 11); }, 0, 7,
			tr("The chance it hatches when its usecode egg asks (MonsterEgg::hatch)"));
		for (int k = 0; k < 8; k++)
			special.back().names << qMakePair(k, chanceText(k));
		add(special, tr("Activity"), [](const MapItem &i) { return EggInfo::monsterActivity(i); },
			[](MapItem &i, int v) { i.mapNum = uint8_t((i.mapNum & 0xf8) | v); }, 0, 2,
			tr("What the monsters do (Npc::cSetActivity halts the game on any other value)"));
		for (int k = 0; k < 3; k++)
			special.back().names << qMakePair(k, activityText(k));
		add(special, tr("Monster id"), [](const MapItem &i) { return EggInfo::monsterId(i); },
			[](MapItem &i, int v) { i.mapNum = uint8_t((i.mapNum & 7) | v << 3); }, 0, 31);
		ranges();
		break;
	case FamilyUsecodeEgg:
		specialTitle = tr("Usecode egg");
		add(special, tr("Egg type"), [](const MapItem &i) { return int(i.quality); },
			[](MapItem &i, int v) { i.quality = uint16_t(v); }, 0, 0xffff,
			tr("Hatching runs usecode class 1151 + this"));
		add(special, tr("Egg id"), [](const MapItem &i) { return int(i.mapNum); },
			[](MapItem &i, int v) { i.mapNum = uint8_t(v); }, 0, 255);
		ranges();
		break;
	case FamilyGlobEgg:
		specialTitle = tr("Glob egg");
		add(special, tr("Glob"), [](const MapItem &i) { return int(i.quality); },
			[](MapItem &i, int v) { i.quality = uint16_t(v); }, 0, 3071,
			tr("The group of items in GLOB.FLX it puts down, placed from the corner of its 512-unit region"));
		break;
	}
	if (DoorInfo::isDoor(it.shape))
	{
		specialTitle = tr("Door");
		add(special, tr("Key number"), [](const MapItem &i) { return DoorInfo::keyOf(i); },
			[](MapItem &i, int v) { i.quality = uint16_t((i.quality & 0xff00) | v); }, 0, 255,
			tr("The key whose quality is this number opens it (the quality's low byte)"));
		add(special, tr("Locked"), [](const MapItem &i) { return DoorInfo::locked(i) ? 1 : 0; },
			[](MapItem &i, int v) { i.quality = uint16_t(v ? (i.quality | DoorInfo::Locked) : (i.quality & ~DoorInfo::Locked)); },
			0, 1, tr("Quality bit 0x400"));
		add(special, tr("Open"), [](const MapItem &i) { return DoorInfo::open(i) ? 1 : 0; },
			[](MapItem &i, int v) { i.quality = uint16_t(v ? (i.quality | DoorInfo::Open) : (i.quality & ~DoorInfo::Open)); },
			0, 1, tr("Quality bit 0x100; the frame shows it open or shut"));
	}
	else if (DoorInfo::isKey(it.shape))
	{
		specialTitle = tr("Key");
		add(special, tr("Key number"), [](const MapItem &i) { return int(i.quality); },
			[](MapItem &i, int v) { i.quality = uint16_t(v); }, 0, 255,
			tr("It opens the doors whose quality's low byte is this number; 0 is a blank"));
	}

	if ((t.family == FamilyQuantity || t.family == FamilyReagent) && special.empty())
	{
		specialTitle = tr("Amount");
		add(special, tr("How many"), [](const MapItem &i) { return int(i.quality); }, [](MapItem &i, int v) { i.quality = uint16_t(v); }, 0, 0xffff,
			tr("How many of them this one item stands for (its quality)"));
	}

	// A name for the shape, for items that have none of their own.
	{
		auto *box = new QGroupBox(tr("Name"));
		auto *form = new QFormLayout(box);
		const QString look = world_->itemName(map_, it, Names::fullNames());
		auto *game = new QLabel(look.isEmpty() ? tr("(none: it has no look routine, or it needs more than the editor knows)")
			: look);
		game->setWordWrap(true);
		game->setTextInteractionFlags(Qt::TextSelectableByMouse);
		form->addRow(tr("In the game"), game);
		const QString now = world_->itemName(map_, it, false);
		if (Names::fullNames() && now != look)
			form->addRow(tr("In this save"), new QLabel(now.isEmpty() ? tr("(none)") : now));
		shapeName_ = new QLineEdit(Names::shapeName(it.shape));
		shapeName_->setPlaceholderText(tr("a name for every item of shape %1").arg(it.shape));
		shapeName_->setToolTip(tr("Saved beside the game, in u8edit-names.json"));
		form->addRow(tr("Shape name"), shapeName_);
		const int shape = it.shape;
		connect(shapeName_, &QLineEdit::editingFinished, this, [this, shape] {
			if (!shapeName_ || shapeName_->text().trimmed() == Names::shapeName(shape))
				return;
			emit shapeNamed(shape, shapeName_->text());
		});
		editLayout_->addWidget(box);
	}

	auto makeGroup = [&](const QString &title, std::vector<Field> &list, QLayout *into = nullptr) {
		auto *box = new QGroupBox(title);
		auto *form = new QFormLayout(box);
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		for (Field &f : list)
		{
			QWidget *w;
			if (f.max == 1 && f.min == 0)
			{
				f.check = new QCheckBox;
				w = f.check;
			}
			else if (!f.names.isEmpty())
			{
				f.choice = new QComboBox;
				f.choice->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
				f.choice->setMinimumContentsLength(12);
				if (f.pictures)
					f.choice->setIconSize(QSize(36, 36));
				for (const auto &n : f.names)
					addChoice(f, n.first, n.second);
				f.choice->installEventFilter(this);	// the wheel scrolls the panel
				f.choice->setFocusPolicy(Qt::StrongFocus);
				w = f.choice;
			}
			else
			{
				f.box = new QSpinBox;
				f.box->setRange(f.min, f.max < 0 ? 255 : f.max);
				f.box->setKeyboardTracking(false);
				f.box->setAccelerated(true);
				w = f.box;
			}
			w->setEnabled(editable);
			w->setToolTip(f.tip);
			form->addRow(f.label, w);
			if (QWidget *label = form->labelForField(w))
				label->setToolTip(f.tip);
		}
		(into ? into : editLayout_)->addWidget(box);
		for (Field &f : list)
			fields_.push_back(f);
	};
	if (it.source == MapItem::Npc && it.parent >= 0 && world_->map(map_).items[it.parent].parent < 0
		&& (World::worn(it) || world_->wornPlace(it.shape) >= 0))
	{
		const int place = World::worn(it) ? it.z : world_->wornPlace(it.shape);
		add(item, tr("Worn"), [](const MapItem &i) { return World::worn(i) ? 1 : 0; }, [place](MapItem &i, int v) {
			i.flags = uint16_t(v ? i.flags | FlagEquipped : i.flags & ~FlagEquipped);
			i.z = uint8_t(v ? place : 0);
		}, 0, 1, tr("The character wears or wields it, instead of only carrying it"));
	}
	if (!special.empty())
		makeGroup(specialTitle, special);
	if (t.family == FamilyGlobEgg && it.source != MapItem::Glob)
	{
		auto *pick = new QPushButton(tr("Choose the Glob from Pictures..."));
		pick->setEnabled(editable);
		connect(pick, &QPushButton::clicked, this, [this] { emit pickGlob(map_, item_); });
		editLayout_->addWidget(pick);
	}
	if (t.family == FamilyGlobEgg || it.source == MapItem::Glob)
	{
		auto *edit = new QPushButton(tr("Edit the Glob..."));
		edit->setToolTip(tr("Change the items the glob egg puts down, in the Globs tab"));
		connect(edit, &QPushButton::clicked, this, [this] { emit editGlob(map_, item_); });
		editLayout_->addWidget(edit);
	}

	buildStats(it);

	// What it holds.
	if (world_->holds(it) && it.source != MapItem::Glob)
	{
		const bool character = it.source == MapItem::Npc && it.parent < 0;
		auto *box = new QGroupBox(character ? tr("Carries") : tr("Holds"));
		auto *v = new QVBoxLayout(box);
		inside_ = new QTreeWidget;
		inside_->setColumnCount(2);
		inside_->setHeaderLabels({tr("Item"), tr("Worn")});
		inside_->header()->setStretchLastSection(false);
		inside_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
		inside_->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
		inside_->setMinimumHeight(110);
		inside_->setToolTip(tr("Double-click an item to change it"));
		load_ = new QLabel;
		load_->setWordWrap(true);
		auto *add = new QPushButton(tr("Add the Picked Shape"));
		add->setToolTip(character ? tr("Give the character the shape picked in Shapes: worn when its place is free, else in the "
			"backpack when there is one") : tr("Put the shape picked in Shapes in it"));
		auto *open = new QPushButton(tr("Change"));
		auto *remove = new QPushButton(tr("Remove"));
		auto *bar = new FlowLayout;
		bar->addWidget(add);
		bar->addWidget(open);
		bar->addWidget(remove);
		v->addWidget(inside_);
		v->addWidget(load_);
		v->addLayout(bar);
		add->setEnabled(handled);
		QPushButton *out = nullptr;
		if (world_->running())
		{
			out = new QPushButton(tr("Take Out"));
			out->setToolTip(tr("Puts it on the ground beside what holds it"));
			bar->addWidget(out);
		}
		auto chosen = [this] {
			QTreeWidgetItem *row = inside_ ? inside_->currentItem() : nullptr;
			return row ? row->data(0, Qt::UserRole).toInt() : -1;
		};
		auto enable = [=] {
			open->setEnabled(chosen() >= 0);
			remove->setEnabled(handled && chosen() >= 0);
			if (out)
				out->setEnabled(chosen() >= 0);
		};
		if (out)
			connect(out, &QPushButton::clicked, this, [this, chosen] {
				if (chosen() >= 0)
					emit takeOut(map_, chosen());
			});
		enable();
		connect(inside_, &QTreeWidget::currentItemChanged, this, enable);
		auto show = [this, chosen] {
			if (chosen() >= 0)
				emit goToItem(map_, chosen());
		};
		connect(inside_, &QTreeWidget::itemDoubleClicked, this, show, Qt::QueuedConnection);
		connect(open, &QPushButton::clicked, this, show);
		connect(add, &QPushButton::clicked, this, [this] { emit putInside(map_, item_); });
		connect(remove, &QPushButton::clicked, this, [this, chosen] {
			if (chosen() >= 0)
				emit removeInside(map_, chosen());
		});
		editLayout_->addWidget(box);
	}
	makeGroup(tr("Item"), item);

	// The rest is seldom needed: folded away, and left as it was.
	auto *more = new QToolButton;
	more->setText(tr("Advanced"));
	more->setToolTip(tr("The numbers as the file has them, and small moves"));
	more->setCheckable(true);
	more->setAutoRaise(true);
	more->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	auto *advanced = new QWidget;
	auto *advancedLayout = new QVBoxLayout(advanced);
	advancedLayout->setContentsMargins(0, 0, 0, 0);
	auto unfold = [more, advanced](bool on) {
		more->setArrowType(on ? Qt::DownArrow : Qt::RightArrow);
		advanced->setVisible(on);
	};
	editLayout_->addWidget(more);
	editLayout_->addWidget(advanced);
	const bool open = QSettings().value("item/advanced", false).toBool();
	more->setChecked(open);
	unfold(open);
	connect(more, &QToolButton::toggled, this, [unfold](bool on) {
		QSettings().setValue("item/advanced", on);
		unfold(on);
	});
	makeGroup(tr("As in the File"), raw, advancedLayout);

	// Small moves along x, y and z, for this item and those selected with it.
	if (!contained)
	{
		auto *box = new QGroupBox(tr("Nudge"));
		auto *grid = new QGridLayout(box);
		nudgeStep_ = new QComboBox;
		for (int s : {1, 2, 4, 8, 16, 32, 64})
			nudgeStep_->addItem(QString::number(s), s);
		nudgeStep_->setCurrentIndex(std::max(0, nudgeStep_->findData(QSettings().value("nudgeStep", 1).toInt())));
		nudgeStep_->setToolTip(tr("World units a press moves (Alt+arrows on the map move by 1)"));
		connect(nudgeStep_, &QComboBox::currentIndexChanged, this, [this] {
			QSettings().setValue("nudgeStep", nudgeStep_->currentData().toInt());
		});
		grid->addWidget(new QLabel(tr("Step")), 0, 0);
		grid->addWidget(nudgeStep_, 0, 1, 1, 2);
		const char *axes[3] = {"X", "Y", "Z"};
		for (int a = 0; a < 3; a++)
		{
			grid->addWidget(new QLabel(QString::fromLatin1(axes[a])), a + 1, 0);
			for (int sign : {-1, 1})
			{
				auto *b = new QPushButton(sign < 0 ? QStringLiteral("\u2212") : QStringLiteral("+"));
				b->setAutoRepeat(!world_->running());
				b->setEnabled(handled);
				b->setToolTip(sign < 0 ? tr("Move it back along %1").arg(QString::fromLatin1(axes[a]))
					: tr("Move it on along %1").arg(QString::fromLatin1(axes[a])));
				connect(b, &QPushButton::clicked, this, [this, a, sign] {
					const int s = sign * (nudgeStep_ ? nudgeStep_->currentData().toInt() : 1);
					emit nudge(a == 0 ? s : 0, a == 1 ? s : 0, a == 2 ? s : 0);
				});
				grid->addWidget(b, a + 1, sign < 0 ? 1 : 2);
			}
		}
		advancedLayout->addWidget(box);
	}

	editLayout_->addStretch();

	// Connected once all are made, so the lists no longer move.
	for (size_t i = 0; i < fields_.size(); i++)
	{
		if (fields_[i].box)
			connect(fields_[i].box, &QSpinBox::valueChanged, this, [this, i](int v) { fieldChanged(fields_[i], v); });
		else if (fields_[i].choice)
			connect(fields_[i].choice, &QComboBox::activated, this, [this, i](int row) {
				fieldChanged(fields_[i], fields_[i].choice->itemData(row).toInt());
			});
		else
			connect(fields_[i].check, &QCheckBox::toggled, this, [this, i](bool v) { fieldChanged(fields_[i], v ? 1 : 0); });
	}
	for (size_t i = 0; i < npcFields_.size(); i++)
	{
		auto changed = [this, i](int v) {
			const int npc = world_->map(map_).items[item_].record;
			NpcStats s = world_->npcStats(npc);
			npcFields_[i].set(s, v);
			emit editNpc(npc, s);
		};
		if (npcFields_[i].box)
			connect(npcFields_[i].box, &QSpinBox::valueChanged, this, changed);
		else
			connect(npcFields_[i].check, &QCheckBox::toggled, this, [changed](bool v) { changed(v ? 1 : 0); });
	}
}

void ItemPanel::fillInside()
{
	if (!inside_)
		return;
	const QTreeWidgetItem *was = inside_->currentItem();
	const int chosen = was ? was->data(0, Qt::UserRole).toInt() : -1;
	static const char *const places[] = {QT_TR_NOOP("shield"), QT_TR_NOOP("arm"), QT_TR_NOOP("head"), QT_TR_NOOP("body"),
		QT_TR_NOOP("legs"), QT_TR_NOOP("weapon"), QT_TR_NOOP("back")};
	QTreeWidgetItem *select = nullptr;
	{
		const QSignalBlocker hold(inside_);
		inside_->clear();
		const MapData &m = world_->map(map_);
		std::function<void(QTreeWidgetItem *, int)> add = [&](QTreeWidgetItem *parent, int holder) {
			for (int c : m.items[holder].contents)
			{
				const MapItem &k = m.items[c];
				if (k.deleted)
					continue;
				const int family = world_->shapes().type(k.shape).family;
				QString name = Names::itemName(*world_, map_, k);
				if ((family == FamilyQuantity || family == FamilyReagent) && k.quality > 1)
					name += QStringLiteral(" \u00d7 %1").arg(k.quality);
				auto *row = new QTreeWidgetItem({name, !World::worn(k) ? QString() : k.z < 7 ? tr(places[k.z]) : tr("place %1").arg(k.z)});
				if (const Frame *f = world_->shapes().frame(k.shape, k.frame))
					row->setIcon(0, QIcon(QPixmap::fromImage(f->image)));
				row->setData(0, Qt::UserRole, c);
				row->setToolTip(0, Names::itemTooltip(*world_, map_, c));
				if (parent)
					parent->addChild(row);
				else
					inside_->addTopLevelItem(row);
				if (c == chosen)
					select = row;
				add(row, c);
			}
		};
		add(nullptr, item_);
		inside_->expandAll();
	}
	if (select)
		inside_->setCurrentItem(select);
	else
		inside_->setCurrentItem(nullptr);
	// How much of what it can take it has.
	const MapItem &it = world_->map(map_).items[item_];
	const bool character = it.source == MapItem::Npc && it.parent < 0;
	int has = 0;
	for (int c : it.contents)
		if (!world_->map(map_).items[c].deleted)
			has += character ? world_->weight(map_, c) : world_->volume(map_, c);
	const int most = world_->capacity(map_, item_);
	const QString over = has > most ? tr(" The game would not let anyone put this much in.") : QString();
	load_->setText((character ? tr("Weight %1 of %2.").arg(has / 10.0).arg(most / 10.0) : tr("Room taken: %1 of %2.").arg(has).arg(most)) + over);
	load_->setWordWrap(true);
}

void ItemPanel::updateEditor()
{
	if (!world_ || item_ < 0)
		return;
	fillInside();
	const MapItem &it = world_->map(map_).items[item_];
	for (Field &f : fields_)
	{
		const int v = f.get(it);
		if (f.box)
		{
			QSignalBlocker hold(f.box);
			if (f.max < 0)
				f.box->setMaximum(std::max(0, world_->shapes().frameCount(it.shape) - 1));
			f.box->setValue(v);
		}
		else if (f.choice)
		{
			// A value the list has no name for is shown all the same, and is not changed.
			if (f.choice->findData(v) < 0)
				addChoice(f, v, f.pictures ? monsterName(v) : tr("%1 (the game stops)").arg(v));
			f.choice->setCurrentIndex(f.choice->findData(v));
		}
		else
		{
			QSignalBlocker hold(f.check);
			f.check->setChecked(v != 0);
		}
	}
	if (!npcFields_.empty())
	{
		const NpcStats s = world_->npcStats(it.record);
		for (NpcField &f : npcFields_)
		{
			const int v = f.get(s);
			if (f.box)
			{
				QSignalBlocker hold(f.box);
				f.box->setValue(v);
			}
			else
			{
				QSignalBlocker hold(f.check);
				f.check->setChecked(v != 0);
			}
		}
	}
}

void ItemPanel::fieldChanged(Field &f, int value)
{
	if (!world_ || item_ < 0)
		return;
	MapItem next = world_->map(map_).items[item_];
	f.set(next, value);
	emit editItem(map_, item_, next, tr("Change %1 of %2").arg(f.label.toLower(), world_->describe(next)));
}
