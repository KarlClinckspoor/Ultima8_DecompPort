#include "data/scene.h"

#include <QJsonArray>
#include <QObject>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

#include "data/ucasm.h"
#include "data/uclink.h"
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
QString quoted(QString text)
{
	text.replace(QChar(0x2019), QLatin1Char('\'')).replace(QChar(0x2018), QLatin1Char('\''));
	text.replace(QChar(0x201c), QLatin1Char('"')).replace(QChar(0x201d), QLatin1Char('"'));
	text.replace(QStringLiteral("\u2026"), QStringLiteral("...")).replace(QChar(0x2014), QLatin1Char('-')).replace(QChar(0x2013), QLatin1Char('-'));
	text.replace(QRegularExpression(QStringLiteral("\\s*\\n\\s*")), QStringLiteral(" "));
	return Ucasm::quoted(text.trimmed().toLatin1());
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
		&& (kind != Place || map == o.map) && a == o.a && b == o.b && (!canWait(kind) || wait == o.wait) && text == o.text;
}

bool Scene::operator==(const Scene &o) const
{
	return classId == o.classId && name == o.name && onceFlag == o.onceFlag && ifFlag == o.ifFlag && ifValue == o.ifValue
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

QVector<int> freeClasses(const Usecode &u)
{
	QVector<int> out;
	for (int k = UsecodeEggClassBase + 1; k < u.classCount(); k++)
		if (!u.hasClass(k) && !u.events(k))
			out << k;
	return out;
}

int freeFlag(const Usecode &u, const UcNotes &notes)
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
		if (!used.contains(b))
			return b;
	return -1;
}

QString whyNotName(const Usecode &u, int classId, const QString &name)
{
	static const QRegularExpression form(QStringLiteral("^[A-Za-z][A-Za-z0-9_]{0,7}$"));
	if (!form.match(name).hasMatch())
		return QObject::tr("A scene's name is a letter, then up to 7 letters, digits or _.");
	for (int k = 0; k < u.classCount(); k++)
		if (k != classId && u.className(k).compare(name, Qt::CaseInsensitive) == 0)
			return QObject::tr("Class %1 has that name.").arg(k);
	return QString();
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
	*after = plain.settle(blank, made, scene.classId, reading);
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

}
