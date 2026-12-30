#include "data/scene.h"

#include <QJsonArray>
#include <QObject>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <memory>

#include "data/language.h"
#include "data/ucasm.h"
#include "data/uccomp.h"
#include "data/ucdecomp.h"
#include "data/ucgen.h"
#include "data/uclink.h"
#include "data/ucparse.h"
#include "data/ucode.h"
#include "data/usecode.h"
#include "data/world.h"

namespace
{

const char *const kinds[SceneStep::KindCount] = {"walk", "place", "turn", "animate", "say", "wait", "cameraTo", "cameraOn",
	"fadeOut", "fadeIn", "music", "sound", "setFlag", "code"};

// The routines a scene uses, each put in only when it does. Their first argument is the item they run
// for, or 0. Process types: 1 is any script, 0x205 what a character does with nothing else to do, 0xf0
// its animations.
const char waitRoutine[] =
	"routine wait {\n"
	"    int arg_6;\n"
	"    long local_4;\n"
	"    set_process_info(1, 0);\n"
	"    local_4 = getCurrentTimerTick() + (long)arg_6;\n"
	"    while (getCurrentTimerTick() < local_4) {\n"
	"        suspend();\n"
	"    }\n"
	"}\n";
const char walkRoutine[] =
	"routine walk {\n"
	"    long arg_6;\n"
	"    int arg_10, arg_12, arg_14, arg_16;\n"
	"    set_process_info(1, *arg_6);\n"
	"    await Npc::pathfind(arg_6, arg_10, arg_12, arg_14, 5);\n"
	"    if (arg_16) {\n"
	"        Npc::teleport(arg_6, arg_10, arg_12, arg_14, Npc::getMap(arg_6));\n"
	"    }\n"
	"    await Npc::doAnim(arg_6, 2, Npc::getDir(arg_6), 0x2710, 0);\n"
	"}\n";
// The shorter way round, an eighth at a time.
const char turnRoutine[] =
	"routine turn {\n"
	"    long arg_6;\n"
	"    int arg_10, local_2;\n"
	"    set_process_info(1, *arg_6);\n"
	"    local_2 = Npc::getDir(arg_6);\n"
	"    while (local_2 != arg_10) {\n"
	"        if ((arg_10 - local_2 + 8) % 8 <= 4) {\n"
	"            local_2 = (local_2 + 1) % 8;\n"
	"        } else {\n"
	"            local_2 = (local_2 + 7) % 8;\n"
	"        }\n"
	"        await Npc::doAnim(arg_6, 2, local_2, 0x2710, 0);\n"
	"        await spawn CLASS::wait(0, 4);\n"
	"    }\n"
	"}\n";
const char animateRoutine[] =
	"routine animate {\n"
	"    long arg_6;\n"
	"    int arg_10, arg_12;\n"
	"    set_process_info(1, *arg_6);\n"
	"    while (arg_12 > 0) {\n"
	"        await Npc::doAnim(arg_6, arg_10, Npc::getDir(arg_6), 0x2710, 0);\n"
	"        arg_12 = arg_12 - 1;\n"
	"    }\n"
	"}\n";
const char lookRoutine[] =
	"routine look_at {\n"
	"    int arg_6, arg_8, arg_10, arg_12;\n"
	"    set_process_info(1, 0);\n"
	"    await Camera::scrollTo(arg_6, arg_8, arg_10, arg_12);\n"
	"}\n";

// The speech font has the characters of code page 437 below 128, and what the text uses above.
QHash<QChar, uint8_t> &letters()
{
	static QHash<QChar, uint8_t> table = [] {
		QHash<QChar, uint8_t> t;
		for (int b = 128; b < 256; b++)
			t.insert(Language::fromCp437(QByteArray(1, char(b))).at(0), uint8_t(b));
		return t;
	}();
	return table;
}

QByteArray saidBytes(QString text, QString *error)
{
	text = text.normalized(QString::NormalizationForm_C);
	text.replace(QRegularExpression(QStringLiteral("\\s*\\n\\s*")), QStringLiteral(" "));
	return Language::encode(text.trimmed(), letters(), false, error);
}

QChar letterOf(uint8_t byte)
{
	for (auto it = letters().cbegin(); it != letters().cend(); ++it)
		if (it.value() == byte)
			return it.key();
	return Language::fromCp437(QByteArray(1, char(byte))).at(0);
}

QString quoted(const QString &text)
{
	return Ucasm::quoted(saidBytes(text, nullptr));
}

// Where the class is called or spawned from other classes: the offsets in it.
QSet<int> calledAt(const Usecode &u, int classId)
{
	QSet<int> out;
	std::vector<Ucode::Instruction> ins;
	for (int k = 0; k < u.classCount(); k++)
	{
		const QByteArray code = k != classId && u.hasClass(k) ? u.code(k) : QByteArray();
		if (code.isEmpty() || !Ucode::decode(code, &ins, nullptr))
			continue;
		auto word = [&](int at) { return int(uint8_t(code[at])) | int(uint8_t(code[at + 1])) << 8; };
		for (const Ucode::Instruction &i : ins)
			if (i.op == 0x11 || i.op == 0x57 || i.op == 0x58)
			{
				const int at = i.at + (i.op == 0x57 ? 3 : 1);
				if (word(at) == classId)
					out.insert(word(at + 2));
			}
	}
	return out;
}

bool fail(QString *error, const QString &why)
{
	if (error)
		*error = why;
	return false;
}

}

bool SceneStep::operator==(const SceneStep &o) const
{
	// What the kind has no use for does not count, and is not kept.
	return kind == o.kind && (!hasWho(kind) || who == o.who) && (!hasPlace(kind) || (x == o.x && y == o.y && z == o.z))
		&& (kind != Place || map == o.map) && a == o.a && b == o.b && (!canWait(kind) || wait == o.wait) && text == o.text
		&& (!hasWho(kind) || by == o.by);
}

bool Scene::operator==(const Scene &o) const
{
	return classId == o.classId && name == o.name && onceFlag == o.onceFlag && ifFlag == o.ifFlag && ifValue == o.ifValue && routine == o.routine
		&& steps == o.steps;
}

QJsonObject Scene::toJson() const
{
	QJsonObject o;
	o["name"] = name;
	if (onceFlag >= 0)
		o["onceFlag"] = onceFlag;
	if (ifFlag >= 0)
	{
		o["ifFlag"] = ifFlag;
		o["ifValue"] = ifValue;
	}
	QJsonArray list;
	for (const SceneStep &s : steps)
	{
		QJsonObject j;
		j["do"] = Scenes::kindName(s.kind);
		if (SceneStep::hasWho(s.kind))
			j["who"] = s.who;
		if (SceneStep::hasPlace(s.kind))
			j["at"] = QJsonArray{s.x, s.y, s.z};
		if (s.kind == SceneStep::Place)
			j["map"] = s.map;
		if (s.a)
			j["a"] = s.a;
		if (s.b)
			j["b"] = s.b;
		if (!s.wait && SceneStep::canWait(s.kind))
			j["wait"] = false;
		if (!s.text.isEmpty())
			j["text"] = s.text;
		list.append(j);
	}
	o["steps"] = list;
	return o;
}

Scene Scene::fromJson(int classId, const QJsonObject &o)
{
	Scene out;
	out.classId = classId;
	out.name = o["name"].toString();
	out.onceFlag = o["onceFlag"].toInt(-1);
	out.ifFlag = o["ifFlag"].toInt(-1);
	out.ifValue = o["ifValue"].toInt(1);
	for (const QJsonValue v : o["steps"].toArray())
	{
		const QJsonObject j = v.toObject();
		SceneStep s;
		const QString what = j["do"].toString();
		int k = 0;
		while (k < SceneStep::KindCount && what != QLatin1String(kinds[k]))
			k++;
		if (k == SceneStep::KindCount)
			continue;
		s.kind = SceneStep::Kind(k);
		s.who = j["who"].toInt(1);
		const QJsonArray at = j["at"].toArray();
		s.x = at.at(0).toInt();
		s.y = at.at(1).toInt();
		s.z = at.at(2).toInt();
		s.map = j["map"].toInt();
		s.a = j["a"].toInt();
		s.b = j["b"].toInt();
		s.wait = j["wait"].toBool(true);
		s.text = j["text"].toString();
		out.steps.append(s);
	}
	return out;
}

QString Scene::source(QVector<int> *lines) const
{
	QStringList t;
	const QString self = QString::number(classId);
	bool waits = false, walks = false, turns = false, animates = false, looks = false;
	QSet<int> actors;
	bool camera = false, still = false;
	for (const SceneStep &s : steps)
	{
		if (SceneStep::hasWho(s.kind) && s.kind != SceneStep::CameraOn && s.kind != SceneStep::Say)
			actors.insert(s.who);
		waits |= s.kind == SceneStep::Wait || s.kind == SceneStep::Turn;
		walks |= s.kind == SceneStep::Walk;
		turns |= s.kind == SceneStep::Turn;
		animates |= s.kind == SceneStep::Animate;
		looks |= s.kind == SceneStep::CameraTo || s.kind == SceneStep::CameraOn;
		camera |= s.kind == SceneStep::CameraTo || s.kind == SceneStep::CameraOn;
	}
	looks |= camera;
	t << QStringLiteral("class %1 %2").arg(self, name) << QString();
	auto add = [&](const QString &line) { t << QStringLiteral("    ") + line; };
	t << QStringLiteral("routine hatch {");
	add("long arg_6;");
	add("set_process_info(0x210, *arg_6);");
	add("exclusive();");
	if (ifFlag >= 0)
		t << QStringLiteral("    if (flag[%1] != %2) {").arg(ifFlag).arg(ifValue ? 1 : 0) << "        return;" << "    }";
	if (onceFlag >= 0)
	{
		t << QStringLiteral("    if (flag[%1]) {").arg(onceFlag) << "        return;" << "    }";
		add(QStringLiteral("flag[%1] = 1;").arg(onceFlag));
	}
	// No longer the egg's: it goes on when the egg's area, or its map, is left.
	add("set_process_info(1, 0);");
	add("setAvatarInStasis(1);");
	QList<int> cast = actors.values();
	std::sort(cast.begin(), cast.end());
	for (int n : cast)
	{
		if (n != 1)
			add(QStringLiteral("resetRef(%1, 0x205);").arg(n));
		add(QStringLiteral("resetRef(%1, 0xf0);").arg(n));
		still |= n == 1;
	}
	if (still)
		add("await Npc::doAnim(&(1), 2, Npc::getDir(&(1)), 0x2710, 0);");
	if (lines)
		lines->clear();
	for (const SceneStep &s : steps)
	{
		if (lines)
			lines->append(int(t.size()) + 1);
		const QString who = QStringLiteral("&(%1)").arg(s.who);
		// Started and left to go on, or waited for.
		const QString start = s.wait ? QStringLiteral("await spawn ") : QStringLiteral("temp = spawn ");
		switch (s.kind)
		{
		case SceneStep::Walk:
			add(QStringLiteral("%1%2::walk(%3, %4, %5, %6, %7);").arg(start, self, who).arg(s.x).arg(s.y).arg(s.z).arg(s.b ? 1 : 0));
			break;
		case SceneStep::Place:
			add(QStringLiteral("Npc::teleport(%1, %2, %3, %4, %5);").arg(who).arg(s.x).arg(s.y).arg(s.z).arg(s.map));
			break;
		case SceneStep::Turn:
			add(QStringLiteral("%1%2::turn(%3, %4);").arg(start, self, who, s.a >= 0 ? QString::number(s.a & 7)
				: QStringLiteral("Item::getDirToItem(%1, %2)").arg(who).arg(s.b)));
			break;
		case SceneStep::Animate:
			add(QStringLiteral("%1%2::animate(%3, %4, %5);").arg(start, self, who).arg(s.a).arg(std::max(1, s.b)));
			break;
		case SceneStep::Say:
			add(QStringLiteral("%1Item::bark(%2, (ptr)%3);").arg(s.wait ? QStringLiteral("await ") : QStringLiteral("temp = "), who, quoted(s.text)));
			break;
		case SceneStep::Wait:
			add(QStringLiteral("await spawn %1::wait(0, %2);").arg(self).arg(s.a * 6));
			break;
		case SceneStep::CameraTo:
			add("Camera::setCenterOn(0);");
			add(QStringLiteral("%1%2::look_at(0, %3, %4, %5, %6);").arg(start, self).arg(s.x).arg(s.y).arg(s.z).arg(std::max(1, s.a * 3)));
			break;
		case SceneStep::CameraOn:
			add("Camera::setCenterOn(0);");
			add(QStringLiteral("await spawn %1::look_at(0, Item::getX(%2), Item::getY(%2), Item::getZ(%2) + 20, %3);").arg(self, who)
				.arg(std::max(1, s.a * 3)));
			add(QStringLiteral("Camera::setCenterOn(%1);").arg(s.who));
			break;
		case SceneStep::FadeOut:
			add(s.a ? "await FadeToWhite();" : "await FadeToBlack();");
			break;
		case SceneStep::FadeIn:
			add(s.a ? "await FadeFromWhite();" : "await FadeFromBlack();");
			break;
		case SceneStep::Music:
			add(QStringLiteral("playMusic(%1);").arg(s.a));
			break;
		case SceneStep::Sound:
			add(QStringLiteral("playSFX(%1);").arg(s.a));
			break;
		case SceneStep::SetFlag:
			add(QStringLiteral("flag[%1] = %2;").arg(s.a).arg(s.b ? 1 : 0));
			break;
		case SceneStep::Code:
			for (const QString &l : s.text.split(QLatin1Char('\n')))
				add(l);
			break;
		case SceneStep::KindCount:
			break;
		}
	}
	if (lines)
		lines->append(int(t.size()) + 1);
	if (camera)
		add("Camera::setCenterOn(1);");
	add("setAvatarInStasis(0);");
	t << "}" << QString();
	auto routine = [&](bool used, const char *text) {
		if (used)
			t << QString::fromLatin1(text).replace(QStringLiteral("CLASS"), self).split(QLatin1Char('\n'));
	};
	routine(waits, waitRoutine);
	routine(walks, walkRoutine);
	routine(turns, turnRoutine);
	routine(animates, animateRoutine);
	routine(looks, lookRoutine);
	return t.join(QLatin1Char('\n'));
}

namespace Scenes
{

QString kindName(SceneStep::Kind kind)
{
	return QString::fromLatin1(kinds[kind]);
}

QString animationName(int animation)
{
	static const QMap<int, const char *> names = {
		{0, "take a step"}, {1, "run a step"}, {2, "stand"}, {3, "jump up"}, {4, "get up"}, {5, "draw a weapon"}, {6, "put the weapon away"},
		{7, "attack"}, {8, "advance"}, {9, "retreat"}, {13, "be hit"}, {14, "fall down"}, {15, "stand ready to fight"},
		{27, "begin casting"}, {28, "end casting"}, {29, "cast 1"}, {30, "cast 2"}, {31, "cast 3"}, {32, "look left"}, {33, "look right"},
		{34, "bow"}, {35, "kneel"}, {36, "reach low"}, {37, "reach"}, {38, "reach high"}, {39, "attack 2"}, {47, "fidget"},
		{48, "fidget 2"}, {49, "kneel down"}, {50, "rise from kneeling"}, {51, "sit down"}, {52, "stand up from sitting"}, {53, "talk"},
		{54, "give something"}, {55, "work"}, {56, "drown"}, {57, "burn"}, {58, "kick"}, {59, "raise the shield"}, {60, "lower the shield"}};
	return QObject::tr(names.value(animation, ""));
}

QMap<int, int> characters(const World &w)
{
	QMap<int, int> out;
	for (int m : w.mapNumbers())
		for (const MapItem &it : w.map(m).items)
			if (!it.deleted && it.source == MapItem::Npc && it.parent < 0 && it.record > 0 && it.record < 256)
				out.insert(it.record, m);
	return out;
}

QVector<QPair<int, int>> eggs(const World &w, int classId)
{
	QVector<QPair<int, int>> out;
	for (int m : w.mapNumbers())
	{
		const auto &items = w.map(m).items;
		for (size_t i = 0; i < items.size(); i++)
			if (!items[i].deleted && items[i].quality == classId - UsecodeEggClassBase
				&& w.shapes().type(items[i].shape).family == FamilyUsecodeEgg)
				out.append({m, int(i)});
	}
	return out;
}

QStringList warnings(const World &w, const Scene &scene)
{
	QStringList out;
	const auto starts = eggs(w, scene.classId);
	if (starts.isEmpty() && calledAt(w.usecode(), scene.classId).isEmpty())
		out << QObject::tr("Nothing starts it yet: put its egg on the map.");
	QSet<int> on;
	for (const auto &e : starts)
		on.insert(e.first);
	int here = on.size() == 1 ? *on.begin() : -1;	// -1: more than one map, or not known
	QMap<int, int> where = characters(w);
	QString dark;
	bool code = false;
	for (int k = 0; k < scene.steps.size(); k++)
	{
		const SceneStep &s = scene.steps[k];
		auto say = [&](const QString &what) { out << QObject::tr("Step %1: %2").arg(k + 1).arg(what); };
		code |= s.kind == SceneStep::Code;
		if (s.kind == SceneStep::Place)
		{
			where[s.who] = s.map;
			if (s.who == 1)
				here = s.map;
		}
		else if (SceneStep::hasWho(s.kind) && s.who != 1 && !code)
		{
			if (!where.contains(s.who))
				say(QObject::tr("there is no character %1 in the saved game.").arg(s.who));
			else if (here >= 0 && where.value(s.who) != here)
				say(QObject::tr("character %1 is on map %2, not %3. Place them there first.").arg(s.who).arg(where.value(s.who)).arg(here));
		}
		if (s.kind == SceneStep::Animate && animationName(s.a).isEmpty())
			say(QObject::tr("the game stops with an error when asked for animation %1.").arg(s.a));
		static const QRegularExpression leaves(QStringLiteral("(^|[\\s{};])return\\s*;"));
		if (s.kind == SceneStep::Code && !s.text.contains(QLatin1String("after (")) && leaves.match(s.text).hasMatch())
			say(QObject::tr("`return;` ends the scene there: the Avatar can no longer move, and the steps after it are not played. Use if and else."));
		if (s.kind == SceneStep::Say && s.text.trimmed().isEmpty())
			say(QObject::tr("there is nothing to say."));
		if (s.kind == SceneStep::FadeOut)
			dark = s.a ? QObject::tr("white") : QObject::tr("black");
		else if (s.kind == SceneStep::FadeIn)
			dark.clear();
	}
	if (!dark.isEmpty() && !code)
		out << QObject::tr("The screen is left %1 at the end: add a Fade In.").arg(dark);
	return out;
}

const QHash<QChar, uint8_t> &knownLetters() { return letters(); }

void setLetters(const QHash<QChar, uint8_t> &l)
{
	letters() = l;
}

QString whyNotSaid(const QString &text)
{
	QString why;
	const QByteArray bytes = saidBytes(text, &why);
	if (!why.isEmpty())
		return why;
	if (const int most = Uccomp::MaxText; bytes.size() > most)
		return QObject::tr("the text has %1 characters, and the game takes %2 at once. Say it in two steps").arg(bytes.size()).arg(most);
	return QString();
}

QVector<int> freeClasses(const Usecode &u, const UcNotes &notes)
{
	QVector<int> out;
	for (int k = UsecodeEggClassBase + 1; k < u.classCount(); k++)
		if (!u.hasClass(k) && !u.events(k) && !notes.scenes().contains(k))
			out << k;
	return out;
}

int freeFlag(const Usecode &u, const UcNotes &notes, const QByteArray &flags)
{
	QSet<int> used;
	int last = 0;
	for (const FlagUse &f : u.flagUses())
		for (int b = 0; b < std::max(1, f.width); b++)
		{
			used.insert(f.bit + b);
			last = std::max(last, f.bit + b);
		}
	for (auto s = notes.scenes().cbegin(); s != notes.scenes().cend(); ++s)
		used.insert(s->operator[]("onceFlag").toInt(-1));
	for (int b = last + 1; b < 0x400 * 8; b++)
		if (!used.contains(b) && !(b / 8 < flags.size() && flags[b / 8] >> (b & 7) & 1))
			return b;
	return -1;
}

QString whyNotName(const Usecode &u, int classId, const QString &name)
{
	return Uclink::whyNotName(u, classId, name);
}

bool build(const Usecode &u, const UcNotes &notes, const Scene &scene, QByteArray *file, UcNotes *after, QString *error, int *step)
{
	*step = -1;
	if (scene.classId <= UsecodeEggClassBase || scene.classId >= u.classCount())
		return fail(error, QObject::tr("Class %1 is not a usecode egg's.").arg(scene.classId));
	const QString why = whyNotName(u, scene.classId, scene.name);
	if (!why.isEmpty())
		return fail(error, why);
	for (int k = 0; k < scene.steps.size(); k++)
		if (scene.steps[k].kind == SceneStep::Animate && animationName(scene.steps[k].a).isEmpty())
		{
			*step = k;
			return fail(error, QObject::tr("the game stops with an error when asked for animation %1").arg(scene.steps[k].a));
		}
		else if (const QString no = scene.steps[k].kind == SceneStep::Say ? whyNotSaid(scene.steps[k].text) : QString(); !no.isEmpty())
		{
			*step = k;
			return fail(error, no);
		}
	// From nothing each time. Others can call only its hatch, which is always first and stays put.
	for (int at : calledAt(u, scene.classId))
		if (at != 0x80)
			return fail(error, QObject::tr("Another class calls %1::%2, a routine the steps would move. Call only %1::0080.")
				.arg(scene.classId).arg(at, 4, 16, QLatin1Char('0')));
	Usecode blank;
	const QByteArray empty = Uclink::blankClass(u, scene.classId, scene.name, error);
	if (empty.isEmpty() || !blank.setData(empty, error))
		return false;
	UcNotes plain = notes;
	plain.forget(scene.classId);
	QVector<int> lines;
	const QString text = scene.source(&lines);
	QVector<Uclink::Problem> problems;
	Uclink::Result r;
	UcNotes::Reading reading;
	if (plain.read(blank, scene.classId, text, &reading, &problems))
		Uclink::apply(blank, scene.classId, reading.plain, &r, &problems);
	if (!problems.isEmpty())
	{
		const Uclink::Problem &p = problems.first();
		for (int k = 0; k + 1 < lines.size(); k++)
			if (p.line >= lines[k] && p.line < lines[k + 1])
				*step = k;
		return fail(error, plain.named(p.text, scene.classId, p.line, reading));
	}
	Usecode made;
	if (!made.setData(r.file, error))
		return false;
	// What was named and written in its class before stays with the routines that are still there.
	*after = plain.settle(blank, made, scene.classId, notes.carried(u, made, scene.classId, reading));
	after->setScene(scene.classId, scene.toJson());
	*file = r.file;
	return true;
}

bool remove(const Usecode &u, const UcNotes &notes, int classId, QByteArray *file, UcNotes *after, QString *error)
{
	if (!calledAt(u, classId).isEmpty())
		return fail(error, QObject::tr("Another class starts this scene: take that call out first."));
	*file = Uclink::blankClass(u, classId, QString(), error);
	*after = notes;
	after->forget(classId);
	after->setScene(classId, QJsonObject());
	return !file->isEmpty();
}

bool changedByHand(const Usecode &u, const UcNotes &notes, const Scene &scene)
{
	QByteArray file;
	UcNotes after;
	QString error;
	int step;
	Usecode made;
	return !build(u, notes, scene, &file, &after, &error, &step) || !made.setData(file, &error)
		|| made.record(scene.classId) != u.record(scene.classId);
}

// ---- The game's own scenes ----

namespace
{

// The routines the game's scenes use for what they do, by where they are now: a class that was edited has them
// elsewhere, but in the same order. An empty name: this usecode has something else there.
struct Library
{
	QString wait, scroll, back, turn, animate;

	explicit Library(const Usecode &u)
	{
		auto find = [&](int classId, int nth, const char *says) {
			QVector<Ucdecomp::Routine> all;
			if (!u.hasClass(classId) || !Ucdecomp::decompile(u.record(classId), classId, &all, nullptr) || nth >= all.size()
				|| !all[nth].text.contains(QLatin1String(says)))
				return QString();
			return QStringLiteral("%1::%2").arg(classId).arg(all[nth].start, 4, 16, QLatin1Char('0'));
		};
		enum { Free = 1409, Method = 1404 };
		wait = find(Free, 19, "suspend();");
		scroll = find(Free, 21, "await Camera::scrollTo(arg_6, arg_8, arg_10, ");
		back = find(Free, 22, "Camera::setCenterOn(1);");
		turn = find(Method, 11, "arg_10 = arg_10 % 8;");
		animate = find(Method, 25, "await Npc::doAnim(arg_6, arg_10, arg_12, 0x2710, 0);");
	}
};

// A line that is a step, and where in it each thing the step says stands.
struct Read
{
	SceneStep step;
	struct Place
	{
		int at, size;
		char what;	// p: waited for or not; w: who; x y z m; a b; d: the direction; t: the text
	};
	QVector<Place> places;
	bool known = false;
};

const char number[] = "(-?(?:0x[0-9a-f]+|\\d+))";
const char someone[] = "(&\\((?:0x[0-9a-f]+|\\d+)\\)|&?(?:local|arg)_\\d+)";

QRegularExpression form(QString pattern, const Library &lib)
{
	pattern.replace(QLatin1String("<n>"), QLatin1String(number)).replace(QLatin1String("<who>"), QLatin1String(someone))
		.replace(QLatin1String("<p>"), QLatin1String("(await |temp = )"));
	for (const auto &r : {qMakePair("<wait>", lib.wait), qMakePair("<scroll>", lib.scroll), qMakePair("<back>", lib.back),
		qMakePair("<turn>", lib.turn), qMakePair("<animate>", lib.animate)})
		pattern.replace(QLatin1String(r.first), r.second.isEmpty() ? QStringLiteral("(?!)") : r.second);
	return QRegularExpression(QStringLiteral("^") + pattern + QStringLiteral(";$"));
}

class Reader
{
public:
	explicit Reader(const Usecode &u) : lib(u)
	{
		auto add = [&](SceneStep::Kind kind, const char *pattern, const char *places) {
			forms_.append({kind, form(QString::fromLatin1(pattern), lib), places});
		};
		add(SceneStep::Walk, "<p>Npc::pathfind\\(<who>, <n>, <n>, <n>, \\w+\\)", "pwxyz");
		add(SceneStep::Place, "Npc::teleport\\(<who>, <n>, <n>, <n>, (<n>|Npc::getMap\\(<who>\\))\\)", "wxyzm..");
		add(SceneStep::Turn, "<p>spawn <turn>\\(<who>, (<n>|Item::getDirToItem\\(<who>, <n>\\)), \\w+, \\w+\\)", "pwd...");
		add(SceneStep::Animate, "<p>spawn <animate>\\(<who>, <n>, .+\\)", "pwa");
		add(SceneStep::Animate, "<p>Npc::doAnim\\(<who>, <n>, .+\\)", "pwa");
		add(SceneStep::Say, "<p>Item::bark\\(<who>, \\(ptr\\)\"((?:[^\"\\\\]|\\\\(?:[\"\\\\]|x[2-7][0-9a-f]))*)\"\\)", "pwt");
		add(SceneStep::Wait, "await spawn <wait>\\(0, <n>\\)", "6");
		add(SceneStep::CameraTo, "<p>spawn <scroll>\\(0, <n>, <n>, <n>, <n>\\)", "pxyz.");
		add(SceneStep::CameraOn, "await spawn <scroll>\\(0, Item::getX\\(<who>\\), Item::getY\\(<who>\\), Item::getZ\\(<who>\\) \\+ <n>, <n>\\);\n"
			"Camera::setCenterOn\\(<n>\\)", "w....c");
		add(SceneStep::CameraOn, "await spawn <back>\\(0, <n>\\)", ".");
		add(SceneStep::FadeOut, "await FadeTo(Black|White)\\(\\)", "f");
		add(SceneStep::FadeIn, "await FadeFrom(Black|White)\\(\\)", "f");
		add(SceneStep::Music, "playMusic\\(<n>\\)", "a");
		add(SceneStep::Sound, "playSFX\\(<n>(?:, .+)?\\)", "a");
		add(SceneStep::SetFlag, "flag\\[<n>\\] = ([01])", "ab");
	}

	// code: a line, or two, without the space before them.
	Read read(const QString &code) const
	{
		for (const Form &f : forms_)
		{
			const QRegularExpressionMatch m = f.pattern.match(code);
			if (!m.hasMatch())
				continue;
			Read out;
			SceneStep &s = out.step;
			s.kind = f.kind;
			bool good = true;
			for (int k = 0; f.places[k]; k++)
			{
				const QString got = m.captured(k + 1);
				const char what = f.places[k];
				bool isNumber = false;
				const int n = got.toInt(&isNumber, 0);
				if (what != '.')
					out.places.append({int(m.capturedStart(k + 1)), int(got.size()), what});
				switch (what)
				{
				case 'p': s.wait = got == QLatin1String("await "); break;
				case 'w':
					s.who = got.startsWith(QLatin1String("&(")) ? got.mid(2, got.size() - 3).toInt(nullptr, 0) : -1;
					s.by = s.who < 0 ? got : QString();
					break;
				case 'x': s.x = n; good &= n >= 0 && n <= 0x7fff; break;
				case 'y': s.y = n; good &= n >= 0 && n <= 0x7fff; break;
				case 'z': s.z = n; good &= n >= 0 && n <= 250; break;
				case 'm':
					s.map = isNumber ? n : -1;
					good &= isNumber || got == QStringLiteral("Npc::getMap(%1)").arg(m.captured(1));
					break;
				case 'a': s.a = n; break;
				case 'b': s.b = n; break;
				case '6': s.a = qRound(n / 6.0); break;
				case 'd':
					s.a = isNumber ? n : -1;
					s.b = isNumber ? 0 : got.section(QLatin1String(", "), -1).chopped(1).toInt(nullptr, 0);
					good &= isNumber ? n >= 0 && n < 8 : got.contains(QStringLiteral("(%1, ").arg(m.captured(k)));
					break;
				case 'c': good &= s.who >= 0 && n == s.who; break;
				case 'f': s.a = got == QLatin1String("White"); break;
				case 't':
					s.text.clear();
					for (int at = 0; at < got.size(); at++)
						if (got[at] != QLatin1Char('\\'))
							s.text += got[at];
						else if (got[++at] != QLatin1Char('x'))
							s.text += got[at];
						else
						{
							s.text += letterOf(uint8_t(got.mid(at + 1, 2).toInt(nullptr, 16)));
							at += 2;
						}
					while (s.text.endsWith(QLatin1Char(' ')))
						s.text.chop(1);
					break;
				default: break;
				}
			}
			if (s.kind == SceneStep::Animate)
			{
				s.b = 1;
				good &= !Scenes::animationName(s.a).isEmpty();
			}
			if (s.kind == SceneStep::CameraTo || s.kind == SceneStep::CameraOn)
				s.a = 2;	// the game's routine takes this long, whatever it is given
			if (!good)
				continue;
			out.known = true;
			return out;
		}
		Read out;
		out.step.kind = SceneStep::Code;
		out.step.text = code;
		return out;
	}

	// The code of a step: was, where the step came from, with only what is said otherwise now; or new.
	QString write(const SceneStep &s, const QString &was, QString *error) const
	{
		if (!was.isEmpty())
		{
			const Read old = read(was);
			if (old.step == s)
				return was;
			if (old.known && old.step.kind == s.kind)
			{
				QString code = was;
				const QString who = someoneText(s), before = someoneText(old.step);
				for (int k = int(old.places.size()) - 1; k >= 0; k--)
				{
					const Read::Place &p = old.places[k];
					QString now;
					switch (p.what)
					{
					case 'p': now = s.wait == old.step.wait ? QString() : s.wait ? QStringLiteral("await ") : QStringLiteral("temp = "); break;
					case 'x': now = s.x == old.step.x ? QString() : QString::number(s.x); break;
					case 'y': now = s.y == old.step.y ? QString() : QString::number(s.y); break;
					case 'z': now = s.z == old.step.z ? QString() : QString::number(s.z); break;
					case 'm': now = s.map == old.step.map ? QString() : mapText(s); break;
					case 'a': now = s.a == old.step.a ? QString() : QString::number(s.a); break;
					case 'b': now = s.b == old.step.b ? QString() : QString::number(s.b); break;
					case '6': now = s.a == old.step.a ? QString() : QString::number(s.a * 6); break;
					case 'd': now = s.a == old.step.a && s.b == old.step.b ? QString() : directionText(s); break;
					case 'c': now = QString::number(s.who); break;
					case 'f': now = s.a ? QStringLiteral("White") : QStringLiteral("Black"); break;
					case 't':
						if (s.text != old.step.text)
						{
							if (const QString no = Scenes::whyNotSaid(s.text); !no.isEmpty())
							{
								*error = no;
								return QString();
							}
							const QString said = quoted(s.text), had = code.mid(p.at, p.size);
							int space = 0;
							while (space < had.size() && had[had.size() - 1 - space] == QLatin1Char(' '))
								space++;
							now = said.mid(1, said.size() - 2) + QString(space, QLatin1Char(' '));
						}
						break;
					default: break;
					}
					if (!now.isEmpty())
						code.replace(p.at, p.size, now);
				}
				if (who != before)
					code.replace(before, who);
				if (read(code).step == s)
					return code;
			}
		}
		return fresh(s, error);
	}

	const Library lib;

private:
	struct Form
	{
		SceneStep::Kind kind;
		QRegularExpression pattern;
		const char *places;
	};
	QVector<Form> forms_;

	static QString someoneText(const SceneStep &s) { return s.who >= 0 ? QStringLiteral("&(%1)").arg(s.who) : s.by; }
	static QString mapText(const SceneStep &s) { return s.map >= 0 ? QString::number(s.map) : QStringLiteral("Npc::getMap(%1)").arg(someoneText(s)); }
	static QString directionText(const SceneStep &s)
	{
		return s.a >= 0 ? QString::number(s.a & 7) : QStringLiteral("Item::getDirToItem(%1, %2)").arg(someoneText(s)).arg(s.b);
	}

	QString fresh(const SceneStep &s, QString *error) const
	{
		if (const QString no = s.kind == SceneStep::Say ? Scenes::whyNotSaid(s.text) : QString(); !no.isEmpty())
			*error = no;
		const QString who = someoneText(s), start = s.wait ? QStringLiteral("await ") : QStringLiteral("temp = ");
		auto call = [&](const QString &routine, const QString &arguments) {
			if (routine.isEmpty())
				*error = QObject::tr("this game's usecode has no routine for that where the game has it; write it as a Usecode step");
			return QStringLiteral("spawn %1(%2);").arg(routine, arguments);
		};
		switch (s.kind)
		{
		case SceneStep::Walk: return start + QStringLiteral("Npc::pathfind(%1, %2, %3, %4, 5);").arg(who).arg(s.x).arg(s.y).arg(s.z);
		case SceneStep::Place: return QStringLiteral("Npc::teleport(%1, %2, %3, %4, %5);").arg(who).arg(s.x).arg(s.y).arg(s.z).arg(mapText(s));
		case SceneStep::Turn: return start + call(lib.turn, QStringLiteral("%1, %2, 0, 6").arg(who, directionText(s)));
		case SceneStep::Animate: return start + call(lib.animate, QStringLiteral("%1, %2, Npc::getDir(%1)").arg(who).arg(s.a));
		case SceneStep::Say: return start + QStringLiteral("Item::bark(%1, (ptr)%2);").arg(who, quoted(s.text));
		case SceneStep::Wait: return QStringLiteral("await ") + call(lib.wait, QStringLiteral("0, %1").arg(s.a * 6));
		case SceneStep::CameraTo: return start + call(lib.scroll, QStringLiteral("0, %1, %2, %3, 20").arg(s.x).arg(s.y).arg(s.z));
		case SceneStep::CameraOn:
			return QStringLiteral("await ") + call(lib.scroll, QStringLiteral("0, Item::getX(%1), Item::getY(%1), Item::getZ(%1) + 20, 20").arg(who))
				+ QStringLiteral("\nCamera::setCenterOn(%1);").arg(s.who);
		case SceneStep::FadeOut: return s.a ? QStringLiteral("await FadeToWhite();") : QStringLiteral("await FadeToBlack();");
		case SceneStep::FadeIn: return s.a ? QStringLiteral("await FadeFromWhite();") : QStringLiteral("await FadeFromBlack();");
		case SceneStep::Music: return QStringLiteral("playMusic(%1);").arg(s.a);
		case SceneStep::Sound: return QStringLiteral("playSFX(%1);").arg(s.a);
		case SceneStep::SetFlag: return QStringLiteral("flag[%1] = %2;").arg(s.a).arg(s.b ? 1 : 0);
		case SceneStep::Code: return s.text;
		case SceneStep::KindCount: break;
		}
		return QString();
	}
};

bool declares(const QString &line)
{
	static const QRegularExpression form(QStringLiteral("^(frame|(own(<\\d>)? )?(byte|int|long|string|strings|list<\\d+>|bytes<\\d+>)) \\w+(, \\w+)*;$"));
	return form.match(line).hasMatch();
}

// The routine's lines, without the space before them; how many blocks each is in.
QStringList linesOf(const Usecode &u, int classId, int start, QString *name, QVector<int> *depth, QString *error)
{
	QVector<Ucdecomp::Routine> all;
	if (!u.hasClass(classId) || !Ucdecomp::decompile(u.record(classId), classId, &all, error))
		return QStringList();
	for (const Ucdecomp::Routine &r : all)
	{
		if (r.start != start)
			continue;
		if (!r.lifted)
		{
			fail(error, QObject::tr("%1 is only shown as assembly (%2)").arg(r.name, r.why));
			return QStringList();
		}
		if (name)
			*name = r.name;
		QStringList out = r.text.isEmpty() ? QStringList() : r.text.split(QLatin1Char('\n'));
		for (QString &l : out)
		{
			int space = 0;
			while (space < l.size() && l[space] == QLatin1Char(' '))
				space++;
			if (depth)
				depth->append(std::max(0, space / 4 - 1));
			l = l.mid(space);
		}
		return out;
	}
	fail(error, QObject::tr("class %1 has no routine at %2").arg(classId).arg(start, 4, 16, QLatin1Char('0')));
	return QStringList();
}

QVector<SceneStep> stepsOf(const Reader &reader, const QStringList &lines, const QVector<int> &depth)
{
	QVector<SceneStep> out;
	int k = 0;
	while (k < lines.size() && declares(lines[k]))
		k++;
	while (k < lines.size())
	{
		Read r;
		int took = 2;
		if (k + 1 < lines.size() && lines[k + 1].startsWith(QLatin1String("Camera::setCenterOn(")))
			r = reader.read(lines[k] + QLatin1Char('\n') + lines[k + 1]);
		if (!r.known)
		{
			r = reader.read(lines[k]);
			took = 1;
		}
		r.step.from = k;
		r.step.lines = took;
		r.step.depth = depth[k];
		out << r.step;
		k += took;
	}
	return out;
}

}

QVector<Played> played(const Usecode &u, int classId)
{
	QVector<Played> out;
	QVector<Ucdecomp::Routine> all;
	// Most classes take no control from anyone: that is told from the text of one, once.
	if (!u.hasClass(classId) || !Ucdecomp::decompile(u.record(classId), classId, &all, nullptr))
		return out;
	std::unique_ptr<Reader> reader;
	for (const Ucdecomp::Routine &r : std::as_const(all))
	{
		if (!r.lifted || !r.text.contains(QLatin1String("setAvatarInStasis(1);")))
			continue;
		if (!reader)
			reader = std::make_unique<Reader>(u);
		int does = 0;
		for (const QString &l : r.text.split(QLatin1Char('\n')))
		{
			const Read got = reader->read(l.trimmed());
			does += got.known && got.step.kind != SceneStep::SetFlag;
		}
		if (does >= 3)
			out.append({classId, r.start, int(&r - all.constData()), r.name});
	}
	return out;
}

bool open(const Usecode &u, int classId, int start, Scene *out, QString *error)
{
	*out = Scene();
	QString name;
	QVector<int> depth;
	const QStringList lines = linesOf(u, classId, start, &name, &depth, error);
	if (lines.isEmpty())
		return false;
	out->classId = classId;
	out->routine = start;
	out->name = u.className(classId);
	out->steps = stepsOf(Reader(u), lines, depth);
	return true;
}

bool places(const Usecode &u, const Scene &scene, QVector<int> *starts, int *end)
{
	QVector<Ucdecomp::Routine> all;
	if (!u.hasClass(scene.classId) || !Ucdecomp::decompile(u.record(scene.classId), scene.classId, &all, nullptr))
		return false;
	const Ucdecomp::Routine *mine = nullptr;
	for (const Ucdecomp::Routine &r : std::as_const(all))
		if (scene.routine >= 0 ? r.start == scene.routine : r.name == QLatin1String("hatch"))
			mine = &r;
	if (!mine || !mine->lifted)
		return false;
	QStringList text;
	QHash<const Ucast::Stmt *, int> lineOf, codeOf;
	Ucast::render(mine->tree, 1, &text, &lineOf);
	if (Ucgen::generate(mine->tree, mine->hasFrame, mine->frame, nullptr, scene.classId, mine->start, &codeOf).size() < mine->end - mine->start)
		return false;
	// Of each line; one that is no statement (the end of a block) is where the next is.
	QVector<int> at(text.size() + 1, -1);
	for (auto l = lineOf.cbegin(); l != lineOf.cend(); ++l)
		if (codeOf.contains(l.key()))
			at[l.value()] = mine->start + codeOf[l.key()];
	at.last() = mine->end;
	for (int k = int(text.size()) - 1; k >= 0; k--)
		if (at[k] < 0)
			at[k] = at[k + 1];

	QVector<int> lines;	// of the routine, from 0: where each step starts
	if (scene.routine >= 0)
	{
		for (const SceneStep &s : scene.steps)
			lines << s.from;
		lines << (scene.steps.isEmpty() ? 0 : scene.steps.last().from + scene.steps.last().lines);
	}
	else
	{
		// The class's own text is the source, but for its declarations and comments.
		QVector<int> wrote;
		const QStringList source = scene.source(&wrote).split(QLatin1Char('\n'));
		QVector<int> code;	// the routine's lines that do something, in the class's text
		for (int k = 0; k < text.size(); k++)
			if (!declares(text[k].trimmed()))
				code << k;
		int k = int(source.indexOf(QStringLiteral("routine hatch {"))) + 1, n = 0;
		QVector<int> nth;	// how many such lines are before each of the source's
		nth.fill(0, source.size() + 1);
		for (; k > 0 && k < source.size() && source[k] != QLatin1String("}"); k++)
		{
			nth[k] = n;
			const QString l = Ucparse::withoutComment(source[k]).trimmed();
			n += !l.isEmpty() && !declares(l);
		}
		if (n != code.size() && n + 1 != code.size())		// a return may be shown at the end
			return false;
		for (int l : std::as_const(wrote))
			lines << (nth[l - 1] < code.size() ? code[nth[l - 1]] : int(text.size()));
	}
	starts->clear();
	for (int l : std::as_const(lines))
		*starts << (l >= 0 && l < at.size() ? at[l] : -1);
	for (int k = int(starts->size()) - 2; k >= 0; k--)
		if ((*starts)[k] < 0)
			(*starts)[k] = (*starts)[k + 1];
	*end = mine->end;
	return true;
}

int stepAt(const QVector<int> &starts, int offset)
{
	int step = -1;
	for (int k = 0; k < starts.size(); k++)
		if (starts[k] < offset)
			step = k;
	return step;
}

bool says(const SceneStep &step)
{
	if (step.kind != SceneStep::Code)
		return true;
	for (const QString &l : step.text.split(QLatin1Char('\n')))
		if (!Ucparse::withoutComment(l).trimmed().isEmpty())
			return true;
	return false;
}

bool put(const Usecode &u, const UcNotes &notes, const Scene &scene, QByteArray *file, UcNotes *after, QString *error, int *step)
{
	*step = -1;
	const QStringList plain = linesOf(u, scene.classId, scene.routine, nullptr, nullptr, error);
	const QString text = notes.show(u, scene.classId, {}, error);
	QVector<Uclink::Section> sections;
	QVector<Uclink::Problem> problems;
	if (plain.isEmpty() || text.isEmpty() || !Uclink::cut(text, scene.classId, &sections, &problems))
		return false;
	const Uclink::Section *mine = nullptr;
	for (const Uclink::Section &s : sections)
		if (s.start == scene.routine)
			mine = &s;
	if (!mine)
		return fail(error, QObject::tr("the routine is not in its class's text"));
	// The text as it is shown, with names and comments: for each line of code, the lines that end with it.
	QVector<QStringList> shown;
	QStringList above;
	for (const QString &l : mine->body)
	{
		above << l;
		if (!Ucparse::withoutComment(l).trimmed().isEmpty())
		{
			shown << above;
			above.clear();
		}
	}
	if (shown.size() != plain.size())
		return fail(error, QObject::tr("the routine's comments could not be told from its code"));

	const Reader reader(u);
	static const QRegularExpression variable(QStringLiteral("\\b(local|arg)_\\d+\\b"));
	auto named = [&](const QString &code) {
		QString out;
		int done = 0;
		for (auto it = variable.globalMatch(code); it.hasNext();)
		{
			const auto m = it.next();
			const QString n = notes.varName(scene.classId, scene.routine, m.captured());
			out += code.mid(done, m.capturedStart() - done) + (n.isEmpty() ? m.captured() : n);
			done = int(m.capturedEnd());
		}
		return out + code.mid(done);
	};
	QStringList body;
	int head = 0;
	while (head < plain.size() && declares(plain[head]))
		body += shown[head++];
	QVector<int> lines;	// of the body, from 0: where each step starts
	QSet<int> used;
	for (int k = 0; k < scene.steps.size(); k++)
	{
		const SceneStep &s = scene.steps[k];
		const bool had = s.from >= head && s.lines > 0 && s.from + s.lines <= plain.size();
		const QString was = had ? plain.mid(s.from, s.lines).join(QLatin1Char('\n')) : QString();
		QString why;
		const QString code = reader.write(s, was, &why);
		if (!why.isEmpty())
		{
			*step = k;
			return fail(error, why);
		}
		lines << int(body.size());
		if (!says(s))
			continue;
		const bool first = had && !used.contains(s.from);
		used.insert(had ? s.from : -1);
		const QString space(4 * (s.depth + 1), QLatin1Char(' '));
		if (code == was && first)
			for (int l = 0; l < s.lines; l++)
				body += shown[s.from + l];
		else
		{
			if (first)
				body += shown[s.from].mid(0, shown[s.from].size() - 1);
			for (const QString &l : named(code).split(QLatin1Char('\n')))
				body << space + l;
			// The comment that was beside it.
			const QString last = first ? shown[s.from].last() : QString();
			if (const QString beside = last.mid(Ucparse::withoutComment(last).size()); !beside.isEmpty())
				body.last() += QStringLiteral("    ") + beside;
		}
	}
	lines << int(body.size());
	body += above;

	QStringList all = text.split(QLatin1Char('\n'));
	const int from = mine->line;	// its heading is this line, counted from 1
	all = all.mid(0, from) + body + all.mid(from + mine->body.size());
	Uclink::Result r;
	UcNotes::Reading reading;
	if (notes.read(u, scene.classId, all.join(QLatin1Char('\n')), &reading, &problems))
		Uclink::apply(u, scene.classId, reading.plain, &r, &problems);
	if (!problems.isEmpty())
	{
		const Uclink::Problem &p = problems.first();
		for (int k = 0; k + 1 < lines.size(); k++)
			if (p.line - from - 1 >= lines[k] && p.line - from - 1 < lines[k + 1])
				*step = k;
		return fail(error, notes.named(p.text, scene.classId, p.line, reading));
	}
	Usecode made;
	if (!made.setData(r.file, error))
		return false;
	*after = notes.settle(u, made, scene.classId, reading);
	*file = r.file;
	return true;
}

}
