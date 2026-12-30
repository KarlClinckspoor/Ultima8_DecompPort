#include "ui/scenesview.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

#include "data/gamefiles.h"
#include "data/language.h"
#include "data/ucdecomp.h"
#include "data/world.h"
#include "ui/edits.h"
#include "ui/flagsview.h"
#include "ui/flowlayout.h"
#include "ui/names.h"
#include "ui/translatedialog.h"

enum { UsecodeEggShape = 73, AvatarShape = 1, FlagBits = 0x400 * 8, TitleRow = -2 };

static const char *const directions[8] = {QT_TR_NOOP("up and right"), QT_TR_NOOP("right"), QT_TR_NOOP("down and right"),
	QT_TR_NOOP("down"), QT_TR_NOOP("down and left"), QT_TR_NOOP("left"), QT_TR_NOOP("up and left"), QT_TR_NOOP("up")};

static QString kindTitle(SceneStep::Kind k)
{
	switch (k)
	{
	case SceneStep::Walk: return ScenesView::tr("Walk");
	case SceneStep::Place: return ScenesView::tr("Put Somewhere at Once");
	case SceneStep::Turn: return ScenesView::tr("Turn");
	case SceneStep::Animate: return ScenesView::tr("Do an Animation");
	case SceneStep::Say: return ScenesView::tr("Say");
	case SceneStep::Wait: return ScenesView::tr("Wait");
	case SceneStep::CameraTo: return ScenesView::tr("Move the View to a Place");
	case SceneStep::CameraOn: return ScenesView::tr("Move the View to a Character");
	case SceneStep::FadeOut: return ScenesView::tr("Fade Out");
	case SceneStep::FadeIn: return ScenesView::tr("Fade In");
	case SceneStep::Music: return ScenesView::tr("Play Music");
	case SceneStep::Sound: return ScenesView::tr("Play a Sound");
	case SceneStep::SetFlag: return ScenesView::tr("Set a Flag");
	case SceneStep::Code: return ScenesView::tr("Usecode");
	case SceneStep::KindCount: break;
	}
	return QString();
}

ScenesView::ScenesView(Editor *editor, QWidget *parent) : QWidget(parent), editor_(editor)
{
	list_ = new QListWidget;
	list_->setObjectName(QStringLiteral("scenes"));
	list_->setToolTip(tr("Your scenes, and below them the ones the game came with"));
	auto *add = new QPushButton(tr("New"));
	add->setToolTip(tr("A new scene, in a usecode egg class the game does not use"));
	delete_ = new QPushButton(tr("Delete"));
	auto *left = new QWidget;
	auto *lv = new QVBoxLayout(left);
	lv->setContentsMargins(0, 0, 0, 0);
	auto *lb = new QHBoxLayout;
	lb->addWidget(add);
	lb->addWidget(delete_);
	lv->addWidget(list_, 1);
	lv->addLayout(lb);
	connect(list_, &QListWidget::itemClicked, this, [this](QListWidgetItem *i) {
		if (i->data(Qt::UserRole).toInt() == TitleRow)
		{
			folded_ = !folded_;
			fold();
		}
	});
	connect(add, &QPushButton::clicked, this, [this] { newScene(); });
	connect(delete_, &QPushButton::clicked, this, &ScenesView::deleteScene);
	connect(list_, &QListWidget::currentRowChanged, this, [this](int row) {
		if (!filling_ && row >= 0 && list_->item(row)->data(Qt::UserRole).toInt() != TitleRow)
		{
			const QListWidgetItem *i = list_->item(row);
			const int start = i->data(Qt::UserRole + 1).toInt();
			if (start >= 0)
				showPlayed(i->data(Qt::UserRole).toInt(), start);
			else
				showScene(i->data(Qt::UserRole).toInt());
		}
	});

	page_ = new QWidget;
	auto *v = new QVBoxLayout(page_);
	v->setContentsMargins(0, 0, 0, 0);
	when_ = new QWidget;
	auto *top = new FlowLayout(when_);
	top->setContentsMargins(0, 0, 0, 0);
	name_ = new QLineEdit;
	name_->setMaxLength(8);
	name_->setMaximumWidth(120);
	name_->setToolTip(tr("The class's name in the usecode: up to 8 letters, digits and _"));
	once_ = new QCheckBox(tr("Plays once"));
	once_->setToolTip(tr("Remembered in a global flag nothing else uses; otherwise it plays each time the Avatar comes to its egg"));
	if_ = new QCheckBox(tr("Only when flag"));
	ifFlag_ = new QSpinBox;
	ifFlag_->setRange(0, FlagBits - 1);
	ifFlag_->setKeyboardTracking(false);
	ifValue_ = new QComboBox;
	ifValue_->addItems({tr("is off"), tr("is on")});
	top->addWidget(new QLabel(tr("Name")));
	top->addWidget(name_);
	top->addWidget(once_);
	top->addWidget(if_);
	top->addWidget(ifFlag_);
	top->addWidget(ifValue_);
	v->addWidget(when_);
	connect(name_, &QLineEdit::editingFinished, this, [this] {
		const QString n = name_->text().trimmed().toUpper();
		if (filling_ || scene_.classId < 0 || n == scene_.name)
			return;
		scene_.name = n;
		commit(tr("Name scene %1").arg(n));
	});
	connect(once_, &QCheckBox::toggled, this, [this](bool on) {
		if (!filling_)
			setOnce(on);
	});
	auto condition = [this] {
		if (filling_ || scene_.classId < 0)
			return;
		scene_.ifFlag = if_->isChecked() ? ifFlag_->value() : -1;
		scene_.ifValue = ifValue_->currentIndex();
		commit(tr("Change when scene %1 plays").arg(scene_.name));
	};
	connect(if_, &QCheckBox::toggled, this, condition);
	connect(ifFlag_, &QSpinBox::valueChanged, this, [this, condition] { if (if_->isChecked()) condition(); });
	connect(ifValue_, &QComboBox::currentIndexChanged, this, [this, condition] { if (if_->isChecked()) condition(); });

	steps_ = new QListWidget;
	steps_->setAlternatingRowColors(true);
	auto *bar = new FlowLayout;
	auto *addStepButton = new QToolButton;
	addStepButton->setText(tr("Add Step"));
	addStepButton->setPopupMode(QToolButton::InstantPopup);
	auto *menu = new QMenu(addStepButton);
	for (int k = 0; k < SceneStep::KindCount; k++)
	{
		if (k == SceneStep::Wait || k == SceneStep::CameraTo || k == SceneStep::Music || k == SceneStep::SetFlag)
			menu->addSeparator();
		menu->addAction(kindTitle(SceneStep::Kind(k)), this, [this, k] { addStep(SceneStep::Kind(k)); });
	}
	addStepButton->setMenu(menu);
	bar->addWidget(addStepButton);
	auto tool = [&](const QString &text, const QString &tip, std::function<void()> does) {
		auto *b = new QToolButton;
		b->setText(text);
		b->setToolTip(tip);
		connect(b, &QToolButton::clicked, this, does);
		bar->addWidget(b);
		stepButtons_ << b;
	};
	tool(tr("Up"), tr("The step sooner"), [this] { moveStep(-1); });
	tool(tr("Down"), tr("The step later"), [this] { moveStep(1); });
	tool(tr("Copy"), tr("The step again, after it"), [this] { copyStep(); });
	tool(tr("Remove"), tr("Take the step out"), [this] { removeStep(); });
	auto play = [&](const QString &text, const QString &tip, std::function<int()> from) {
		auto *b = new QPushButton(text);
		b->setToolTip(tip);
		connect(b, &QPushButton::clicked, this, [this, from] {
			finish();		// one that cannot be made yet is played all the same
			if (!scene_.steps.isEmpty())
				emit playAsked(from());
		});
		bar->addWidget(b);
		plays_ << b;
	};
	play(tr("Play"), tr("See the scene on the map, without the game. Nothing is changed by it"), [] { return 0; });
	play(tr("Play from This Step"), tr("The steps before it are taken as done"), [this] { return std::max(0, step()); });
	auto *stepsSide = new QWidget;
	auto *sv = new QVBoxLayout(stepsSide);
	sv->setContentsMargins(0, 0, 0, 0);
	sv->addLayout(bar);
	live_ = new QLabel;
	live_->setObjectName("sceneRuns");
	live_->setWordWrap(true);
	live_->setStyleSheet("#sceneRuns { background: #1c4a28; color: #d8f2dc; padding: 4px; }");
	live_->hide();
	connect(live_, &QLabel::linkActivated, this, [this] {
		const auto now = running_;
		if (now.start >= 0)
			showPlayed(now.classId, now.start, std::max(0, now.step));
		else if (now.classId >= 0)
			showScene(now.classId, std::max(0, now.step));
	});
	sv->addWidget(live_);
	sv->addWidget(steps_, 1);
	auto *formSide = new QWidget;
	formPlace_ = new QVBoxLayout(formSide);
	formPlace_->setContentsMargins(0, 0, 0, 0);
	formPlace_->addStretch(1);
	auto *middle = new QSplitter;
	middle->addWidget(stepsSide);
	middle->addWidget(formSide);
	middle->setStretchFactor(0, 3);
	middle->setStretchFactor(1, 2);
	middle->setSizes({600, 320});
	v->addWidget(middle, 1);
	connect(steps_, &QListWidget::currentRowChanged, this, [this] {
		if (!filling_)
			buildForm();
	});

	state_ = new QLabel;
	state_->setWordWrap(true);
	state_->setTextInteractionFlags(Qt::TextSelectableByMouse);
	v->addWidget(state_);
	auto *bottom = new FlowLayout;
	auto *egg = putEgg_ = new QPushButton(tr("Put Its Egg on the Map..."));
	egg->setToolTip(tr("The scene plays when the Avatar comes near its egg. Click on the map where it goes"));
	goEgg_ = new QPushButton(tr("Go to Its Egg"));
	auto *code = new QPushButton(tr("Usecode"));
	code->setToolTip(tr("The usecode the steps make"));
	bottom->addWidget(egg);
	bottom->addWidget(goEgg_);
	bottom->addWidget(code);
	v->addLayout(bottom);
	connect(egg, &QPushButton::clicked, this, [this] {
		if (!finish())
			return;
		pickEgg_ = true;
		emit pickPlace(mapAt(0), UsecodeEggShape, 0);
	});
	connect(goEgg_, &QPushButton::clicked, this, [this] {
		const auto e = Scenes::eggs(*world(), scene_.classId);
		if (!e.isEmpty())
			emit goToItem(e.first().first, e.first().second);
	});
	connect(code, &QPushButton::clicked, this, [this] {
		if (finish())
			emit showUsecode(scene_.classId);
	});

	auto *split = new QSplitter;
	split->addWidget(left);
	split->addWidget(page_);
	split->setStretchFactor(1, 1);
	split->setSizes({180, 1000});
	auto *all = new QVBoxLayout(this);
	all->setContentsMargins(4, 4, 4, 4);
	all->addWidget(split);
	page_->setEnabled(false);
}

const World *ScenesView::world() const
{
	return editor_->world();
}

void ScenesView::readCast()
{
	if (!castStale_ || !world())
		return;
	castStale_ = false;
	cast_ = Scenes::characters(*world());
	names_.clear();
	for (int m : world()->mapNumbers())
		for (const MapItem &it : world()->map(m).items)
			if (!it.deleted && it.source == MapItem::Npc && it.parent < 0 && it.record > 0)
				names_.insert(it.record, it.record == 1 ? tr("the Avatar") : Names::itemName(*world(), m, it));
}

QString ScenesView::who(int npc) const
{
	const QString n = names_.value(npc);
	return n.isEmpty() ? tr("character %1").arg(npc) : n;
}

int ScenesView::mapAt(int step) const
{
	for (int k = std::min(step, int(scene_.steps.size()) - 1); k >= 0; k--)
		if (scene_.steps[k].kind == SceneStep::Place && scene_.steps[k].who == 1 && scene_.steps[k].map >= 0)
			return scene_.steps[k].map;
	const auto e = world() && scene_.classId >= 0 ? Scenes::eggs(*world(), scene_.classId) : QVector<QPair<int, int>>();
	return e.isEmpty() ? -1 : e.first().first;
}

QString ScenesView::describe(const SceneStep &s) const
{
	const QString at = QStringLiteral("%1, %2, %3").arg(s.x).arg(s.y).arg(s.z);
	QString out;
	switch (s.kind)
	{
	case SceneStep::Walk: out = tr("%1 walks to %2").arg(who(s), at); break;
	case SceneStep::Place:
		out = s.map < 0 ? tr("%1 is put at %2").arg(who(s), at) : tr("%1 is put at %2 on map %3").arg(who(s), at, Names::mapShort(s.map));
		break;
	case SceneStep::Turn:
		out = s.a >= 0 ? tr("%1 turns %2").arg(who(s), tr(directions[s.a & 7])) : tr("%1 turns to %2").arg(who(s), who(s.b));
		break;
	case SceneStep::Animate:
	{
		const QString n = Scenes::animationName(s.a);
		out = tr("%1: %2").arg(who(s), n.isEmpty() ? tr("animation %1").arg(s.a) : n);
		if (s.b > 1)
			out += tr(", %1 times").arg(s.b);
		break;
	}
	case SceneStep::Say: out = tr("%1 says \u201c%2\u201d").arg(who(s), s.text.simplified()); break;
	case SceneStep::Wait: out = tr("Wait %1 seconds").arg(s.a / 10.0); break;
	case SceneStep::CameraTo:
		if (own())
			out = tr("The view moves to %1").arg(at);
		else
			out = tr("The view moves to %1 in %2 seconds").arg(at).arg(s.a / 10.0);
		break;
	case SceneStep::CameraOn:
		if (own())
			out = tr("The view moves to %1, and follows").arg(who(s));
		else
			out = tr("The view moves to %1 in %2 seconds, and follows").arg(who(s)).arg(s.a / 10.0);
		break;
	case SceneStep::FadeOut: out = s.a ? tr("The screen fades to white") : tr("The screen fades to black"); break;
	case SceneStep::FadeIn: out = s.a ? tr("The screen comes back from white") : tr("The screen comes back from black"); break;
	case SceneStep::Music: out = tr("Music %1").arg(s.a); break;
	case SceneStep::Sound: out = tr("Sound %1").arg(s.a); break;
	case SceneStep::SetFlag:
	{
		const QString n = FlagsView::flagName(s.a, 1);
		out = tr("Flag %1 is set %2").arg(n.isEmpty() ? QString::number(s.a) : QStringLiteral("%1 (%2)").arg(s.a).arg(n), s.b ? tr("on") : tr("off"));
		break;
	}
	case SceneStep::Code: out = own() ? s.text.simplified() : tr("Usecode: %1").arg(s.text.simplified()); break;
	case SceneStep::KindCount: break;
	}
	if (!s.wait && SceneStep::canWait(s.kind))
		out += tr(" \u2014 while the next step goes on");
	return out;
}

int ScenesView::step() const
{
	return steps_->currentRow();
}

QString ScenesView::state() const
{
	return state_->text();
}

void ScenesView::fillScenes()
{
	const bool was = filling_;
	filling_ = true;
	list_->clear();
	if (world())
	{
		const auto &all = world()->ucNotes().scenes();
		for (auto s = all.cbegin(); s != all.cend(); ++s)
		{
			auto *row = new QListWidgetItem(tr("%1 (%2)").arg(s.value()["name"].toString()).arg(s.key()), list_);
			row->setData(Qt::UserRole, s.key());
			row->setData(Qt::UserRole + 1, -1);
			if (s.key() == scene_.classId && !own())
				list_->setCurrentItem(row);
		}
		// Reading every class takes a moment: once the tab is seen, and then only what changed.
		const Usecode &u = world()->usecode();
		if (isVisible())
			for (int c = 0; c < u.classCount(); c++)
			{
				const QByteArray record = u.hasClass(c) ? u.record(c) : QByteArray();
				auto &had = played_[c];
				if (had.first != record)
					had = {record, Scenes::played(u, c)};
			}
		bool first = true;
		for (auto p = played_.cbegin(); p != played_.cend(); ++p)
			for (const Scenes::Played &one : p->second)
			{
				if (all.contains(p.key()))
					continue;
				if (first)
				{
					auto *title = new QListWidgetItem(QString(), list_);
					title->setFlags(Qt::ItemIsEnabled);
					title->setData(Qt::UserRole, TitleRow);
					title->setData(Qt::UserRole + 1, -1);
					title->setToolTip(tr("Click to show or hide them"));
				}
				first = false;
				const QString named = world()->ucNotes().routineName(p.key(), one.start);
				auto *row = new QListWidgetItem(tr("%1 %2 (%3)").arg(u.className(p.key()), named.isEmpty() ? one.name : named).arg(p.key()), list_);
				row->setData(Qt::UserRole, p.key());
				row->setData(Qt::UserRole + 1, one.start);
				if (own() && p.key() == scene_.classId && one.nth == nth_)
					list_->setCurrentItem(row);
			}
	}
	fold();
	filling_ = was;
}

// The game's own scenes are many: they are folded away until asked for, or until one is open.
void ScenesView::fold()
{
	int title = -1;
	for (int r = 0; r < list_->count(); r++)
		if (list_->item(r)->data(Qt::UserRole).toInt() == TitleRow)
			title = r;
	if (title < 0)
		return;
	const bool shut = folded_ && list_->currentRow() <= title;
	list_->item(title)->setText(tr("%1 The game's own (%2)").arg(shut ? QStringLiteral("\u25b8") : QStringLiteral("\u25be"))
		.arg(list_->count() - title - 1));
	for (int r = title + 1; r < list_->count(); r++)
		list_->item(r)->setHidden(shut);
}

void ScenesView::reload()
{
	if (committing_)
		return;
	castStale_ = true;
	if (world() && fontsOf_ != world()->media("STATIC/U8FONTS.FLX"))
	{
		fontsOf_ = world()->media("STATIC/U8FONTS.FLX");
		Scenes::setLetters(Language::letters(fontsOf_, TranslateDialog::bundledFonts()));
	}
	const int row = step();
	text_ = nullptr;	// what was being typed is gone with the change
	made_ = true;
	if (own() && world())
	{
		// Its routine is where it was among the others, if those before it grew too.
		QVector<Ucdecomp::Routine> routines;
		const Usecode &u = world()->usecode();
		if (u.hasClass(scene_.classId) && Ucdecomp::decompile(u.record(scene_.classId), scene_.classId, &routines, nullptr)
			&& nth_ < routines.size() && !world()->ucNotes().scenes().contains(scene_.classId))
		{
			showPlayed(scene_.classId, routines[nth_].start, std::max(0, row));
			fillScenes();
			return;
		}
	}
	scene_.routine = -1;
	scene_.classId = scene_.classId >= 0 && world() && world()->ucNotes().scenes().contains(scene_.classId) ? scene_.classId
		: world() && !world()->ucNotes().scenes().isEmpty() ? world()->ucNotes().scenes().firstKey() : -1;
	fillScenes();
	showScene(scene_.classId, std::max(0, row));
}

void ScenesView::discard()
{
	reload();
}

void ScenesView::leave()
{
	filling_ = true;	// the lists tell of their rows as they go
	text_ = nullptr;
	scene_ = Scene();
	made_ = true;
}

void ScenesView::itemsChanged()
{
	castStale_ = true;
	if (isVisible())
		showState();
}

void ScenesView::showScene(int classId, int step)
{
	if ((classId != scene_.classId || own()) && scene_.classId >= 0 && !finish())
	{
		// The one with something wrong stays, or what was typed would be lost.
		fillScenes();
		return;
	}
	const bool there = world() && world()->ucNotes().scenes().contains(classId);
	scene_ = there ? Scene::fromJson(classId, world()->ucNotes().scenes()[classId]) : Scene();
	byHand_ = there && Scenes::changedByHand(world()->usecode(), world()->ucNotes(), scene_);
	present(step);
}

void ScenesView::showPlayed(int classId, int start, int step)
{
	if ((classId != scene_.classId || start != scene_.routine) && scene_.classId >= 0 && !finish())
	{
		fillScenes();
		return;
	}
	Scene s;
	QString error;
	QVector<Ucdecomp::Routine> routines;
	if (!world() || !Scenes::open(world()->usecode(), classId, start, &s, &error)
		|| !Ucdecomp::decompile(world()->usecode().record(classId), classId, &routines, &error))
	{
		if (world())
			emit editor_->refused(error);
		return;
	}
	nth_ = 0;
	while (nth_ < routines.size() && routines[nth_].start != start)
		nth_++;
	scene_ = s;
	byHand_ = false;
	present(step);
}

void ScenesView::present(int step)
{
	const int classId = scene_.classId;
	const bool there = classId >= 0;
	made_ = true;
	badStep_ = -1;
	problem_.clear();
	readCast();
	filling_ = true;
	page_->setEnabled(there);
	delete_->setEnabled(there && !own());
	when_->setVisible(!own());
	putEgg_->setVisible(!own());
	name_->setText(scene_.name);
	once_->setChecked(scene_.onceFlag >= 0);
	if_->setChecked(scene_.ifFlag >= 0);
	ifFlag_->setValue(std::max(0, scene_.ifFlag));
	ifValue_->setCurrentIndex(scene_.ifValue ? 1 : 0);
	for (int r = 0; r < list_->count(); r++)
		if (there && list_->item(r)->data(Qt::UserRole).toInt() != TitleRow && list_->item(r)->data(Qt::UserRole).toInt() == classId
			&& list_->item(r)->data(Qt::UserRole + 1).toInt() == scene_.routine)
			list_->setCurrentRow(r);
	fold();
	filling_ = false;
	fillSteps(step);
	buildForm();
	showState();
}

void ScenesView::fillSteps(int row)
{
	readCast();
	filling_ = true;
	steps_->clear();
	for (int k = 0; k < scene_.steps.size(); k++)
		steps_->addItem(QStringLiteral("%1. %2").arg(k + 1).arg(QString(3 * scene_.steps[k].depth, QLatin1Char(' ')) + describe(scene_.steps[k])));
	steps_->setCurrentRow(std::min(row, int(scene_.steps.size()) - 1));
	filling_ = false;
	showRunning();
}

const ScenesView::Placed *ScenesView::placed(int classId, int offset, const Usecode &played)
{
	const QByteArray record = played.record(classId);
	auto fill = [&](Placed &p, const Scene &scene, int first) {
		p = Placed();
		p.record = record;
		p.scene = scene;
		p.first = first;
		p.known = Scenes::places(played, scene, &p.starts, &p.end);
	};
	const auto &mine = world()->ucNotes().scenes();
	if (mine.contains(classId))
	{
		const Scene now = Scene::fromJson(classId, mine[classId]);
		const int first = played.eventOffset(classId, 7);
		Placed &p = placed_[{classId, -1}];
		if (p.record != record || !(p.scene == now))
			fill(p, now, first);
		return first > 0 && offset > first && (!p.known || offset <= p.end) ? &p : nullptr;
	}
	auto &had = played_[classId];
	if (had.first != record)
		had = {record, Scenes::played(played, classId)};
	int start = -1;
	for (int s : played.routineStarts(classId))
		if (s < offset)
			start = s;
	for (const Scenes::Played &one : had.second)
		if (one.start == start)
		{
			Placed &p = placed_[{classId, start}];
			if (p.record != record)
			{
				Scene scene;
				if (!Scenes::open(played, classId, start, &scene, nullptr))
					return nullptr;
				fill(p, scene, start);
			}
			return &p;
		}
	return nullptr;
}

void ScenesView::setRunning(const QVector<Script> &scripts, const Usecode *played)
{
	auto now = decltype(running_)();
	if (played && world())
		for (const Script &s : scripts)
		{
			if (!played->hasClass(s.classId))
				continue;
			const Placed *p = placed(s.classId, s.offset, *played);
			if (!p)
				continue;
			const bool shown = s.classId == scene_.classId && p->scene.routine == scene_.routine;
			if (now.classId >= 0 && !shown)
				continue;
			now.classId = s.classId;
			now.start = p->scene.routine;
			now.count = int(p->scene.steps.size());
			now.changed = !world()->usecode().hasClass(s.classId) || world()->usecode().record(s.classId) != p->record;
			now.step = p->known && !now.changed ? Scenes::stepAt(p->starts, s.offset) : -1;
			const QString name = p->scene.name.isEmpty() ? played->className(s.classId) : p->scene.name;
			now.says = now.changed ? tr("%1, which was changed here since the game was started").arg(name)
				: now.step < 0 ? name : now.step >= now.count ? tr("%1, at its end").arg(name)
				: tr("%1, step %2 of %3: %4").arg(name).arg(now.step + 1).arg(now.count).arg(describe(p->scene.steps[now.step]));
			if (shown)
				break;
		}
	const bool moved = now.classId != running_.classId || now.start != running_.start || now.step != running_.step || now.says != running_.says;
	running_ = now;
	runningText_ = now.says;
	if (moved)
		showRunning();
}

void ScenesView::setPreviewed(int classId, int routine, int step)
{
	previewed_ = {classId, routine, step};
	showRunning();
}

void ScenesView::showRunning()
{
	const int previewed = previewed_.classId >= 0 && previewed_.classId == scene_.classId && previewed_.routine == scene_.routine ? previewed_.step : -1;
	const bool shown = running_.classId >= 0 && running_.classId == scene_.classId && running_.start == scene_.routine;
	live_->setVisible(running_.classId >= 0);
	if (running_.classId >= 0)
		live_->setText(tr("The running game plays %1.").arg(running_.says.toHtmlEscaped())
			+ (shown ? QString() : QStringLiteral(" <a style='color:#9fe8ff' href='show'>%1</a>").arg(tr("Show it"))));
	for (int k = 0; k < steps_->count(); k++)
	{
		QListWidgetItem *row = steps_->item(k);
		// 2: played by the editor.
		const int now = k == previewed ? 2 : shown && k == runningStep() ? 1 : 0;
		if (now == row->data(Qt::UserRole).toInt())
			continue;
		row->setData(Qt::UserRole, now);
		row->setBackground(now == 2 ? QBrush(QColor(0x8a, 0x64, 0x10)) : now ? QBrush(QColor(0x2a, 0x78, 0x40)) : QBrush());
		row->setForeground(now ? QBrush(Qt::white) : QBrush());
		QFont f = steps_->font();
		f.setBold(now);
		row->setFont(f);
		if (now)
			steps_->scrollToItem(row);
	}
}

void ScenesView::showState()
{
	if (!world() || scene_.classId < 0)
	{
		state_->setText(tr("A scene is a list of steps: who walks where, who says what, when the screen fades. New makes one."));
		return;
	}
	QStringList lines;
	if (!problem_.isEmpty())
		lines << QStringLiteral("<span style='color:#e05040'>%1</span>").arg((badStep_ >= 0 ? tr("Step %1: %2. Nothing was changed in the usecode.")
			.arg(badStep_ + 1).arg(problem_) : problem_).toHtmlEscaped());
	if (byHand_)
		lines << tr("Its usecode was changed in Source since. Changing it here makes it again from the steps.");
	if (own())
		lines << tr("One of the game's own scenes. What is not a step is shown as its usecode; a change is made in that line alone.");
	else
		for (const QString &w : Scenes::warnings(*world(), scene_))
			lines << w.toHtmlEscaped();
	goEgg_->setEnabled(!Scenes::eggs(*world(), scene_.classId).isEmpty());
	state_->setText(lines.isEmpty() ? tr("Ready to play.") : lines.join(QStringLiteral("<br>")));
	for (int k = 0; k < stepButtons_.size(); k++)
		stepButtons_[k]->setEnabled(step() >= 0);
}

bool ScenesView::commit(const QString &what)
{
	if (!world() || scene_.classId < 0)
		return false;
	if (byHand_)
	{
		if (QMessageBox::question(this, tr("Scene %1").arg(scene_.name), tr("The usecode of this scene was changed in Source. Making it again "
			"from the steps loses those changes (Undo brings them back). Go on?"), QMessageBox::Yes | QMessageBox::No, QMessageBox::No)
			!= QMessageBox::Yes)
		{
			text_ = nullptr;
			showScene(scene_.classId, step());
			return false;
		}
		byHand_ = false;
	}
	QByteArray file;
	UcNotes notes;
	problem_.clear();
	made_ = own() ? Scenes::put(world()->usecode(), world()->ucNotes(), scene_, &file, &notes, &problem_, &badStep_)
		: Scenes::build(world()->usecode(), world()->ucNotes(), scene_, &file, &notes, &problem_, &badStep_);
	if (made_)
	{
		committing_ = true;
		editor_->editUsecode(scene_.classId, file, notes, what);
		committing_ = false;
		fillScenes();
	}
	const int row = step();
	bool other = false;
	if (made_ && own())
	{
		// The lines are others now, and what was typed as usecode can be a step, or several.
		const Scene was = scene_;
		QString error;
		if (!Scenes::open(world()->usecode(), was.classId, was.routine, &scene_, &error))
			scene_ = was;
		else
			// One with nothing in it yet is no line, and waits here for what is typed.
			for (int k = 0; k < was.steps.size(); k++)
				if (!Scenes::says(was.steps[k]) && k <= scene_.steps.size())
				{
					scene_.steps.insert(k, was.steps[k]);
					scene_.steps[k].from = -1;
				}
		other = scene_.steps.size() != was.steps.size() || (row >= 0 && row < scene_.steps.size()
			&& (scene_.steps[row].kind != was.steps[row].kind || scene_.steps[row].text != was.steps[row].text));
	}
	fillSteps(row);
	if (other)
		buildForm();
	showState();
	return made_;
}

bool ScenesView::finish()
{
	if (text_)
	{
		const int k = step();
		if (k >= 0 && k < scene_.steps.size() && scene_.steps[k].text != text_->toPlainText())
		{
			scene_.steps[k].text = text_->toPlainText();
			commit(tr("Change step %1 of scene %2").arg(k + 1).arg(scene_.name));
		}
	}
	return made_;
}

int ScenesView::newScene()
{
	if (!world() || !finish())
		return -1;
	const QVector<int> free = Scenes::freeClasses(world()->usecode(), world()->ucNotes());
	if (free.isEmpty())
	{
		emit editor_->refused(tr("There is no usecode egg class left for a scene."));
		return -1;
	}
	scene_ = Scene();
	scene_.classId = free.first();
	int n = 1;
	do
		scene_.name = QStringLiteral("SCENE%1").arg(n++);
	while (!Scenes::whyNotName(world()->usecode(), scene_.classId, scene_.name).isEmpty());
	scene_.onceFlag = Scenes::freeFlag(world()->usecode(), world()->ucNotes(), world()->flagBytes());
	byHand_ = false;
	text_ = nullptr;
	const int c = scene_.classId;
	if (!commit(tr("New scene %1").arg(scene_.name)))
		return -1;
	showScene(c);
	return c;
}

void ScenesView::deleteScene()
{
	if (!world() || scene_.classId < 0 || own())
		return;
	QByteArray file;
	UcNotes notes;
	QString error;
	if (!Scenes::remove(world()->usecode(), world()->ucNotes(), scene_.classId, &file, &notes, &error))
	{
		emit editor_->refused(error);
		return;
	}
	text_ = nullptr;
	made_ = true;
	editor_->deleteScene(scene_.classId, file, notes, Scenes::eggs(*world(), scene_.classId), tr("Delete scene %1").arg(scene_.name));
}

void ScenesView::setOnce(bool once)
{
	if (!world() || scene_.classId < 0 || own() || once == (scene_.onceFlag >= 0))
		return;
	scene_.onceFlag = once ? Scenes::freeFlag(world()->usecode(), world()->ucNotes(), world()->flagBytes()) : -1;
	commit(once ? tr("Play scene %1 once").arg(scene_.name) : tr("Play scene %1 each time").arg(scene_.name));
}

void ScenesView::addStep(SceneStep::Kind kind)
{
	if (scene_.classId < 0 || !finish())
		return;
	const int at = step() + 1;
	SceneStep s;
	s.kind = kind;
	// Who acted last, and where they are.
	for (int k = at - 1; k >= 0 && s.who == 1; k--)
		if (SceneStep::hasWho(scene_.steps[k].kind))
		{
			s.who = scene_.steps[k].who;
			s.by = scene_.steps[k].by;
			break;
		}
	if (kind == SceneStep::CameraOn && s.who < 0)
	{
		s.who = 1;
		s.by.clear();
	}
	if (at > 0)
		s.depth = scene_.steps[at - 1].depth + (scene_.steps[at - 1].kind == SceneStep::Code && scene_.steps[at - 1].text.endsWith(QLatin1Char('{')));
	readCast();
	const int here = mapAt(at - 1);
	s.map = here >= 0 ? here : cast_.value(1);
	if (SceneStep::hasPlace(kind))
	{
		bool found = false;
		for (int k = at - 1; k >= 0 && !found; k--)
			if (SceneStep::hasPlace(scene_.steps[k].kind))
			{
				s.x = scene_.steps[k].x;
				s.y = scene_.steps[k].y;
				s.z = scene_.steps[k].z;
				found = true;
			}
		const auto eggs = Scenes::eggs(*world(), scene_.classId);
		if (!found && !eggs.isEmpty())
		{
			const MapItem &e = world()->map(eggs.first().first).items[eggs.first().second];
			s.x = e.x;
			s.y = e.y;
			s.z = e.z;
		}
	}
	switch (kind)
	{
	case SceneStep::Walk: s.b = 1; break;
	case SceneStep::Turn: s.a = -1; s.b = s.who == 1 ? 2 : 1; break;
	case SceneStep::Animate: s.a = 47; s.b = 1; break;
	case SceneStep::Wait: s.a = 10; break;
	case SceneStep::CameraTo:
	case SceneStep::CameraOn: s.a = own() ? 2 : 10; break;
	case SceneStep::Say: s.text = tr("..."); break;
	case SceneStep::Code: s.text = QStringLiteral("// usecode"); break;
	case SceneStep::SetFlag: s.a = scene_.ifFlag >= 0 ? scene_.ifFlag : 0; s.b = 1; break;
	default: break;
	}
	scene_.steps.insert(at, s);
	fillSteps(at);
	commit(tr("Add a step to scene %1").arg(scene_.name));
	buildForm();
}

void ScenesView::moveStep(int by)
{
	const int k = step(), to = k + by;
	if (k < 0 || to < 0 || to >= scene_.steps.size() || !finish())
		return;
	scene_.steps.move(k, to);
	fillSteps(to);
	commit(tr("Move a step of scene %1").arg(scene_.name));
	buildForm();
}

void ScenesView::copyStep()
{
	const int k = step();
	if (k < 0 || !finish())
		return;
	scene_.steps.insert(k + 1, scene_.steps[k]);
	fillSteps(k + 1);
	commit(tr("Copy a step of scene %1").arg(scene_.name));
	buildForm();
}

void ScenesView::removeStep()
{
	const int k = step();
	if (k < 0)
		return;
	text_ = nullptr;	// with something wrong in it or not
	scene_.steps.remove(k);
	fillSteps(std::min(k, int(scene_.steps.size()) - 1));
	commit(tr("Remove a step of scene %1").arg(scene_.name));
	buildForm();
}

void ScenesView::setStep(int index, const SceneStep &s)
{
	if (index < 0 || index >= scene_.steps.size() || scene_.steps[index] == s)
		return;
	scene_.steps[index] = s;
	commit(tr("Change step %1 of scene %2").arg(index + 1).arg(scene_.name));
	buildForm();
}

void ScenesView::changed(const QString &what, const std::function<void(SceneStep &)> &change)
{
	const int k = step();
	if (filling_ || k < 0)
		return;
	SceneStep s = scene_.steps[k];
	change(s);
	if (s == scene_.steps[k])
		return;
	scene_.steps[k] = s;
	commit(what.isEmpty() ? tr("Change step %1 of scene %2").arg(k + 1).arg(scene_.name) : what);
}

QComboBox *ScenesView::whoBox(int now, const std::function<void(SceneStep &, int)> &set)
{
	auto *box = new QComboBox;
	for (auto c = cast_.cbegin(); c != cast_.cend(); ++c)
		box->addItem(tr("%1 \u00b7 %2 (map %3)").arg(c.key()).arg(who(c.key())).arg(c.value()), c.key());
	int row = box->findData(now);
	if (row < 0 && now < 0)
	{
		box->insertItem(0, tr("%1 (known when it plays)").arg(step() >= 0 ? scene_.steps[step()].by : QString()), now);
		row = 0;
	}
	else if (row < 0)
	{
		box->insertItem(0, tr("%1 \u00b7 not in this saved game").arg(now), now);
		row = 0;
	}
	box->setCurrentIndex(row);
	box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
	connect(box, &QComboBox::activated, this, [this, box, set] { changed(QString(), [&](SceneStep &s) { set(s, box->currentData().toInt()); }); });
	return box;
}

QSpinBox *ScenesView::number(int now, int min, int max, const std::function<void(SceneStep &, int)> &set)
{
	auto *box = new QSpinBox;
	box->setRange(min, max);
	box->setKeyboardTracking(false);
	box->setValue(now);
	connect(box, &QSpinBox::valueChanged, this, [this, set](int v) { changed(QString(), [&](SceneStep &s) { set(s, v); }); });
	return box;
}

void ScenesView::buildForm()
{
	text_ = nullptr;
	if (form_)
	{
		form_->hide();
		form_->deleteLater();
		form_ = nullptr;
	}
	const int k = step();
	for (QToolButton *b : stepButtons_)
		b->setEnabled(k >= 0);
	if (k < 0 || k >= scene_.steps.size() || !world())
		return;
	readCast();
	const SceneStep s = scene_.steps[k];
	auto *box = new QGroupBox(tr("Step %1: %2").arg(k + 1).arg(kindTitle(s.kind)));
	form_ = box;
	auto *f = new QFormLayout(box);
	f->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	if (SceneStep::hasWho(s.kind))
		f->addRow(tr("Who"), whoBox(s.who, [by = s.by](SceneStep &t, int v) {
			t.who = v;
			t.by = v < 0 ? by : QString();
		}));
	if (SceneStep::hasPlace(s.kind))
	{
		f->addRow(tr("X"), number(s.x, 0, 0x7fff, [](SceneStep &t, int v) { t.x = v; }));
		f->addRow(tr("Y"), number(s.y, 0, 0x7fff, [](SceneStep &t, int v) { t.y = v; }));
		f->addRow(tr("Z"), number(s.z, 0, 250, [](SceneStep &t, int v) { t.z = v; }));
		if (s.kind == SceneStep::Place)
		{
			QSpinBox *map = number(s.map, own() ? -1 : 0, 255, [](SceneStep &t, int v) { t.map = v; });
			if (own())
				map->setSpecialValueText(tr("the one they are on"));
			f->addRow(tr("Map"), map);
		}
		auto *pick = new QPushButton(tr("Pick on the Map..."));
		pick->setToolTip(tr("Click on the map where it is; right-click or Esc to stop"));
		f->addRow(pick);
		connect(pick, &QPushButton::clicked, this, [this, k] {
			pickEgg_ = false;
			const SceneStep &t = scene_.steps[k];
			int shape = AvatarShape, frame = 0;
			if (SceneStep::hasWho(t.kind) && cast_.contains(t.who))
				for (const MapItem &it : world()->map(cast_.value(t.who)).items)
					if (!it.deleted && it.source == MapItem::Npc && it.parent < 0 && it.record == t.who)
					{
						shape = it.shape;
						frame = it.frame;
					}
			emit pickPlace(t.kind == SceneStep::Place ? t.map : mapAt(k), shape, frame);
		});
	}
	auto check = [&](const QString &label, bool on, const QString &tip, std::function<void(SceneStep &, bool)> set) {
		auto *c = new QCheckBox(label);
		c->setChecked(on);
		c->setToolTip(tip);
		connect(c, &QCheckBox::toggled, this, [this, set](bool v) { changed(QString(), [&](SceneStep &t) { set(t, v); }); });
		f->addRow(c);
	};
	auto choice = [&](const QString &label, const QStringList &items, int now, std::function<void(SceneStep &, int)> set) {
		auto *c = new QComboBox;
		c->addItems(items);
		c->setCurrentIndex(now);
		connect(c, &QComboBox::activated, this, [this, set](int v) { changed(QString(), [&](SceneStep &t) { set(t, v); }); });
		f->addRow(label, c);
		return c;
	};
	auto seconds = [&](const QString &label) {
		auto *b = new QDoubleSpinBox;
		b->setRange(0.1, 60);
		b->setDecimals(1);
		b->setSingleStep(0.5);
		b->setKeyboardTracking(false);
		b->setSuffix(tr(" s"));
		b->setValue(s.a / 10.0);
		connect(b, &QDoubleSpinBox::valueChanged, this, [this](double v) { changed(QString(), [&](SceneStep &t) { t.a = qRound(v * 10); }); });
		f->addRow(label, b);
	};
	auto words = [&](const QString &tip, bool code) {
		text_ = new QPlainTextEdit(s.text);
		text_->setToolTip(tip);
		if (code)
		{
			QFont mono(QStringLiteral("monospace"));
			mono.setStyleHint(QFont::TypeWriter);
			text_->setFont(mono);
			text_->setLineWrapMode(QPlainTextEdit::NoWrap);
		}
		text_->installEventFilter(this);
		f->addRow(text_);
	};
	switch (s.kind)
	{
	case SceneStep::Walk:
		if (!own())
			check(tr("End exactly there"), s.b, tr("If the way is blocked, they are put there when they can get no nearer"), [](SceneStep &t, bool v) { t.b = v; });
		break;
	case SceneStep::Turn:
	{
		QStringList d{tr("towards...")};
		for (const char *n : directions)
			d << tr(n);
		auto *other = whoBox(s.b > 0 ? s.b : 1, [](SceneStep &t, int v) { t.b = v; });
		other->setEnabled(s.a < 0);
		choice(tr("To"), d, s.a + 1, [other](SceneStep &t, int v) {
			t.a = v - 1;
			t.b = v ? 0 : other->currentData().toInt();
			other->setEnabled(v == 0);
		});
		f->addRow(QString(), other);
		break;
	}
	case SceneStep::Animate:
	{
		int shape = -1;
		if (cast_.contains(s.who))
			for (const MapItem &it : world()->map(cast_.value(s.who)).items)
				if (!it.deleted && it.source == MapItem::Npc && it.parent < 0 && it.record == s.who)
					shape = it.shape;
		const QSet<int> has = world()->animations(shape);
		auto *c = new QComboBox;
		for (int a = 0; a < 64; a++)
			if ((has.contains(a) || s.who < 0) && !Scenes::animationName(a).isEmpty())
				c->addItem(Scenes::animationName(a), a);
		if (c->findData(s.a) < 0)
			c->insertItem(0, tr("%1 (they have none: nothing happens)").arg(Scenes::animationName(s.a)), s.a);
		c->setCurrentIndex(c->findData(s.a));
		c->setToolTip(tr("The animations this character's shape has"));
		connect(c, &QComboBox::activated, this, [this, c] { changed(QString(), [&](SceneStep &t) { t.a = c->currentData().toInt(); }); });
		f->addRow(tr("Animation"), c);
		if (!own())
			f->addRow(tr("Times"), number(std::max(1, s.b), 1, 100, [](SceneStep &t, int v) { t.b = v; }));
		break;
	}
	case SceneStep::Say:
		words(tr("What they say, over their head. A * starts a new page"), false);
		break;
	case SceneStep::Wait: seconds(tr("For")); break;
	case SceneStep::CameraTo:
	case SceneStep::CameraOn:
		if (!own())
			seconds(tr("In"));
		break;
	case SceneStep::FadeOut:
	case SceneStep::FadeIn:
		choice(s.kind == SceneStep::FadeOut ? tr("To") : tr("From"), {tr("black"), tr("white")}, s.a ? 1 : 0, [](SceneStep &t, int v) { t.a = v; });
		break;
	case SceneStep::Music: f->addRow(tr("Tune"), number(s.a, 0, 127, [](SceneStep &t, int v) { t.a = v; })); break;
	case SceneStep::Sound: f->addRow(tr("Sound"), number(s.a, 0, 0x7fff, [](SceneStep &t, int v) { t.a = v; })); break;
	case SceneStep::SetFlag:
		f->addRow(tr("Flag"), number(s.a, 0, FlagBits - 1, [](SceneStep &t, int v) { t.a = v; }));
		choice(tr("To"), {tr("off"), tr("on")}, s.b ? 1 : 0, [](SceneStep &t, int v) { t.b = v; });
		break;
	case SceneStep::Code:
		words(tr("Lines of usecode, as in Usecode > Source"), true);
		break;
	default: break;
	}
	if (SceneStep::canWait(s.kind))
		check(tr("Wait for it to end"), s.wait, tr("Off: the next step starts at the same time"), [](SceneStep &t, bool v) { t.wait = v; });
	formPlace_->insertWidget(0, box);
}

void ScenesView::showEvent(QShowEvent *e)
{
	QWidget::showEvent(e);
	fillScenes();
}

bool ScenesView::eventFilter(QObject *o, QEvent *e)
{
	if (text_ && o == text_ && e->type() == QEvent::FocusOut)
		finish();
	return QWidget::eventFilter(o, e);
}

void ScenesView::placePicked(int map, int x, int y, int z)
{
	if (!world() || scene_.classId < 0)
		return;
	if (pickEgg_)
	{
		pickEgg_ = false;
		MapItem egg;
		egg.shape = UsecodeEggShape;
		egg.quality = uint16_t(scene_.classId - UsecodeEggClassBase);
		egg.x = uint16_t(x);
		egg.y = uint16_t(y);
		egg.z = uint8_t(z);
		egg.npcNum = 0x22;	// 64 units each way
		editor_->addItem(map, egg, -1, tr("Put the egg of scene %1 on the map").arg(scene_.name));
		showState();
		return;
	}
	changed(QString(), [&](SceneStep &s) {
		s.x = x;
		s.y = y;
		s.z = z;
		if (s.kind == SceneStep::Place)
			s.map = map;
	});
	buildForm();
}
