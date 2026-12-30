#include "ui/usecodeview.h"

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QPushButton>
#include <QSpinBox>
#include <QHBoxLayout>
#include <QStackedWidget>
#include <QToolButton>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QScrollBar>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTimer>
#include <QTreeWidget>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>

#include <algorithm>

#include "data/disasm.h"
#include "data/ucode.h"
#include "data/uclink.h"
#include "data/world.h"
#include "ui/edits.h"
#include "ui/codetext.h"
#include "ui/flagsview.h"
#include "ui/livelink.h"
#include "ui/names.h"
#include "ui/usecodegraph.h"
#include "ui/usecodesource.h"

enum { ClassRole = Qt::UserRole, MapRole, ItemRole, OffsetRole };

QString UsecodeView::classRole(const World &world, int classId)
{
	if (classId >= UsecodeEggClassBase)
		return QObject::tr("usecode egg type %1").arg(classId - UsecodeEggClassBase);
	if (classId >= NpcClassBase)
		return QObject::tr("NPC %1's own class").arg(classId - NpcClassBase);
	const QString name = Names::shapeName(classId);
	return QObject::tr("the class of shape %1%2, %3").arg(classId)
		.arg(name.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(name), familyName(world.shapes().type(classId).family));
}

UsecodeView::UsecodeView(QWidget *parent) : QWidget(parent)
{
	find_ = new QLineEdit;
	find_->setPlaceholderText(tr("Class number or name"));
	find_->setClearButtonEnabled(true);
	connect(find_, &QLineEdit::textChanged, this, &UsecodeView::filter);
	classes_ = new QTreeWidget;
	classes_->setColumnCount(4);
	classes_->setHeaderLabels({tr("Class"), tr("Name"), tr("Events"), tr("Items")});
	classes_->setRootIsDecorated(false);
	classes_->setUniformRowHeights(true);
	classes_->setAlternatingRowColors(true);
	classes_->header()->setSectionResizeMode(2, QHeaderView::Stretch);
	classes_->setToolTip(tr("Every class with code. Items: how many items on the maps run it"));
	connect(classes_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *it) {
		if (it && it->data(0, ClassRole).toInt() != class_)
			showClass(it->data(0, ClassRole).toInt());
	});
	auto *left = new QWidget;
	auto *lv = new QVBoxLayout(left);
	lv->setContentsMargins(0, 0, 0, 0);
	lv->addWidget(find_);
	lv->addWidget(classes_, 1);
	auto *add = new QPushButton(tr("New Class..."));
	add->setToolTip(tr("Usecode for a shape, a character or a usecode egg that has none"));
	lv->addWidget(add);
	connect(add, &QPushButton::clicked, this, [this] { askNewClass(world_ && class_ >= 0 && !world_->usecode().hasClass(class_) ? class_ : -1); });

	title_ = new QLabel;
	title_->setWordWrap(true);
	title_->setTextFormat(Qt::RichText);
	title_->setTextInteractionFlags(Qt::TextBrowserInteraction);
	connect(title_, &QLabel::linkActivated, this, [this](const QString &link) { openLink(QUrl(link)); });
	listing_ = new QTextBrowser;
	listing_->setOpenLinks(false);
	listing_->setLineWrapMode(QTextEdit::NoWrap);
	QFont mono(QStringLiteral("monospace"));
	mono.setStyleHint(QFont::TypeWriter);
	listing_->setFont(mono);
	connect(listing_, &QTextBrowser::anchorClicked, this, &UsecodeView::openLink);
	graph_ = new UsecodeGraph;
	connect(graph_, &UsecodeGraph::openClass, this, [this](int c, int off) { showClass(c, -1, off); });
	connect(graph_, &UsecodeGraph::showFlag, this, &UsecodeView::showFlag);
	stack_ = new QStackedWidget;
	stack_->addWidget(listing_);
	stack_->addWidget(graph_);
	source_ = new UsecodeSource;
	stack_->addWidget(source_);
	graphButton_ = new QToolButton;
	graphButton_->setText(tr("Graph"));
	graphButton_->setCheckable(true);
	graphButton_->setToolTip(tr("Show the routine as a graph of blocks joined by its branches"));
	connect(graphButton_, &QToolButton::toggled, this, &UsecodeView::setGraphMode);
	sourceButton_ = new QToolButton;
	sourceButton_->setText(tr("Source"));
	sourceButton_->setCheckable(true);
	sourceButton_->setToolTip(tr("Show the class as C-like text, to read and to change"));
	connect(sourceButton_, &QToolButton::toggled, this, &UsecodeView::setSourceMode);
	routines_ = new QComboBox;
	routines_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
	routines_->setToolTip(tr("The class's routines: its events and those it calls"));
	connect(routines_, &QComboBox::activated, this, [this](int index) {
		const int head = routines_->itemData(index).toInt();
		if (head >= 0 && head < lines_.size())
			goTo(-1, lines_[head].at);
	});

	items_ = new QTreeWidget;
	items_->setObjectName(QStringLiteral("users"));
	items_->setColumnCount(3);
	items_->setHeaderLabels({tr("Item"), tr("Map"), tr("Position")});
	items_->setRootIsDecorated(false);
	items_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	items_->setToolTip(tr("The items on the maps that run this class; double-click to show one"));
	connect(items_, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *it) {
		emit goToItem(it->data(0, MapRole).toInt(), it->data(0, ItemRole).toInt());
	});
	callers_ = new QTreeWidget;
	callers_->setColumnCount(2);
	callers_->setHeaderLabels({tr("Class"), tr("Routine")});
	callers_->setRootIsDecorated(false);
	callers_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
	callers_->setToolTip(tr("Other classes that call or spawn this one's routines; double-click to go there"));
	connect(callers_, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *it) {
		showClass(it->data(0, ClassRole).toInt(), -1, it->data(0, OffsetRole).toInt());
	});
	refs_ = new QTabWidget;
	refs_->addTab(items_, tr("Items"));
	refs_->addTab(callers_, tr("Called from"));
	scripts_ = new ScriptsView;
	refs_->addTab(scripts_, tr("Running"));
	refs_->setTabToolTip(2, tr("The scripts of the running game"));
	ScriptsView::Words words;
	words.name = [this](int c) { return played_ ? played_->className(c) : QString(); };
	words.line = [this](int c, int offset) { return placeText(c, offset); };
	words.whose = [this](int item) { return whose_ ? whose_(item) : QString::number(item); };
	words.values = [this](const StoppedScript &s, int frame) {
		const StoppedScript::Frame &at = s.frames[frame];
		const UcPlaces::Routine *r = placesOf(at.classId).routineAt(at.offset);
		QVector<StoppedScript::Value> all = r ? s.values(frame, r->variables) : QVector<StoppedScript::Value>();
		all += s.itemFields();
		std::vector<Ucode::Instruction> code;
		const QByteArray bytes = played_ && r ? played_->code(at.classId) : QByteArray();
		Ucode::decode(bytes, &code, nullptr);
		QSet<QPair<int, int>> flags;
		for (const Ucode::Instruction &i : code)
			if (r && i.at >= r->start && i.at < r->end && (i.op == 0x4e || i.op == 0x4f) && i.at + 3 < bytes.size())
			{
				const int bit = uint8_t(bytes[i.at + 1]) | uint8_t(bytes[i.at + 2]) << 8, width = uint8_t(bytes[i.at + 3]);
				if (flags.contains({bit, width}))
					continue;
				flags.insert({bit, width});
				StoppedScript::Value v = s.flag(bit, width);
				v.type = FlagsView::flagName(bit, width);
				all << v;
			}
		return all;
	};
	words.point = [this](int id) {
		for (const Break &b : std::as_const(breaks_))
			if (b.id == id)
				return b.variable.kind == DebugPlace::None ? b.set.watch : b.where;
		return tr("a variable whose call ends here");
	};
	scripts_->setWords(words);
	connect(scripts_, &ScriptsView::pauseAsked, this, [this] {
		scripts_->say(tr("The game stops at the next line of usecode it runs."));
		live_->pauseScripts();
	});
	connect(scripts_, &ScriptsView::continueAsked, this, [this] {
		scripts_->setStepping(false);
		live_->resumeScripts();
	});
	connect(scripts_, &ScriptsView::stepAsked, this, &UsecodeView::step);
	connect(scripts_, &ScriptsView::frameChosen, this, &UsecodeView::showStopped);
	breakList_ = new QTreeWidget;
	breakList_->setColumnCount(4);
	breakList_->setHeaderLabels({tr("Stop in"), tr("At"), tr("Only if"), tr("Then")});
	breakList_->setRootIsDecorated(false);
	breakList_->header()->resizeSection(0, 220);
	breakList_->header()->resizeSection(1, 420);
	breakList_->header()->resizeSection(2, 200);
	breakList_->setToolTip(tr("Where the running game stops. Double-click a line's to show it; Delete takes one away; unticked, it waits"));
	connect(breakList_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *it, int column) {
		const int at = breakList_->indexOfTopLevelItem(it);
		if (listingBreaks_ || column || at < 0 || at >= breaks_.size())
			return;
		breaks_[at].on = it->checkState(0) == Qt::Checked;
		// Not from inside the signal: the row is made anew.
		QTimer::singleShot(0, this, &UsecodeView::breaksChanged);
	});
	connect(breakList_, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *it) {
		const Break b = breaks_.value(breakList_->indexOfTopLevelItem(it));
		if (b.kind == BreakDialog::Line)
			showPlace(b.classId, b.offset);
		else
			editBreak();
	});
	auto *drop = new QShortcut(QKeySequence(Qt::Key_Delete), breakList_);
	drop->setContext(Qt::WidgetShortcut);
	connect(drop, &QShortcut::activated, this, [this] {
		if (const int at = breakList_->indexOfTopLevelItem(breakList_->currentItem()); at >= 0)
		{
			breaks_.removeAt(at);
			breaksChanged();
		}
	});
	breakTab_ = new QWidget;
	auto *more = new QToolButton;
	more->setText(tr("Add"));
	more->setPopupMode(QToolButton::InstantPopup);
	more->setToolTip(tr("Stop at something else than a line of the source"));
	auto *kinds = new QMenu(more);
	kinds->addAction(tr("When a Script of an &Item Begins..."), this, [this] { askBreak(BreakDialog::Item); });
	kinds->addAction(tr("When an &Event Is Sent..."), this, [this] { askBreak(BreakDialog::Event); });
	kinds->addAction(tr("When a Game &Function Is Called..."), this, [this] { askBreak(BreakDialog::Function); });
	kinds->addAction(tr("When a &Flag or a Field of an Item Changes..."), this, [this] { askBreak(BreakDialog::Watch); });
	more->setMenu(kinds);
	auto *change = new QToolButton;
	change->setText(tr("Condition..."));
	change->setToolTip(tr("When the chosen breakpoint counts, and whether it stops the game or only writes values down"));
	connect(change, &QToolButton::clicked, this, &UsecodeView::editBreak);
	auto *breakBar = new QHBoxLayout;
	breakBar->addWidget(more);
	breakBar->addWidget(change);
	breakBar->addStretch(1);
	auto *breakBox = new QVBoxLayout(breakTab_);
	breakBox->setContentsMargins(0, 0, 0, 0);
	breakBox->addLayout(breakBar);
	breakBox->addWidget(breakList_, 1);
	refs_->addTab(breakTab_, tr("Breakpoints"));

	auto goes = [this](QTreeWidget *list) {
		list->setRootIsDecorated(false);
		list->setUniformRowHeights(true);
		connect(list, &QTreeWidget::itemActivated, this, [this](QTreeWidgetItem *it) {
			if (it->data(0, ClassRole).isValid())
				showPlace(it->data(0, ClassRole).toInt(), it->data(0, OffsetRole).toInt());
		});
	};
	log_ = new QTreeWidget;
	log_->setHeaderLabels({tr("Values"), tr("Class"), tr("Line"), tr("For")});
	log_->header()->resizeSection(0, 360);
	log_->header()->resizeSection(1, 150);
	log_->header()->resizeSection(2, 380);
	log_->setToolTip(tr("What the breakpoints that do not stop wrote down. Double-click a line to show its source"));
	goes(log_);
	auto *logTab = new QWidget;
	auto *clear = new QToolButton;
	clear->setText(tr("Clear"));
	auto *logBox = new QVBoxLayout(logTab);
	logBox->setContentsMargins(0, 0, 0, 0);
	logBox->addWidget(clear);
	logBox->addWidget(log_, 1);
	const int logAt = refs_->addTab(logTab, tr("Log"));
	connect(clear, &QToolButton::clicked, this, [this, logAt] {
		log_->clear();
		refs_->setTabText(logAt, tr("Log"));
	});
	history_ = new QTreeWidget;
	history_->setHeaderLabels({tr("Class"), tr("Line"), tr("Script")});
	history_->header()->resizeSection(0, 170);
	history_->header()->resizeSection(1, 560);
	history_->setToolTip(tr("The lines run before the game stopped, the last one first. Script is the game's number for it. Double-click to show one"));
	goes(history_);
	refs_->addTab(history_, tr("History"));
	connect(refs_, &QTabWidget::currentChanged, this, [this] {
		if (historyStale_ && refs_->currentWidget() == history_)
			showHistory();
	});
	connect(scripts_, &ScriptsView::changeAsked, this, &UsecodeView::setValue);
	connect(scripts_, &ScriptsView::watchAsked, this, &UsecodeView::watch);
	connect(scripts_, &ScriptsView::itemAsked, this, [this](int item) {
		BreakDialog::Answer a;
		a.number = item;
		addBreak(BreakDialog::Item, a);
		refs_->setCurrentWidget(breakTab_);
	});
	breakAction_ = new QAction(tr("&Breakpoint at the Cursor's Line"), this);
	breakAction_->setShortcut(QKeySequence(Qt::Key_F9));
	connect(breakAction_, &QAction::triggered, this, [this] {
		if (isVisible() && sourceButton_->isChecked())
			toggleBreak(source_->text()->textCursor().blockNumber() + 1);
		else
			scripts_->say(tr("Open a class in Source and put the cursor on a line: the game stops there."));
	});
	source_->text()->setToolTip(QString());
	connect(source_->text(), &CodeText::marginClicked, this, &UsecodeView::toggleBreak);
	connect(scripts_, &ScriptsView::showPlace, this, [this](int c, int offset) { showPlace(c, offset - 1); });
	connect(source_, &UsecodeSource::typed, this, &UsecodeView::showMarks);

	auto *right = new QSplitter(Qt::Vertical);
	auto *top = new QWidget;
	auto *tv = new QVBoxLayout(top);
	tv->setContentsMargins(0, 0, 0, 0);
	auto *bar = new QHBoxLayout;
	bar->addWidget(title_, 1);
	bar->addWidget(routines_);
	bar->addWidget(graphButton_);
	bar->addWidget(sourceButton_);
	tv->addLayout(bar);
	tv->addWidget(stack_, 1);
	right->addWidget(top);
	right->addWidget(refs_);
	right->setStretchFactor(0, 3);
	right->setStretchFactor(1, 1);

	auto *split = new QSplitter;
	split->addWidget(left);
	split->addWidget(right);
	split->setStretchFactor(1, 1);
	split->setSizes({300, 900});
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(4, 4, 4, 4);
	v->addWidget(split);
}

void UsecodeView::setWorld(const World *world)
{
	world_ = world;
	class_ = -1;
	places_.clear();
	placesHere_.clear();
	moveBreaks();
	source_->showClass(-1);
	usersStale_ = true;
	findUsers();
	fillClasses();
	listing_->clear();
	title_->clear();
	items_->clear();
	callers_->clear();
	lines_.clear();
	routines_->clear();
}

void UsecodeView::setEditor(Editor *editor)
{
	editor_ = editor;
	source_->setEditor(editor);
}

bool UsecodeView::sourceChanged() const
{
	return source_->changed();
}

void UsecodeView::usecodeChanged()
{
	const int shown = class_;
	const int routine = routines_->currentIndex();
	places_.clear();	// the names in the text may be others
	placesHere_.clear();
	moveBreaks();
	source_->usecodeChanged();
	{
		const QSignalBlocker hold(classes_);
		fillClasses();
	}
	class_ = -1;
	if (shown < 0)
		return;
	showClass(shown);
	if (routine >= 0 && routine < routines_->count() && !sourceButton_->isChecked())
	{
		const int head = routines_->itemData(routine).toInt();
		if (head >= 0 && head < lines_.size())
			goTo(-1, lines_[head].at);
	}
}

bool UsecodeView::leaveSource()
{
	if (!source_->changed())
		return true;
	const auto answer = QMessageBox::question(this, tr("U8 Editor"),
		tr("The text of class %1 was changed and not applied. Apply it first?").arg(source_->currentClass()),
		QMessageBox::Apply | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Apply);
	if (answer == QMessageBox::Discard)
	{
		source_->revert();
		return true;
	}
	return answer == QMessageBox::Apply && source_->apply();
}

void UsecodeView::setSourceMode(bool source)
{
	if (sourceButton_->isChecked() != source)
	{
		sourceButton_->setChecked(source);	// comes back here
		return;
	}
	graphButton_->setEnabled(!source);
	if (!source)
	{
		setGraphMode(graphButton_->isChecked());
		return;
	}
	if (source_->currentClass() != class_)
		source_->showClass(class_);
	stack_->setCurrentWidget(source_);
	showMarks();
	const int head = routines_->currentIndex() >= 0 ? routines_->currentData().toInt() : -1;
	if (head >= 0 && head < lines_.size() && !source_->changed())
		source_->goToRoutine(lines_[head].at);
}

void UsecodeView::setGraphMode(bool graph)
{
	if (graphButton_->isChecked() != graph)
	{
		graphButton_->setChecked(graph);	// comes back here
		return;
	}
	if (sourceButton_->isChecked())
		return;
	stack_->setCurrentWidget(graph ? static_cast<QWidget *>(graph_) : listing_);
	if (graph && routines_->currentIndex() >= 0)
	{
		const int head = routines_->currentData().toInt();
		graph_->showRoutine(world_, class_, lines_, head);
	}
}

void UsecodeView::goTo(int event, int offset)
{
	int head = -1;
	if (offset >= 0)
		head = Ucode::routineHead(lines_, offset);
	else
		for (int k = 0; k < lines_.size() && head < 0; k++)
			if (lines_[k].kind == Ucode::Line::Head && (event < 0 || lines_[k].event == event))
				head = k;
	if (head >= 0)
	{
		const int index = routines_->findData(head);
		if (index >= 0)
			routines_->setCurrentIndex(index);
	}
	if (offset >= 0)
		listing_->scrollToAnchor(QStringLiteral("o%1").arg(offset));
	else if (event >= 0)
		listing_->scrollToAnchor(QStringLiteral("e%1").arg(event));
	else
		listing_->moveCursor(QTextCursor::Start);
	if (sourceButton_->isChecked())
	{
		if (head >= 0 && (event >= 0 || offset >= 0))
			source_->goToRoutine(lines_[head].at);
	}
	else if (graphButton_->isChecked() && head >= 0)
		graph_->showRoutine(world_, class_, lines_, head, offset);
}

void UsecodeView::findUsers()
{
	if (!usersStale_)
		return;
	usersStale_ = false;
	users_.clear();
	if (!world_)
		return;
	for (int m : world_->mapNumbers())
	{
		const auto &items = world_->map(m).items;
		for (size_t i = 0; i < items.size(); i++)
			if (!items[i].deleted)
				users_[world_->classOf(items[i])].append({m, int(i)});
	}
}

void UsecodeView::fillClasses()
{
	classes_->clear();
	if (!world_)
		return;
	const Usecode &u = world_->usecode();
	QList<QTreeWidgetItem *> rows;
	for (int k = 0; k < u.classCount(); k++)
	{
		if (!u.hasClass(k))
			continue;
		QStringList events;
		for (int e = 0; e < Ucode::EventCount; e++)
			if (u.eventOffset(k, e))
				events << (Ucode::eventName(e).isEmpty() ? QString::number(e) : Ucode::eventName(e));
		auto *row = new QTreeWidgetItem({QString::number(k), u.className(k), events.join(QStringLiteral(", ")),
			users_.value(k).isEmpty() ? QString() : QString::number(users_.value(k).size())});
		row->setData(0, ClassRole, k);
		row->setToolTip(1, classRole(*world_, k));
		row->setTextAlignment(0, Qt::AlignRight | Qt::AlignVCenter);
		row->setTextAlignment(3, Qt::AlignRight | Qt::AlignVCenter);
		rows << row;
	}
	classes_->addTopLevelItems(rows);
	for (int c : {0, 1, 3})
		classes_->resizeColumnToContents(c);
	filter(find_->text());
}

void UsecodeView::filter(const QString &text)
{
	const QString t = text.trimmed();
	bool number = false;
	const int n = t.toInt(&number, 0);
	for (int i = 0; i < classes_->topLevelItemCount(); i++)
	{
		QTreeWidgetItem *row = classes_->topLevelItem(i);
		const bool show = t.isEmpty() || (number ? row->data(0, ClassRole).toInt() == n
			: row->text(1).contains(t, Qt::CaseInsensitive) || row->text(2).contains(t, Qt::CaseInsensitive));
		row->setHidden(!show);
	}
}

static QString esc(const QString &s)
{
	return s.toHtmlEscaped();
}

void UsecodeView::showClass(int classId, int event, int offset)
{
	if (!world_)
		return;
	if (classId != source_->currentClass() && !leaveSource())
	{
		selectRow(source_->currentClass());
		return;
	}
	const Usecode &u = world_->usecode();
	if (usersStale_)
	{
		findUsers();
		class_ = -1;	// the item list is made again
	}
	if (classId != class_)
	{
		class_ = classId;
		if (source_->currentClass() != classId)
			source_->showClass(sourceButton_->isChecked() ? classId : -1);
		QVector<Ucode::Line> lines;
		QString error;
		QString html = QStringLiteral("<html><body style='white-space:pre'>");
		if (u.hasClass(classId) && !Ucode::disassemble(u, classId, &lines, &error))
			html += esc(error);
		lines_ = lines;
		routines_->clear();
		for (int k = 0; k < lines.size(); k++)
			if (lines[k].kind == Ucode::Line::Head)
				routines_->addItem(lines[k].event >= 0
					? tr("%1 (event %2)").arg(Ucode::eventName(lines[k].event).isEmpty() ? tr("never sent") : Ucode::eventName(lines[k].event)).arg(lines[k].event)
					: routineTitle(classId, lines[k].at), k);
		for (const Ucode::Line &l : lines)
		{
			if (l.kind == Ucode::Line::Head)
			{
				const QString what = l.event >= 0
					? tr("event %1: %2").arg(l.event).arg(Ucode::eventName(l.event).isEmpty() ? tr("(never sent)") : Ucode::eventName(l.event))
					: routineTitle(classId, l.at);
				html += QStringLiteral("<a name='o%1'></a>%2<b style='color:#e8c860'>%3</b>\n")
					.arg(l.at).arg(l.event >= 0 ? QStringLiteral("<a name='e%1'></a>").arg(l.event) : QString(), esc(what));
				continue;
			}
			QString text = QStringLiteral("<a name='o%1'></a><span style='color:#7a8492'>%2</span>  %3")
				.arg(l.at).arg(l.at, 4, 16, QLatin1Char('0')).arg(esc(l.op).leftJustified(21, QLatin1Char(' ')) + QLatin1Char(' '));
			if (!l.args.isEmpty())
				text += esc(l.args) + QLatin1Char(' ');
			if (l.jump >= 0)
				text += QStringLiteral("<a href='go:%1'>%2</a> ").arg(l.jump).arg(l.jump, 4, 16, QLatin1Char('0'));
			if (l.callClass >= 0)
				text += QStringLiteral("<a href='class:%1:%2'>%3:%4</a> ").arg(l.callClass).arg(l.callOffset)
					.arg(l.callClass).arg(l.callOffset, 4, 16, QLatin1Char('0'))
					+ (world_->ucNotes().routineName(l.callClass, l.callOffset).isEmpty() ? QString()
						: esc(world_->ucNotes().routineName(l.callClass, l.callOffset)) + QLatin1Char(' '));
			if (l.flagBit >= 0)
				text += QStringLiteral("<a href='flag:%1'>%2</a> ").arg(l.flagBit).arg(tr("(flag)"));
			if (!l.note.isEmpty())
				text += QStringLiteral("<span style='color:%1'>%2</span>")
					.arg(l.op.contains(QLatin1String("string")) ? QStringLiteral("#8fd18f") : QStringLiteral("#8fb8ff"), esc(l.note));
			html += text + QLatin1Char('\n');
		}
		html += QStringLiteral("</body></html>");
		listing_->setHtml(html);

		QStringList events;
		for (int e = 0; e < Ucode::EventCount; e++)
			if (u.eventOffset(classId, e))
				events << QStringLiteral("<a href='event:%1'>%2</a>").arg(e)
					.arg(Ucode::eventName(e).isEmpty() ? QString::number(e) : Ucode::eventName(e));
		const QString name = u.className(classId);
		title_->setText(QStringLiteral("<b>%1</b> &mdash; %2<br>%3")
			.arg(esc(name.isEmpty() ? tr("class %1").arg(classId) : QStringLiteral("%1 (%2)").arg(name).arg(classId)),
				esc(classRole(*world_, classId)),
				!u.hasClass(classId) && classId > 0 && classId < u.classCount() ? tr("It has no code. <a href='new:%1'>Give it a class...</a>").arg(classId)
				: events.isEmpty() ? tr("No events.") : tr("Events: %1").arg(events.join(QStringLiteral(", ")))));

		items_->clear();
		QList<QTreeWidgetItem *> rows;
		const auto users = users_.value(classId);
		for (int k = 0; k < users.size() && k < 2000; k++)
		{
			const int m = users[k].first, i = users[k].second;
			const MapItem &it = world_->map(m).items[i];
			if (it.deleted)
				continue;
			const MapData &d = world_->map(m);
			const MapItem &r = d.items[d.root(i)];
			auto *row = new QTreeWidgetItem({Names::itemName(*world_, m, it), Names::mapShort(m),
				QStringLiteral("%1, %2, %3").arg(r.x).arg(r.y).arg(r.z)});
			row->setData(0, MapRole, m);
			row->setData(0, ItemRole, i);
			row->setToolTip(0, Names::itemTooltip(*world_, m, i));
			rows << row;
		}
		items_->addTopLevelItems(rows);
		refs_->setTabText(0, tr("Items (%1)").arg(users.size()));

		callers_->clear();
		const auto calls = Ucode::callers(u, classId);
		for (const auto &c : calls)
		{
			const QString n = u.className(c.first);
			auto *row = new QTreeWidgetItem({n.isEmpty() ? QString::number(c.first) : QStringLiteral("%1 (%2)").arg(n).arg(c.first),
				u.routineAt(c.first, c.second)});
			row->setData(0, ClassRole, c.first);
			row->setData(0, OffsetRole, c.second);
			callers_->addTopLevelItem(row);
		}
		refs_->setTabText(1, tr("Called from (%1)").arg(calls.size()));

		selectRow(classId);
	}
	goTo(event, offset);
	showMarks();
}

void UsecodeView::forgetPlayed()
{
	played_ = nullptr;
	places_.clear();
	setRunning({}, nullptr);
}

const UcPlaces &UsecodeView::placesOf(int classId)
{
	auto it = places_.find(classId);
	if (it == places_.end())
		it = places_.insert(classId, played_ && world_ ? UcPlaces(*played_, classId, asPlayed(classId) ? world_->ucNotes() : UcNotes(), &FlagsView::flagName)
			: UcPlaces());
	return *it;
}

bool UsecodeView::asPlayed(int classId) const
{
	return played_ && world_ && classId >= 0 && played_->hasClass(classId) && world_->usecode().hasClass(classId)
		&& world_->usecode().record(classId) == played_->record(classId);
}

void UsecodeView::setRunning(const QVector<ScriptsView::Script> &scripts, const Usecode *played)
{
	if (played != played_)
	{
		places_.clear();
		played_ = played;
		breaksChanged();
	}
	scripts_->setScripts(scripts, played);
	refs_->setTabText(2, scripts.isEmpty() ? tr("Running") : tr("Running (%1)").arg(scripts.size()));
	showMarks();
}

void UsecodeView::showMarks()
{
	QHash<int, int> marks;
	const StoppedScript *s = live_ ? live_->stopped() : nullptr;
	// A text being typed in, or a class changed since the game was started, has other lines.
	if (sourceButton_->isChecked() && source_->currentClass() == class_ && asPlayed(class_) && !source_->changed())
		for (const ScriptsView::Script &one : scripts_->scripts())
			if (one.classId == class_ && !(s && s->pid == one.pid))
				if (const int line = placesOf(class_).lineOf(one.offset - 1))
					marks[line] |= CodeText::Waits;
	if (sourceButton_->isChecked() && source_->currentClass() == class_ && !source_->changed())
		for (const Break &b : std::as_const(breaks_))
			if (b.kind == BreakDialog::Line && b.classId == class_)
				marks[placesHere(class_).lineOf(b.offset)] |= b.on && (!played_ || asPlayed(class_)) ? CodeText::Break : CodeText::BreakIdle;
	const int frame = scripts_->frame();
	if (s && frame >= 0 && s->frames[frame].classId == class_ && sourceButton_->isChecked() && asPlayed(class_) && !source_->changed())
		marks[placesOf(class_).lineOf(s->frames[frame].offset - (frame > 0))] |= frame ? CodeText::Called : CodeText::Stopped;
	source_->text()->setMarks(marks);
}

const UcPlaces &UsecodeView::placesHere(int classId)
{
	auto it = placesHere_.find(classId);
	if (it == placesHere_.end())
		it = placesHere_.insert(classId, world_ ? UcPlaces(world_->usecode(), classId, world_->ucNotes(), &FlagsView::flagName) : UcPlaces());
	return *it;
}

void UsecodeView::setLive(LiveLink *live)
{
	live_ = live;
	connect(live, &LiveLink::stoppedChanged, this, [this] {
		if (!live_->stopped() && scripts_->stepping())
		{
			// Most steps are over at once.
			QTimer::singleShot(150, this, [this] {
				if (live_->stopped() || !live_->connected())
					return;
				scripts_->setStopped(nullptr);
				showMarks();
			});
			return;
		}
		scripts_->setStopped(live_->stopped());
		if (live_->stopped())
		{
			scripts_->setStepping(false);
			historyStale_ = true;
			if (refs_->currentWidget() == history_)
				showHistory();
			else
				refs_->setCurrentWidget(scripts_);
			emit stopped();
			showStopped();
		}
		else
			showMarks();
	});
	connect(live, &LiveLink::ended, this, [this] {
		scripts_->setStepping(false);
		scripts_->setStopped(nullptr);
		const auto calls = [](const Break &b) { return b.variable.kind != DebugPlace::None; };
		breaks_.erase(std::remove_if(breaks_.begin(), breaks_.end(), calls), breaks_.end());
		breaksChanged();
	});
	connect(live, &LiveLink::refused, this, [this](const QString &why) {
		scripts_->showVariables();
		scripts_->say(why);
	});
	connect(live, &LiveLink::logged, this, &UsecodeView::logged);
	connect(live, &LiveLink::pointEnded, this, [this](int id) {
		for (int k = 0; k < breaks_.size(); k++)
			if (breaks_[k].id == id)
			{
				scripts_->say(tr("%1 is no longer watched: its call has ended.").arg(breaks_[k].where));
				breaks_.removeAt(k);
				return breaksChanged();
			}
	});
}

bool UsecodeView::lookAt(int classId, int offset)
{
	if (source_->changed())
		return false;
	showPlace(classId, offset);
	return true;
}

void UsecodeView::showStopped()
{
	const StoppedScript *s = live_ ? live_->stopped() : nullptr;
	const int frame = scripts_->frame();
	if (s && frame >= 0)
		lookAt(s->frames[frame].classId, s->frames[frame].offset - (frame > 0));
	showMarks();
}

void UsecodeView::step(int how)
{
	const StoppedScript *s = live_ ? live_->stopped() : nullptr;
	if (!s)
		return;		// the step before is not over: F10 held down
	const StoppedScript::Frame at = s->frames[0];
	const QPair<int, int> line = placesOf(at.classId).range(at.offset);
	scripts_->setStepping(true);
	if (how == ScriptsView::Out)
		live_->stepScript("out", 0, 0);
	else
		live_->stepScript(how == ScriptsView::Into ? "into" : "over", line.first, line.second);
}

bool UsecodeView::toggleBreak(int line)
{
	auto no = [&](const QString &why) {
		refs_->setCurrentWidget(scripts_);
		scripts_->say(why);
		return false;
	};
	if (class_ < 0 || source_->currentClass() != class_)
		return false;
	if (source_->changed())
		return no(tr("Apply what was typed first: until then its lines have no code to stop at."));
	const UcPlaces &p = placesHere(class_);
	const int offset = p.offsetOf(line);
	if (offset < 0)
		return no(tr("That line and those after it in its routine have no code to stop at."));
	for (int k = 0; k < breaks_.size(); k++)
		if (breaks_[k].kind == BreakDialog::Line && breaks_[k].classId == class_ && breaks_[k].offset == offset)
		{
			breaks_.removeAt(k);
			breaksChanged();
			return true;
		}
	Break b;
	b.id = ++lastBreak_;
	b.classId = class_;
	b.offset = offset;
	for (b.routine = 0; b.routine < p.routines().size() && p.routineAt(offset) != &p.routines()[b.routine];)
		b.routine++;
	b.line = p.lineOf(offset) - p.routineAt(offset)->first;
	b.text = p.text(p.lineOf(offset)).trimmed();
	b.record = world_->usecode().record(class_);
	breaks_ << b;
	breaksChanged();
	return true;
}

void UsecodeView::clearBreaks()
{
	breaks_.clear();
	breaksChanged();
}

void UsecodeView::moveBreaks()
{
	for (int k = int(breaks_.size()) - 1; k >= 0; k--)
	{
		Break &b = breaks_[k];
		if (b.kind != BreakDialog::Line)
			continue;
		const QByteArray now = world_ && world_->usecode().hasClass(b.classId) ? world_->usecode().record(b.classId) : QByteArray();
		if (now == b.record)
			continue;
		const UcPlaces &p = placesHere(b.classId);
		int best = 0;
		if (b.routine < p.routines().size())
		{
			const UcPlaces::Routine &r = p.routines()[b.routine];
			for (int line = r.first; line < r.last; line++)
				if (p.text(line).trimmed() == b.text && p.lineOf(p.offsetOf(line)) == line
					&& (!best || qAbs(line - r.first - b.line) < qAbs(best - r.first - b.line)))
					best = line;
			b.line = best - r.first;
		}
		if (!best)
		{
			breaks_.removeAt(k);
			continue;
		}
		b.offset = p.offsetOf(best);
		b.record = now;
	}
	breaksChanged();
}

const UcPlaces::Routine *UsecodeView::routineOf(const Break &b)
{
	return b.kind == BreakDialog::Line ? placesHere(b.classId).routineAt(b.offset) : nullptr;
}

QList<QByteArray> UsecodeView::linesOf(const Break &b, QString *why)
{
	QList<QByteArray> out;
	const UcPlaces::Routine *r = routineOf(b);
	switch (b.kind)
	{
	case BreakDialog::Line: out << QStringLiteral("point at %1 %2").arg(b.classId).arg(b.offset).toLatin1(); break;
	case BreakDialog::Item: out << "point item " + QByteArray::number(b.set.number); break;
	case BreakDialog::Event: out << "point event " + QByteArray::number(b.set.number); break;
	case BreakDialog::Function: out << "point call " + QByteArray::number(b.set.number); break;
	case BreakDialog::Watch:
	{
		const DebugPlace p = b.variable.kind != DebugPlace::None ? b.variable : DebugPlace::parse(b.set.watch, nullptr, why);
		if (p.kind == DebugPlace::None)
			return {};
		if (p.kind == DebugPlace::Item && !p.a)
		{
			*why = tr("Say which item: item[300].%1.").arg(DebugPlace::fields()[p.b]);
			return {};
		}
		out << "point watch " + QByteArray::number(b.bp) + ' ' + p.line();
		break;
	}
	}
	QByteArray when;
	QList<QByteArray> log;
	QStringList names;
	// A watched variable's condition is on its own call's variables.
	if (b.variable.kind != DebugPlace::None && played_)
		r = placesOf(b.classId).routineAt(b.offset);
	if (!DebugPoint::condition(b.set.when, r, &when, why) || !DebugPoint::list(b.set.log, r, &log, &names, why))
		return {};
	if (!when.isEmpty())
		out << "when " + when;
	if (b.set.count > 0)
		out << "count " + QByteArray::number(b.set.count);
	if (b.set.quiet)
	{
		for (const QByteArray &one : std::as_const(log))
			out << "log " + one;
		out << "quiet";
	}
	out << "arm";		// last: it counts from here on
	return out;
}

QString UsecodeView::titleOf(const Break &b)
{
	switch (b.kind)
	{
	case BreakDialog::Item: return tr("Scripts for %1").arg(whose_ ? whose_(b.set.number) : QString::number(b.set.number));
	case BreakDialog::Event: return tr("Event %1").arg(Ucode::eventName(b.set.number));
	case BreakDialog::Function: return tr("Function %1").arg(Ucode::intrinsic(b.set.number) ? QString::fromLatin1(Ucode::intrinsic(b.set.number)->name) : QString());
	case BreakDialog::Watch: return tr("Change of %1").arg(b.variable.kind != DebugPlace::None ? b.where : b.set.watch);
	case BreakDialog::Line: break;
	}
	const QString name = world_ ? world_->usecode().className(b.classId) : QString();
	return name.isEmpty() ? QString::number(b.classId) : QStringLiteral("%1 (%2)").arg(name).arg(b.classId);
}

QString UsecodeView::placeText(int classId, int offset)
{
	const UcPlaces &p = placesOf(classId);
	const int line = p.lineOf(offset - 1);
	const UcPlaces::Routine *r = p.routineAt(offset - 1);
	return line && r ? tr("%1, line %2: %3").arg(r->name).arg(line).arg(p.text(line).trimmed()) : QStringLiteral("%1").arg(offset, 4, 16, QLatin1Char('0'));
}

void UsecodeView::breaksChanged()
{
	LiveLink::Points tell;
	const int chosen = breakList_->indexOfTopLevelItem(breakList_->currentItem());
	listingBreaks_ = true;
	breakList_->clear();
	for (const Break &b : std::as_const(breaks_))
	{
		QString at, why;
		const bool idle = b.kind == BreakDialog::Line && played_ && !asPlayed(b.classId);
		if (b.kind == BreakDialog::Line)
		{
			const UcPlaces &p = placesHere(b.classId);
			const UcPlaces::Routine *r = p.routineAt(b.offset);
			at = tr("%1, line %2: %3").arg(r ? r->name : QString()).arg(p.lineOf(b.offset)).arg(b.text)
				+ (idle ? tr(" (not in the running game: the class was changed since it started)") : QString());
		}
		const QList<QByteArray> lines = linesOf(b, &why);
		if (lines.isEmpty())		// a variable of the condition is gone from the source
			at += QStringLiteral(" (%1)").arg(why);
		QString when = b.set.when;
		if (b.set.count > 0)
			when += (when.isEmpty() ? QString() : QStringLiteral("; ")) + tr("time number %1").arg(b.set.count);
		auto *row = new QTreeWidgetItem({titleOf(b), at, when, !b.set.quiet ? tr("stop") : b.set.log.isEmpty() ? tr("write it down") : tr("write down %1").arg(b.set.log)});
		// A stopped script's variable is watched from now to the end of its call: it cannot be begun again later.
		if (b.variable.kind == DebugPlace::None)
			row->setCheckState(0, b.on ? Qt::Checked : Qt::Unchecked);
		breakList_->addTopLevelItem(row);
		if (!idle && b.on && !lines.isEmpty())
			tell.insert(b.id, lines);
	}
	breakList_->setCurrentItem(breakList_->topLevelItem(chosen));
	listingBreaks_ = false;
	const int tab = refs_->indexOf(breakTab_);
	refs_->setTabText(tab, breaks_.isEmpty() ? tr("Breakpoints") : tr("Breakpoints (%1)").arg(breaks_.size()));
	if (live_)
		live_->setPoints(tell);
	showMarks();
}

QString UsecodeView::addBreak(BreakDialog::Kind kind, const BreakDialog::Answer &set)
{
	Break b;
	b.kind = kind;
	b.set = set;
	QString why;
	if (linesOf(b, &why).isEmpty())
		return why;
	b.id = ++lastBreak_;
	breaks_ << b;
	breaksChanged();
	return QString();
}

QString UsecodeView::changeBreak(int index, const BreakDialog::Answer &set)
{
	if (index < 0 || index >= breaks_.size())
		return QString();
	Break b = breaks_[index];
	const StoppedScript *s = live_ ? live_->stopped() : nullptr;
	if (b.variable.kind != DebugPlace::None && !(s && s->pid == b.pid))
		return tr("A script's variable can be watched another way only while that script is stopped.");
	b.set = set;
	QString why;
	if (linesOf(b, &why).isEmpty())
		return why;
	breaks_[index] = b;
	breaksChanged();
	return QString();
}

void UsecodeView::askBreak(BreakDialog::Kind kind)
{
	const QString titles[] = {QString(), tr("Stop at the first line of every script that begins for one item or character."),
		tr("Stop at the first line of every script that answers an event, whatever class it is of."),
		tr("Stop where any script calls one of the game's functions."),
		tr("Stop when a global flag or a field of an item has another value.")};
	BreakDialog::Answer now;
	now.number = kind == BreakDialog::Item ? 1 : 0;
	// The dialog's OK is the adding: what is wrong is said in it.
	BreakDialog dialog(kind, titles[kind], now, [this, kind](const BreakDialog::Answer &a) { return addBreak(kind, a); }, this);
	dialog.exec();
}

void UsecodeView::editBreak()
{
	const int at = breakList_->indexOfTopLevelItem(breakList_->currentItem());
	if (at < 0)
		return;
	const Break b = breaks_[at];
	const BreakDialog::Kind kind = b.variable.kind != DebugPlace::None ? BreakDialog::Line : b.kind;
	const QString title = b.kind == BreakDialog::Line ? titleOf(b) + QStringLiteral(": ") + b.text : titleOf(b);
	BreakDialog dialog(kind, title, b.set, [this, id = b.id](const BreakDialog::Answer &a) {
		for (int k = 0; k < breaks_.size(); k++)
			if (breaks_[k].id == id)
				return changeBreak(k, a);
		return tr("The breakpoint is gone.");
	}, this);
	dialog.exec();
}

void UsecodeView::watch(const StoppedScript::Value &v)
{
	const StoppedScript *s = live_ ? live_->stopped() : nullptr;
	const int frame = scripts_->frame();
	if (!s || frame < 0)
		return;
	Break b;
	b.kind = BreakDialog::Watch;
	if (v.place.local())
	{
		const StoppedScript::Frame &at = s->frames[frame];
		b.variable = v.place;
		b.bp = at.bp;
		b.pid = s->pid;
		b.classId = at.classId;
		b.offset = at.offset;
		const UcPlaces::Routine *r = placesOf(at.classId).routineAt(at.offset);
		b.where = tr("%1 in %2's %3").arg(v.name, played_ ? played_->className(at.classId) : QString::number(at.classId), r ? r->name : QString());
	}
	else
		b.set.watch = v.place.kind == DebugPlace::Item ? QStringLiteral("item[%1].%2").arg(s->item).arg(DebugPlace::fields()[v.place.b]) : v.name;
	b.id = ++lastBreak_;
	breaks_ << b;
	breaksChanged();
	scripts_->say(tr("The game stops when %1 changes.").arg(b.variable.kind != DebugPlace::None ? b.where : b.set.watch));
}

void UsecodeView::setValue(const StoppedScript::Value &v, const QString &text)
{
	const StoppedScript *s = live_ ? live_->stopped() : nullptr;
	const int frame = scripts_->frame();
	QByteArray value;
	QString why;
	if (s && frame >= 0 && DebugPoint::value(text, v.place, &value, &why))
		return live_->setValue(s->frames[frame].bp, v.place, value);
	// Not from inside the list's own signal.
	QTimer::singleShot(0, this, [this, why] {
		scripts_->showVariables();
		if (!why.isEmpty())
			scripts_->say(why);
	});
}

void UsecodeView::logged(int point, const LiveLink::Script &where, const QStringList &values)
{
	enum { MostKept = 5000 };
	QStringList text;
	for (const Break &b : std::as_const(breaks_))
		if (b.id == point)
		{
			const QStringList names = b.set.log.split(QLatin1Char(','));
			for (int k = 0; k < values.size() && k < names.size(); k++)
				text << QStringLiteral("%1 = %2").arg(names[k].trimmed(), values[k]);
			if (text.isEmpty())
				text << titleOf(b);
		}
	if (text.isEmpty())
		return;		// told before the port heard that it was taken away
	auto *row = new QTreeWidgetItem({text.join(QStringLiteral(", ")), QStringLiteral("%1 (%2)").arg(played_ ? played_->className(where.classId) : QString()).arg(where.classId),
		placeText(where.classId, where.offset + 1), whose_ ? whose_(where.item) : QString::number(where.item)});
	row->setData(0, ClassRole, where.classId);
	row->setData(0, OffsetRole, where.offset);
	const QScrollBar *bar = log_->verticalScrollBar();
	const bool atEnd = bar->value() == bar->maximum();
	log_->addTopLevelItem(row);
	if (log_->topLevelItemCount() > MostKept)
		delete log_->takeTopLevelItem(0);
	if (atEnd)
		log_->scrollToBottom();
	refs_->setTabText(refs_->indexOf(log_->parentWidget()), tr("Log (%1)").arg(log_->topLevelItemCount()));
}

void UsecodeView::showHistory()
{
	historyStale_ = false;
	history_->clear();
	if (!live_)
		return;
	const QVector<LiveLink::Ran> &ran = live_->ran();
	QList<QTreeWidgetItem *> rows;
	int was[4] = {-1, -1, -1, -1};
	for (int k = int(ran.size()) - 1; k >= 0; k--)
	{
		// The instructions of one line are one row.
		const LiveLink::Ran &r = ran[k];
		const int line = placesOf(r.classId).lineOf(r.offset), now[4] = {r.classId, line ? line : -1 - r.offset, r.pid, r.bp};
		if (std::equal(now, now + 4, was))
			continue;
		std::copy(now, now + 4, was);
		const QString name = played_ ? played_->className(r.classId) : QString();
		auto *row = new QTreeWidgetItem({QStringLiteral("%1 (%2)").arg(name).arg(r.classId), placeText(r.classId, r.offset + 1), QString::number(r.pid)});
		row->setData(0, ClassRole, r.classId);
		row->setData(0, OffsetRole, r.offset);
		rows << row;
	}
	history_->addTopLevelItems(rows);
}

void UsecodeView::showPlace(int classId, int offset)
{
	showClass(classId, -1, offset);
	if (class_ != classId)
		return;		// typing not applied was kept
	setSourceMode(true);
	if (asPlayed(classId) && !source_->changed())
		source_->goToLine(placesOf(classId).lineOf(offset));
}

bool UsecodeView::addClass(int classId, const QString &name, int event, QString *error)
{
	if (!world_ || !editor_ || !leaveSource())
		return false;
	const QByteArray file = Uclink::newClass(world_->usecode(), classId, name.trimmed().toUpper(), event, error);
	if (file.isEmpty() || !editor_->editUsecode(classId, file, tr("New class %1 (%2)").arg(name.trimmed().toUpper()).arg(classId)))
		return false;
	showClass(classId, event);
	setSourceMode(true);
	return true;
}

void UsecodeView::askNewClass(int classId)
{
	if (!world_)
		return;
	const Usecode &u = world_->usecode();
	QDialog dialog(this);
	dialog.setWindowTitle(tr("New Class"));
	auto *f = new QFormLayout(&dialog);
	auto *number = new QSpinBox;
	number->setRange(1, u.classCount() - 1);
	auto *role = new QLabel;
	role->setWordWrap(true);
	role->setMinimumWidth(320);
	auto *name = new QLineEdit;
	name->setMaxLength(8);
	auto *event = new QComboBox;
	for (int e = 0; e < Ucode::EventCount; e++)
		if (!Ucode::eventName(e).isEmpty())
			event->addItem(Ucode::eventName(e), e);
	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	f->addRow(tr("Class"), number);
	f->addRow(role);
	f->addRow(tr("Name"), name);
	f->addRow(tr("First event"), event);
	f->addRow(buttons);
	number->setToolTip(tr("A shape's class has the shape's number; a character's is %1 more than its own, a usecode egg's %2 more than its quality")
		.arg(NpcClassBase).arg(UsecodeEggClassBase));
	event->setToolTip(tr("What it answers first. More are added in its source, a routine each"));
	auto look = [&] {
		const int c = number->value();
		const bool has = u.hasClass(c);
		role->setText(has ? tr("This is %1. It has code already: %2.").arg(classRole(*world_, c), u.className(c)) : tr("This is %1.").arg(classRole(*world_, c)));
		buttons->button(QDialogButtonBox::Ok)->setEnabled(!has);
		if (!name->isModified())
			name->setText(!u.className(c).isEmpty() ? u.className(c) : c >= UsecodeEggClassBase ? QStringLiteral("EGG%1").arg(c - UsecodeEggClassBase)
				: c >= NpcClassBase ? QStringLiteral("NPC%1").arg(c - NpcClassBase) : QStringLiteral("SHAPE%1").arg(c));
		event->setCurrentIndex(event->findData(c >= UsecodeEggClassBase ? 7 : 1));
	};
	connect(number, &QSpinBox::valueChanged, &dialog, look);
	if (classId < 0)
		for (classId = 1; classId + 1 < u.classCount() && u.hasClass(classId); )
			classId++;
	number->setValue(classId);
	look();
	connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
	connect(buttons, &QDialogButtonBox::accepted, &dialog, [&] {
		QString error;
		const int c = number->value();
		if (addClass(c, name->text(), event->currentData().toInt(), &error))
			dialog.accept();
		else if (!error.isEmpty())
			QMessageBox::warning(&dialog, tr("New Class"), error);
	});
	dialog.exec();
}

QString UsecodeView::routineTitle(int classId, int start) const
{
	const QString name = world_->ucNotes().routineName(classId, start);
	const QString place = tr("routine %1").arg(start, 4, 16, QLatin1Char('0'));
	return name.isEmpty() ? place : QStringLiteral("%1: %2").arg(place, name);
}

void UsecodeView::selectRow(int classId)
{
	for (int i = 0; i < classes_->topLevelItemCount(); i++)
		if (classes_->topLevelItem(i)->data(0, ClassRole).toInt() == classId)
		{
			const QSignalBlocker hold(classes_);
			classes_->setCurrentItem(classes_->topLevelItem(i));
			classes_->scrollToItem(classes_->topLevelItem(i));
		}
}

void UsecodeView::openLink(const QUrl &url)
{
	const QString s = url.toString();
	const QStringList parts = s.split(QLatin1Char(':'));
	if (parts.size() >= 2 && parts[0] == QLatin1String("new"))
		askNewClass(parts[1].toInt());
	else if (parts.size() >= 2 && parts[0] == QLatin1String("go"))
		goTo(-1, parts[1].toInt());
	else if (parts.size() >= 3 && parts[0] == QLatin1String("class"))
		showClass(parts[1].toInt(), -1, parts[2].toInt());
	else if (parts.size() >= 2 && parts[0] == QLatin1String("event"))
		goTo(parts[1].toInt(), -1);
	else if (parts.size() >= 2 && parts[0] == QLatin1String("flag"))
		emit showFlag(parts[1].toInt());
}
