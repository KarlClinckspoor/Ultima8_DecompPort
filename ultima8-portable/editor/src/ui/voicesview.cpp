#include "ui/voicesview.h"

#include <QFile>
#include <QFileDialog>
#include <QCheckBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QSettings>
#include <QSplitter>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "data/language.h"
#include "ui/edits.h"
#include "ui/flowlayout.h"
#include "ui/names.h"
#include "ui/player.h"

enum { SpeakerColumn, FileColumn, CountColumn };
enum { SaysColumn, RecordedColumn, WhereColumn };
enum { LineRole = Qt::UserRole, PhraseRole, TextRole };	// numbers from 1 in all_ and in the file; the text a recording would be for

static QString shown(const QByteArray &text)
{
	return Language::fromCp437(text);
}

// The letters the game's fonts have, by code page 437; empty for text with others.
static QByteArray typed(const QString &text)
{
	static const QHash<QChar, char> codes = [] {
		QHash<QChar, char> out;
		for (int i = 255; i >= 0; i--)
			out.insert(Language::fromCp437(QByteArray(1, char(i)))[0], char(i));
		return out;
	}();
	QByteArray out;
	for (QChar c : text)
	{
		if (!codes.contains(c))
			return QByteArray();
		out += codes[c];
	}
	return out;
}

static QString seconds(const QByteArray &sound)
{
	return VoicesView::tr("%1 s").arg(double(Voices::samplesIn(sound)) / Voices::Rate, 0, 'f', 1);
}

// What one recording can be for: the text up to a sentence's end when it is too long for one.
static QByteArray fits(const QByteArray &text)
{
	if (text.size() <= Voices::MaxPhrase)
		return text;
	int end = -1;
	for (int i = 0; i + 1 < Voices::MaxPhrase; i++)
		if (text[i + 1] == ' ' && (text[i] == '.' || text[i] == '!' || text[i] == '?'))
			end = i + 2;
	if (end < 0)
		end = int(text.lastIndexOf(' ', Voices::MaxPhrase - 1)) + 1;
	return text.left(end > 0 ? end : int(Voices::MaxPhrase));
}

VoicesView::VoicesView(Editor *editor, QWidget *parent) : QWidget(parent), editor_(editor), player_(new Player(this))
{
	findSpeaker_ = new QLineEdit;
	findSpeaker_->setPlaceholderText(tr("Find: a name, a shape, or words said"));
	findSpeaker_->setClearButtonEnabled(true);
	things_ = new QCheckBox(tr("Things too"));
	things_->setToolTip(tr("Doors, signs and all else that says something; without it, the characters"));
	speakers_ = new QTreeWidget;
	speakers_->setHeaderLabels({tr("Who"), tr("File"), tr("Recorded")});
	speakers_->setRootIsDecorated(false);
	speakers_->setUniformRowHeights(true);
	speakers_->setAlternatingRowColors(true);
	speakers_->header()->setStretchLastSection(false);
	speakers_->header()->setSectionResizeMode(SpeakerColumn, QHeaderView::Stretch);
	speakers_->header()->setSectionResizeMode(FileColumn, QHeaderView::ResizeToContents);
	speakers_->header()->setSectionResizeMode(CountColumn, QHeaderView::ResizeToContents);
	auto *left = new QWidget;
	auto *l = new QVBoxLayout(left);
	l->setContentsMargins(0, 0, 0, 0);
	auto *leftBar = new QHBoxLayout;
	leftBar->addWidget(findSpeaker_, 1);
	leftBar->addWidget(things_);
	l->addLayout(leftBar);
	l->addWidget(speakers_, 1);

	title_ = new QLabel;
	title_->setWordWrap(true);
	findLine_ = new QLineEdit;
	findLine_->setPlaceholderText(tr("Find in what is said"));
	findLine_->setClearButtonEnabled(true);
	recorded_ = new QCheckBox(tr("Only what is recorded"));
	lines_ = new QTreeWidget;
	lines_->setHeaderLabels({tr("Says"), tr("Recorded"), tr("Where")});
	lines_->setAlternatingRowColors(true);
	lines_->setUniformRowHeights(true);
	lines_->header()->setStretchLastSection(false);
	lines_->header()->setSectionResizeMode(SaysColumn, QHeaderView::Stretch);
	lines_->header()->setSectionResizeMode(RecordedColumn, QHeaderView::ResizeToContents);
	lines_->header()->setSectionResizeMode(WhereColumn, QHeaderView::ResizeToContents);
	text_ = new QLineEdit;
	text_->setToolTip(tr("The recording is played when what is said begins with this. Shorten it to record a line in parts: "
		"what comes after it is looked up next."));
	about_ = new QLabel;
	about_->setWordWrap(true);
	about_->setMinimumHeight(2 * fontMetrics().height() + 4);
	about_->setAlignment(Qt::AlignTop | Qt::AlignLeft);
	play_ = new QPushButton(tr("&Play"));
	stop_ = new QPushButton(tr("S&top"));
	add_ = new QPushButton(tr("&Add from a WAV..."));
	save_ = new QPushButton(tr("Save as &WAV..."));
	remove_ = new QPushButton(tr("&Remove"));
	remove_->setToolTip(tr("Takes the recording out; the line is shown as text again"));
	code_ = new QPushButton(tr("Show in &Usecode"));
	even_ = new QCheckBox(tr("As loud as the game's"));
	even_->setToolTip(tr("Makes a new recording about as loud as those the game came with"));
	even_->setChecked(QSettings().value("voices/even", true).toBool());
	auto *right = new QWidget;
	auto *r = new QVBoxLayout(right);
	r->setContentsMargins(0, 0, 0, 0);
	r->addWidget(title_);
	auto *rightBar = new QHBoxLayout;
	rightBar->addWidget(findLine_, 1);
	rightBar->addWidget(recorded_);
	r->addLayout(rightBar);
	r->addWidget(lines_, 1);
	auto *form = new QFormLayout;
	form->addRow(tr("Recording &for:"), text_);
	r->addLayout(form);
	r->addWidget(about_);
	auto *buttons = new FlowLayout;
	for (QPushButton *b : {play_, stop_, add_, save_, remove_, code_})
		buttons->addWidget(b);
	buttons->addWidget(even_);
	r->addLayout(buttons);

	left->setMinimumWidth(180);
	auto *split = new QSplitter;
	split->setChildrenCollapsible(false);
	split->addWidget(left);
	split->addWidget(right);
	split->setStretchFactor(1, 1);
	split->setSizes({230, 800});
	auto *v = new QVBoxLayout(this);
	v->addWidget(split);

	connect(findSpeaker_, &QLineEdit::textChanged, this, &VoicesView::filterSpeakers);
	connect(things_, &QCheckBox::toggled, this, &VoicesView::filterSpeakers);
	connect(findLine_, &QLineEdit::textChanged, this, &VoicesView::filterLines);
	connect(recorded_, &QCheckBox::toggled, this, &VoicesView::filterLines);
	connect(even_, &QCheckBox::toggled, this, [](bool on) { QSettings().setValue("voices/even", on); });
	connect(speakers_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *row) {
		name_ = row ? row->text(FileColumn) : QString();
		fillLines();
	});
	connect(lines_, &QTreeWidget::currentItemChanged, this, &VoicesView::selected);
	connect(lines_, &QTreeWidget::itemDoubleClicked, this, [this] {
		if (play_->isEnabled())
			play_->click();
	});
	connect(text_, &QLineEdit::textChanged, this, &VoicesView::about);
	connect(play_, &QPushButton::clicked, this, [this] {
		const QVector<Voices::Phrase> all = phrases(name_);
		QByteArray sound;
		int rate = Voices::Rate;
		QString error;
		for (int i : chosen())
		{
			QByteArray part;
			if (!Voices::decode(all[i].sound, &part, &rate, &error))
			{
				about_->setText(error);
				return;
			}
			sound += part;
		}
		if (!sound.isEmpty() && !player_->play(Voices::writeWav(sound, rate), &error))
			about_->setText(error);
	});
	connect(stop_, &QPushButton::clicked, player_, &Player::stop);
	connect(add_, &QPushButton::clicked, this, [this] {
		const QString path = QFileDialog::getOpenFileName(this, tr("The Recording"), QSettings().value("voices/folder").toString(),
			tr("Recordings (*.wav *.WAV);;All files (*)"));
		if (path.isEmpty())
			return;
		QSettings().setValue("voices/folder", QFileInfo(path).path());
		if (!setRecording(name_, textNow(), path, even_->isChecked()))
			QMessageBox::warning(this, tr("Voices"), problem_);
	});
	connect(save_, &QPushButton::clicked, this, [this] {
		const QVector<int> which = chosen();
		if (which.isEmpty())
			return;
		const QString path = QFileDialog::getSaveFileName(this, tr("Save the Recording"),
			QDir(QSettings().value("voices/folder").toString()).filePath(QStringLiteral("%1-%2.wav").arg(name_).arg(which.first() + 1)),
			tr("Recordings (*.wav)"));
		if (path.isEmpty())
			return;
		QSettings().setValue("voices/folder", QFileInfo(path).path());
		if (!saveRecording(name_, phrases(name_)[which.first()].text, path))
			QMessageBox::warning(this, tr("Voices"), problem_);
	});
	connect(remove_, &QPushButton::clicked, this, [this] {
		QVector<QByteArray> texts;
		const QVector<Voices::Phrase> all = phrases(name_);
		for (int i : chosen())
			texts << all[i].text;
		removeRecordings(name_, texts);
	});
	connect(code_, &QPushButton::clicked, this, [this] {
		if (QTreeWidgetItem *row = lines_->currentItem())
			if (const int n = (row->parent() ? row->parent() : row)->data(0, LineRole).toInt())
				emit showUsecode(all_[n - 1].classId, all_[n - 1].offset);
	});
	connect(editor_, &Editor::voicesChanged, this, [this](const QString &name) {
		if (stale_)
			return;
		const QByteArray at = lines_->currentItem() ? (lines_->currentItem()->parent() ? lines_->currentItem()->parent()
			: lines_->currentItem())->data(0, TextRole).toByteArray() : QByteArray();
		const bool shownNow = name == name_;
		fillSpeakers();
		if (shownNow)
			showVoice(name, at);
	});
	selected();
}

void VoicesView::reload()
{
	stale_ = true;
	if (isVisible() || !editor_->world())
		refresh();
}

void VoicesView::showEvent(QShowEvent *e)
{
	refresh();
	QWidget::showEvent(e);
}

void VoicesView::refresh()
{
	if (!stale_)
		return;
	stale_ = false;
	player_->stop();
	all_.clear();
	who_.clear();
	const World *w = editor_->world();
	if (w)
	{
		all_ = Voices::lines(*w);
		auto speaker = [&](const QString &name) -> Speaker & {
			if (!who_.contains(name))
			{
				const int shape = Voices::shapeOf(name);
				Speaker s;
				s.called = shape == Voices::NoSpeaker ? tr("The Guardian") : Names::shapeName(shape);
				if (s.called.isEmpty())
					s.called = w->usecode().className(shape).toLower();
				if (!name.startsWith(QLatin1Char('E')))
					s.called += name[0] == QLatin1Char('F') ? tr(" (French)") : name[0] == QLatin1Char('G') ? tr(" (German)")
						: tr(" (language %1)").arg(name[0]);
				s.character = true;	// until it is known not to be one
				who_.insert(name, s);
			}
			return who_[name];
		};
		QHash<int, QStringList> people;
		for (int m : w->mapNumbers())
			for (const MapItem &i : w->map(m).items)
				if (!i.deleted && i.source == MapItem::Npc && i.parent < 0 && i.record > 0)
					if (const QString called = Names::itemName(*w, m, i); !people[i.shape].contains(called))
						people[i.shape] << called;
		for (int i = 0; i < all_.size(); i++)
			if (all_[i].shape >= 0)
			{
				Speaker &s = speaker(Voices::nameFor(all_[i].shape));
				s.lines << i;
				s.character = people.contains(all_[i].shape) || all_[i].shape == Voices::NoSpeaker;
			}
		for (const QString &name : w->voiceFiles())
			speaker(name).character = true;
		for (auto s = who_.begin(); s != who_.end(); ++s)
			if (QStringList called = people.value(Voices::shapeOf(s.key())); !called.isEmpty() && s.key().startsWith(QLatin1Char('E')))
			{
				called.sort(Qt::CaseInsensitive);
				s->called = called.size() > 4 ? tr("%1 and %2 more").arg(called.mid(0, 3).join(QStringLiteral(", "))).arg(called.size() - 3)
					: called.join(QStringLiteral(", "));
			}
		// What someone says who is only known in the game goes to the voices that have it.
		for (int i = 0; i < all_.size(); i++)
			if (all_[i].shape < 0)
				for (const QString &name : w->voiceFiles())
					if (name.startsWith(QLatin1Char('E')) && !Voices::hear(phrases(name), all_[i].text).phrases.isEmpty())
						who_[name].lines << i;
	}
	fillSpeakers();
}

QVector<Voices::Phrase> VoicesView::phrases(const QString &name) const
{
	QVector<Voices::Phrase> out;
	if (const World *w = editor_->world(); w && !w->voiceFile(name).isNull())
		Voices::read(w->voiceFile(name), &out, nullptr);
	return out;
}

void VoicesView::fillSpeakers()
{
	const QString was = name_;
	{
		const QSignalBlocker quiet(speakers_);
		speakers_->clear();
		// Those with recordings first, then by name.
		QVector<QPair<QPair<int, QString>, QString>> order;
		QHash<QString, int> count;
		for (auto s = who_.cbegin(); s != who_.cend(); ++s)
		{
			int n = 0;
			for (const Voices::Phrase &p : phrases(s.key()))
				n += p.recorded();
			count[s.key()] = n;
			order.append({{n ? 0 : 1, s->called.toLower()}, s.key()});
		}
		std::sort(order.begin(), order.end());
		for (const auto &o : order)
		{
			auto *row = new QTreeWidgetItem(speakers_);
			row->setText(SpeakerColumn, who_[o.second].called);
			row->setToolTip(SpeakerColumn, tr("%1: shape %2, %n line(s)", nullptr, int(who_[o.second].lines.size())).arg(who_[o.second].called)
				.arg(Voices::shapeOf(o.second)));
			row->setText(FileColumn, o.second);
			row->setText(CountColumn, count[o.second] ? QString::number(count[o.second]) : QString());
			row->setTextAlignment(CountColumn, Qt::AlignRight | Qt::AlignVCenter);
			if (o.second == was)
				speakers_->setCurrentItem(row);
		}
	}
	filterSpeakers();
	if (!speakers_->currentItem())
		speakers_->setCurrentItem(speakers_->topLevelItem(0));
	name_ = speakers_->currentItem() ? speakers_->currentItem()->text(FileColumn) : QString();
	fillLines();
}

void VoicesView::filterSpeakers()
{
	const QString want = findSpeaker_->text().trimmed();
	for (int i = 0; i < speakers_->topLevelItemCount(); i++)
	{
		QTreeWidgetItem *row = speakers_->topLevelItem(i);
		const Speaker &s = who_[row->text(FileColumn)];
		bool match = want.isEmpty() || s.called.contains(want, Qt::CaseInsensitive) || row->text(FileColumn).mid(1) == want
			|| row->text(FileColumn).compare(want, Qt::CaseInsensitive) == 0;
		for (int k = 0; k < s.lines.size() && !match && want.size() > 2; k++)
			match = shown(all_[s.lines[k]].text).contains(want, Qt::CaseInsensitive);
		row->setHidden(!match || (!s.character && !things_->isChecked()));
	}
}

void VoicesView::fillLines()
{
	{
		const QSignalBlocker quiet(lines_);
		lines_->clear();
		const Speaker s = who_.value(name_);
		const QVector<Voices::Phrase> all = phrases(name_);
		const World *w = editor_->world();
		int voiced = 0, lost = 0;
		QSet<int> used;
		QSet<QByteArray> seen;
		auto phraseRow = [&](QTreeWidgetItem *row, int i) {
			row->setText(SaysColumn, shown(all[i].text));
			row->setText(RecordedColumn, all[i].recorded() ? seconds(all[i].sound) : tr("no sound"));
			row->setData(0, PhraseRole, i + 1);
			row->setData(0, TextRole, all[i].text);
		};
		for (int n : s.lines)
		{
			const Voices::Line &l = all_[n];
			if (seen.contains(l.text))
				continue;
			seen.insert(l.text);
			const Voices::Heard h = Voices::hear(all, l.text);
			auto *row = new QTreeWidgetItem(lines_);
			row->setText(SaysColumn, shown(l.text) + (l.whole ? QString() : QStringLiteral("…")));
			row->setToolTip(SaysColumn, shown(l.text));
			row->setText(WhereColumn, QStringLiteral("%1 %2").arg(w->usecode().className(l.classId), l.routine));
			row->setData(0, LineRole, n + 1);
			row->setData(0, TextRole, l.text);
			double time = 0;
			for (int i : h.phrases)
			{
				used.insert(i);
				time += double(Voices::samplesIn(all[i].sound)) / Voices::Rate;
			}
			voiced += !h.phrases.isEmpty();
			if (!h.phrases.isEmpty())
				row->setText(RecordedColumn, h.lost.isEmpty() || !l.whole ? tr("%1 s").arg(time, 0, 'f', 1) : tr("in part"));
			if (h.phrases.size() > 1 || !h.lost.isEmpty())
			{
				for (int i : h.phrases)
					phraseRow(new QTreeWidgetItem(row), i);
				if (!h.lost.isEmpty())
				{
					lost += l.whole;
					auto *rest = new QTreeWidgetItem(row);
					rest->setText(SaysColumn, shown(h.lost));
					rest->setText(RecordedColumn, l.whole ? tr("lost") : QString());
					rest->setForeground(RecordedColumn, QColor(240, 110, 100));
					rest->setData(0, TextRole, h.lost);
					row->setForeground(RecordedColumn, QColor(240, 110, 100));
				}
				row->setExpanded(!h.lost.isEmpty());
			}
			else if (h.phrases.size() == 1)
				row->setData(0, PhraseRole, h.phrases.first() + 1);
		}
		for (int i = 0; i < all.size(); i++)
			if (!used.contains(i))
			{
				auto *row = new QTreeWidgetItem(lines_);
				phraseRow(row, i);
				row->setText(WhereColumn, name_.startsWith(QLatin1Char('E')) ? tr("not found") : QString());
				row->setToolTip(WhereColumn, tr("The editor finds nobody saying this: a line changed since, or put together while the game runs"));
			}
		QString text;
		if (!name_.isEmpty())
		{
			text = tr("<b>%1</b>, %2.").arg(s.called.toHtmlEscaped(), Voices::fileName(name_));
			if (w && w->voiceFile(name_).isNull())
				text += tr(" There is no such file yet: everything is shown as text. The first recording makes it, and the game finds it by itself.");
			else
				text += tr(" %1 of %2 lines are heard.").arg(voiced).arg(seen.size());
			if (lost)
				text += tr(" <b>Of %n the end is lost</b>: once a line begins with a recording, the game does not show the rest.", nullptr, lost);
			if (s.called.contains(QLatin1Char(',')) || s.called.contains(tr(" more")))
				text += tr(" All who have this shape have this voice.");
		}
		title_->setText(text);
	}
	filterLines();
	selected();
}

void VoicesView::filterLines()
{
	const QString want = findLine_->text().trimmed();
	for (int i = 0; i < lines_->topLevelItemCount(); i++)
	{
		QTreeWidgetItem *row = lines_->topLevelItem(i);
		row->setHidden((!want.isEmpty() && !row->text(SaysColumn).contains(want, Qt::CaseInsensitive)
			&& !row->text(WhereColumn).contains(want, Qt::CaseInsensitive))
			|| (recorded_->isChecked() && row->text(RecordedColumn).isEmpty()));
	}
}

QVector<int> VoicesView::chosen() const
{
	QVector<int> out;
	const QTreeWidgetItem *row = lines_->currentItem();
	if (!row)
		return out;
	if (const int n = row->data(0, PhraseRole).toInt())
		out << n - 1;
	for (int i = 0; i < row->childCount(); i++)
		if (const int n = row->child(i)->data(0, PhraseRole).toInt())
			out << n - 1;
	return out;
}

void VoicesView::selected()
{
	const QTreeWidgetItem *row = lines_->currentItem();
	QByteArray text;
	if (row)
	{
		text = row->data(0, TextRole).toByteArray();
		// A line with one or more recordings: its first, to give it another.
		const QVector<int> which = chosen();
		if (!which.isEmpty())
			text = phrases(name_)[which.first()].text;
	}
	text_->setText(shown(fits(text)));
	about();
}

QByteArray VoicesView::textNow() const
{
	return typed(text_->text());
}

void VoicesView::about()
{
	const QTreeWidgetItem *row = lines_->currentItem();
	const QVector<int> which = chosen();
	bool sound = false;
	const QVector<Voices::Phrase> all = phrases(name_);
	for (int i : which)
		sound |= all[i].recorded();
	play_->setEnabled(sound);
	save_->setEnabled(sound && which.size() == 1);
	remove_->setEnabled(!which.isEmpty());
	code_->setEnabled(row && (row->parent() ? row->parent() : row)->data(0, LineRole).toInt());
	const QByteArray text = textNow();
	QString why = text_->text().isEmpty() ? QString() : text.isEmpty() ? tr("The game's letters do not have one of these.") : Voices::whyNot(text);
	const int there = text.isEmpty() ? -1 : Voices::indexOf(all, text);
	add_->setText(there >= 0 && all[there].recorded() ? tr("Repl&ace from a WAV...") : tr("&Add from a WAV..."));
	add_->setEnabled(!name_.isEmpty() && !text.isEmpty() && why.isEmpty());
	if (why.isEmpty() && row && !text.isEmpty())
	{
		const QByteArray line = row->data(0, TextRole).toByteArray();
		const QByteArray said = Voices::Phrase{text, {}}.said();
		if (!line.startsWith(said) && there < 0)
			why = tr("The selected line does not begin with this, so it will not be heard there.");
		else if (const int n = (row->parent() ? row->parent() : row)->data(0, LineRole).toInt(); n && !all_[n - 1].whole && line.startsWith(said))
			why = tr("This line goes on with something made while the game runs (the Avatar's name, say). Once its beginning is "
				"heard the game does not show the rest, so it is better left as text.");
		else if (there < 0 && !line.mid(said.size()).trimmed().isEmpty())
			why = tr("This is the beginning of the line. Record what follows too: \"%1\". The game shows no text for it once "
				"the beginning is heard.").arg(shown(line.mid(said.size())).trimmed());
	}
	about_->setText(why);
}

bool VoicesView::fail(const QString &why)
{
	problem_ = why;
	return false;
}

bool VoicesView::setRecording(const QString &name, const QByteArray &text, const QString &wav, bool even)
{
	if (const QString why = Voices::whyNot(text); !why.isEmpty())
		return fail(why);
	QFile f(wav);
	if (!f.open(QIODevice::ReadOnly))
		return fail(tr("%1 could not be read: %2").arg(wav, f.errorString()));
	if (f.size() > 512 * 1024 * 1024)
		return fail(tr("%1 is too large.").arg(wav));
	QByteArray samples;
	QString why;
	if (!Voices::readWav(f.readAll(), even, &samples, &why))
		return fail(why);
	QVector<Voices::Phrase> all = phrases(name);
	const int there = Voices::indexOf(all, text);
	Voices::put(&all, {text, Voices::encode(samples)});
	const QString what = shown(text).trimmed();
	problem_.clear();
	editor_->editVoices(name, Voices::build(all), (there >= 0 && phrases(name)[there].recorded() ? tr("Replace the recording of \"%1\"")
		: tr("Record \"%1\"")).arg(what.size() > 30 ? what.left(29) + QStringLiteral("…") : what));
	return true;
}

bool VoicesView::removeRecordings(const QString &name, const QVector<QByteArray> &texts)
{
	QVector<Voices::Phrase> all = phrases(name);
	for (const QByteArray &t : texts)
		if (const int at = Voices::indexOf(all, t); at >= 0)
			all.remove(at);
	if (texts.isEmpty() || all.size() == phrases(name).size())
		return fail(tr("There is no such recording."));
	player_->stop();
	return editor_->editVoices(name, Voices::build(all), tr("Remove %n recording(s)", nullptr, int(texts.size())));
}

bool VoicesView::saveRecording(const QString &name, const QByteArray &text, const QString &wav)
{
	const QVector<Voices::Phrase> all = phrases(name);
	const int at = Voices::indexOf(all, text);
	QByteArray samples;
	int rate = 0;
	QString why;
	if (at < 0)
		return fail(tr("There is no such recording."));
	if (!Voices::decode(all[at].sound, &samples, &rate, &why))
		return fail(why);
	const QByteArray bytes = Voices::writeWav(samples, rate);
	QSaveFile f(wav);
	if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit())
		return fail(tr("%1 could not be written: %2").arg(wav, f.errorString()));
	return true;
}

void VoicesView::showVoice(const QString &name, const QByteArray &said)
{
	refresh();
	for (int i = 0; i < speakers_->topLevelItemCount(); i++)
		if (QTreeWidgetItem *row = speakers_->topLevelItem(i); row->text(FileColumn) == name)
		{
			if (row->isHidden())
			{
				findSpeaker_->clear();
				things_->setChecked(true);
			}
			speakers_->setCurrentItem(row);
			speakers_->scrollToItem(row);
		}
	if (said.isEmpty() || name_ != name)
		return;
	findLine_->clear();
	recorded_->setChecked(false);
	for (QTreeWidgetItemIterator i(lines_); *i; ++i)
		if (Voices::Phrase{(*i)->data(0, TextRole).toByteArray(), {}}.said() == Voices::Phrase{said, {}}.said())
		{
			lines_->setCurrentItem(*i);
			lines_->scrollToItem(*i);
			return;
		}
}

void VoicesView::resizeEvent(QResizeEvent *e)
{
	QWidget::resizeEvent(e);
	// In a narrow window what is said has the room; where, the button below shows.
	lines_->setColumnHidden(WhereColumn, width() < 700);
	speakers_->setColumnHidden(FileColumn, width() < 700);
}
