#include "data/talk.h"

#include <QObject>
#include <QRegularExpression>
#include <QSet>

#include "data/language.h"
#include "data/scene.h"
#include "data/ucdecomp.h"
#include "data/uclink.h"
#include "data/ucnotes.h"
#include "data/usecode.h"

enum { ConversationClass = 1404, TurnToEachOther = 0x0bcf, LetGo = 0x1090, FlagBits = 0x400 * 8, MostQuestions = 60 };

static bool fail(QString *error, const QString &why)
{
	if (error)
		*error = why;
	return false;
}

static QString quoted(const QString &text)
{
	QString s = text;
	return QLatin1Char('"') + s.replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char('"'), QLatin1String("\\\"")) + QLatin1Char('"');
}

static QString unquoted(const QString &text)
{
	static const QRegularExpression escape(QStringLiteral("\\\\(?:x([0-9a-fA-F]{2})|(.))"));
	QString out;
	qsizetype at = 0;
	for (auto i = escape.globalMatch(text); i.hasNext();)
	{
		const auto m = i.next();
		out += text.mid(at, m.capturedStart() - at) + (m.captured(1).isEmpty() ? m.captured(2) : Language::fromCp437(QByteArray(1, char(m.captured(1).toInt(nullptr, 16)))));
		at = m.capturedEnd();
	}
	return out + text.mid(at);
}

static bool helpersIn(const Usecode &u)
{
	const QVector<int> starts = Uclink::routines(u.record(ConversationClass));
	return starts.contains(TurnToEachOther) && starts.contains(LetGo);
}

static const Ucdecomp::Routine *useOf(const QVector<Ucdecomp::Routine> &routines)
{
	for (const Ucdecomp::Routine &r : routines)
		if (r.name == QLatin1String("use"))
			return &r;
	return nullptr;
}

bool Talk::there(const Usecode &u, int classId)
{
	QVector<Ucdecomp::Routine> routines;
	return u.hasClass(classId) && Ucdecomp::decompile(u.record(classId), classId, &routines, nullptr) && useOf(routines);
}

QString Talk::problem(int *topic) const
{
	*topic = -1;
	auto badText = [](const QString &t) { return Scenes::whyNotSaid(t); };
	auto badFlag = [](int f) { return f < -1 || f >= FlagBits; };
	if (first.trimmed().isEmpty())
		return QObject::tr("Give the greeting a text.");
	if (leave.trimmed().isEmpty())
		return QObject::tr("There must be something to say to end the conversation.");
	for (const QString &t : {first, again, leave, farewell})
		if (const QString why = t.isEmpty() ? QString() : badText(t); !why.isEmpty())
			return why;
	if (!again.isEmpty() && metFlag < 0)
		return QObject::tr("Another greeting for later needs a flag, to remember that they have met.");
	if (badFlag(metFlag))
		return QObject::tr("Flags go from 0 to %1.").arg(FlagBits - 1);
	if (topics.size() > MostQuestions)
		return QObject::tr("The form takes %1 questions at most.").arg(int(MostQuestions));
	QSet<QString> asked{leave};
	for (int i = 0; i < topics.size(); i++)
	{
		const Topic &t = topics[i];
		*topic = i;
		if (t.question.trimmed().isEmpty() || t.answer.trimmed().isEmpty())
			return QObject::tr("Each question needs a text and an answer.");
		if (asked.contains(t.question))
			return QObject::tr("\"%1\" is there twice: the script tells questions apart by their text.").arg(t.question);
		asked.insert(t.question);
		for (const QString &s : {t.question, t.answer})
			if (const QString why = badText(s); !why.isEmpty())
				return why;
		if (badFlag(t.ifFlag) || badFlag(t.setFlag))
			return QObject::tr("Flags go from 0 to %1.").arg(FlagBits - 1);
		// What leads to it must begin at the start.
		int at = i;
		for (int n = 0; at >= 0 && n <= topics.size(); n++)
			at = topics[at].after < topics.size() ? topics[at].after : -2;
		if (at != -1)
			return QObject::tr("This question can never come up: those it waits for wait for each other.");
	}
	*topic = -1;
	return QString();
}

QString Talk::source(bool helpers) const
{
	QStringList s;
	auto say = [](const QString &text) { return QStringLiteral("await Item::bark(arg_6, (ptr)%1);").arg(quoted(text)); };
	auto offer = [&](int i, const QString &in) {
		const QString add = QStringLiteral("local_4 = list(%1) ^ local_4;").arg(quoted(topics[i].question));
		if (topics[i].ifFlag >= 0)
			s << in + QStringLiteral("if (flag[%1]) {").arg(topics[i].ifFlag) << in + "    " + add << in + "}";
		else
			s << in + add;
	};
	s << "    long arg_6;" << "    string local_2;" << "    strings local_4;" << "    set_process_info(0x207, *arg_6);" << "    exclusive();";
	if (helpers)
		s << QStringLiteral("    await spawn 1404::0bcf(arg_6);");
	if (metFlag >= 0)
		s << QStringLiteral("    if (flag[%1]) {").arg(metFlag) << "        " + say(again.isEmpty() ? first : again) << "    } else {" << "        " + say(first)
			<< QStringLiteral("        flag[%1] = 1;").arg(metFlag) << "    }";
	else
		s << "    " + say(first);
	s << QStringLiteral("    local_4 = list(%1);").arg(quoted(leave));
	// The last put in front is the first in the list.
	for (int i = int(topics.size()) - 1; i >= 0; i--)
		if (topics[i].after < 0)
			offer(i, "    ");
	s << QStringLiteral("    while (!(local_2 == %1)) {").arg(quoted(leave)) << "        await Item::ask(arg_6, local_4);" << "        local_2 = (int)result;"
		<< "        if (local_2 == \"\") {" << "            break;" << "        }";
	for (int i = 0; i < topics.size(); i++)
	{
		const Topic &t = topics[i];
		s << QStringLiteral("        if (local_2 == %1) {").arg(quoted(t.question)) << "            " + say(t.answer)
			<< QStringLiteral("            local_4 = local_4 - list(%1);").arg(quoted(t.question));
		if (t.setFlag >= 0)
			s << QStringLiteral("            flag[%1] = 1;").arg(t.setFlag);
		for (int k = int(topics.size()) - 1; k >= 0; k--)
			if (topics[k].after == i)
				offer(k, "            ");
		s << "        }";
	}
	s << "    }";
	if (!farewell.isEmpty())
		s << "    " + say(farewell);
	if (helpers)
		s << QStringLiteral("    await spawn 1404::1090(arg_6);");
	s << "    return;";
	return s.join('\n') + '\n';
}

// Line by line as source writes it, then made again: only when that gives the same script is it one of these.
bool Talk::read(const Usecode &u, int classId, Talk *out)
{
	QVector<Ucdecomp::Routine> routines;
	if (!u.hasClass(classId) || !Ucdecomp::decompile(u.record(classId), classId, &routines, nullptr))
		return false;
	const Ucdecomp::Routine *use = useOf(routines);
	if (!use || !use->lifted)
		return false;
	const QString text = QStringLiteral("\"((?:[^\"\\\\]|\\\\.)*)\"");
	static const QRegularExpression bark(QStringLiteral("^await Item::bark\\(arg_6, \\(ptr\\)%1\\);$").arg(text)),
		begin(QStringLiteral("^local_4 = list\\(%1\\);$").arg(text)), add(QStringLiteral("^local_4 = list\\(%1\\) \\^ local_4;$").arg(text)),
		asked(QStringLiteral("^if \\(local_2 == %1\\) \\{$").arg(text)), ifFlag(QStringLiteral("^if \\(flag\\[(\\w+)\\]\\) \\{$")),
		set(QStringLiteral("^flag\\[(\\w+)\\] = 1;$"));
	Talk t;
	t.leave.clear();
	struct Offer { QString question; int flag, after; };
	QVector<Offer> offers;
	int topic = -1, flag = -1;
	bool choices = false, asking = false, ended = false;
	int level = 0;
	QStringList said;
	for (QString line : use->text.split('\n'))
	{
		line = line.trimmed();
		if (const auto m = asked.match(line); m.hasMatch() && asking)
		{
			if (!m.captured(1).isEmpty())
			{
				t.topics << Topic();
				t.topics.last().question = unquoted(m.captured(1));
				topic = int(t.topics.size()) - 1;
			}
			level = 1;
		}
		else if (const auto f = ifFlag.match(line); f.hasMatch())
		{
			flag = f.captured(1).toInt(nullptr, 0);
			if (!choices)
				t.metFlag = flag;
			level++;
		}
		else if (line == QLatin1String("}"))
		{
			flag = -1;
			if (asking && level == 0)
				ended = true;
			else if (asking && --level == 0)
				topic = -1;
			else if (!asking)
				level = 0;
		}
		else if (const auto b = bark.match(line); b.hasMatch())
		{
			const QString s = unquoted(b.captured(1));
			if (!choices)
				said << s;
			else if (topic >= 0)
				t.topics[topic].answer = s;
			else if (ended)
				t.farewell = s;
		}
		else if (const auto l = begin.match(line); l.hasMatch() && !choices)
		{
			t.leave = unquoted(l.captured(1));
			choices = true;
			flag = -1;
			level = 0;
		}
		else if (const auto a = add.match(line); a.hasMatch())
			offers << Offer{unquoted(a.captured(1)), flag, topic};
		else if (line.startsWith(QLatin1String("while (")))
		{
			asking = true;
			level = 0;
		}
		else if (const auto s = set.match(line); s.hasMatch() && topic >= 0)
			t.topics[topic].setFlag = s.captured(1).toInt(nullptr, 0);
	}
	if (said.isEmpty() || said.size() > 2)
		return false;
	t.first = said.last();
	if (said.size() == 2 && said.first() != said.last())
		t.again = said.first();
	for (const Offer &o : offers)
		for (Topic &one : t.topics)
			if (one.question == o.question)
			{
				one.after = o.after;
				one.ifFlag = o.flag;
			}
	int bad;
	if (!t.problem(&bad).isEmpty())
		return false;
	QByteArray file;
	UcNotes after;
	Usecode made;
	if (!t.write(u, UcNotes(), classId, &file, &after, nullptr) || !made.setData(file, nullptr) || made.record(classId) != u.record(classId))
		return false;
	*out = t;
	return true;
}

bool Talk::write(const Usecode &u, const UcNotes &notes, int classId, QByteArray *file, UcNotes *after, QString *error) const
{
	int topic;
	if (const QString why = problem(&topic); !why.isEmpty())
		return fail(error, why);
	if (!u.hasClass(classId))
		return fail(error, QObject::tr("Class %1 has no script yet.").arg(classId));
	// Its other routines keep their names and comments.
	const QString text = notes.show(u, classId, [](int, int) { return QString(); }, error);
	if (text.isEmpty())
		return false;
	QStringList lines = text.split('\n');
	const QStringList body = source(helpersIn(u)).split('\n', Qt::SkipEmptyParts);
	int from = -1, to = -1;
	for (int i = 0; i < lines.size() && to < 0; i++)
		if (from < 0 && lines[i].startsWith(QLatin1String("routine use {")))
			from = i;
		else if (from >= 0 && lines[i].startsWith(QLatin1Char('}')))
			to = i;
	if (from >= 0 && to > from)
		lines = lines.mid(0, from + 1) + body + lines.mid(to);
	else
		lines += QStringList{QString(), QStringLiteral("routine use {")} + body + QStringList{QStringLiteral("}"), QString()};
	QVector<Uclink::Problem> problems;
	Uclink::Result r;
	UcNotes::Reading reading;
	if (!notes.read(u, classId, lines.join('\n'), &reading, &problems) || !Uclink::apply(u, classId, reading.plain, &r, &problems))
		return fail(error, problems.isEmpty() ? QObject::tr("The script could not be made.") : problems.first().text);
	Usecode made;
	if (!made.setData(r.file, error))
		return false;
	*after = notes.settle(u, made, classId, reading);
	*file = r.file;
	return true;
}
