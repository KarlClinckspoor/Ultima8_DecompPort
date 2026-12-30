#include "data/ucnotes.h"

#include <QCryptographicHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <vector>

#include "data/ucdecomp.h"
#include "data/ucode.h"
#include "data/ucparse.h"
#include "data/usecode.h"

namespace
{

bool wordChar(QChar c)
{
	return c == '_' || (c.unicode() < 128 && c.isLetterOrNumber());
}

QString hex4(int v)
{
	return QStringLiteral("%1").arg(v, 4, 16, QLatin1Char('0'));
}

QString plainName(int start)
{
	return QStringLiteral("func_") + hex4(start);
}

// Changes the names in a line, leaving its strings (and its comment) alone. word gets a word by
// itself, member the part after <class>::, and flag what is between the brackets of flag[].
struct Words
{
	std::function<QString(const QString &)> word = [](const QString &s) { return s; };
	std::function<QString(int, const QString &)> member = [](int, const QString &s) { return s; };
	std::function<QString(const QString &)> flag = [](const QString &s) { return s; };

	QString map(const QString &line, bool comments = true) const
	{
		QString out;
		const int n = int(line.size());
		for (int i = 0; i < n;)
		{
			const int from = i;
			if (line[i] == '"')
			{
				for (i++; i < n && line[i] != '"'; i++)
					if (line[i] == '\\')
						i++;
				i = std::min(i + 1, n);
				out += line.mid(from, i - from);
				continue;
			}
			if (comments && line[i] == '/' && i + 1 < n && line[i + 1] == '/')
				return out + line.mid(i);
			if (!wordChar(line[i]))
			{
				out += line[i++];
				continue;
			}
			while (i < n && wordChar(line[i]))
				i++;
			const QString w = line.mid(from, i - from);
			if (i + 2 < n && line[i] == ':' && line[i + 1] == ':' && wordChar(line[i + 2]))
			{
				const int second = i + 2;
				for (i = second; i < n && wordChar(line[i]);)
					i++;
				const QString m = line.mid(second, i - second);
				bool number = false;
				const int cls = w.toInt(&number);
				out += w + QStringLiteral("::") + (number ? member(cls, m) : m);
				continue;
			}
			if (w == QLatin1String("flag") && i < n && line[i] == '[')
			{
				const int second = ++i;
				bool quoted = false;
				for (; i < n && (quoted || line[i] != ']'); i++)
					if (line[i] == '"')
						quoted = !quoted;
				out += QStringLiteral("flag[") + flag(line.mid(second, i - second));
				continue;
			}
			int next = i;
			while (next < n && line[next].isSpace())
				next++;
			const bool call = next < n && line[next] == '(';
			out += w[0].isDigit() || call ? w : word(w);
		}
		return out;
	}
};

QString trimmedRight(QString s)
{
	while (!s.isEmpty() && s.back().isSpace())
		s.chop(1);
	return s;
}

// The comment of a line, from its //; empty when it has none.
QString commentOf(const QString &line)
{
	return line.mid(Ucparse::withoutComment(line).size()).trimmed();
}

QStringList bodyOf(const Ucdecomp::Routine &r)
{
	QStringList lines = r.text.split(QChar('\n'));
	while (!lines.isEmpty() && lines.last().isEmpty())
		lines.removeLast();
	return lines;
}

// A line without its spacing, for comparing.
QString squeezed(const QString &line)
{
	QString out;
	bool inString = false;
	for (int i = 0; i < line.size(); i++)
	{
		if (line[i] == '"')
			inString = !inString;
		if (inString && line[i] == '\\' && i + 1 < line.size())
			out += line[i++];
		if (inString || !line[i].isSpace())
			out += line[i];
	}
	return out;
}

// For each line of typed (and its end), the line of made it became. What only one of them has goes
// by its neighbours.
std::vector<int> align(const QStringList &typed, const QStringList &made)
{
	// `} else if (x) {` is two lines when it comes back: `} else {` and `if (x) {`.
	QStringList a, b;
	std::vector<int> at;
	for (const QString &l : typed)
	{
		at.push_back(int(a.size()));
		const QString s = squeezed(l);
		if (s.startsWith(QLatin1String("}elseif(")))
			a << QStringLiteral("}else{") << s.mid(5);
		else
			a << s;
	}
	for (const QString &l : made)
		b << squeezed(l);
	const int n = int(a.size()), m = int(b.size());
	std::vector<int> match(size_t(n), -1);
	int head = 0, tail = 0;
	while (head < n && head < m && a[head] == b[head])
	{
		match[size_t(head)] = head;
		head++;
	}
	while (tail < n - head && tail < m - head && a[n - 1 - tail] == b[m - 1 - tail])
	{
		match[size_t(n - 1 - tail)] = m - 1 - tail;
		tail++;
	}
	// The longest common run of the rest.
	const int w = m - head - tail + 1, h = n - head - tail + 1;
	std::vector<int> best(size_t(w) * size_t(h), 0);
	auto cell = [&](int i, int j) -> int & { return best[size_t(i) * size_t(w) + size_t(j)]; };
	for (int i = h - 2; i >= 0; i--)
		for (int j = w - 2; j >= 0; j--)
			cell(i, j) = a[head + i] == b[head + j] ? cell(i + 1, j + 1) + 1 : std::max(cell(i + 1, j), cell(i, j + 1));
	for (int i = 0, j = 0; i < h - 1 && j < w - 1;)
	{
		if (a[head + i] == b[head + j])
		{
			match[size_t(head + i)] = head + j;
			i++;
			j++;
		}
		else if (cell(i + 1, j) >= cell(i, j + 1))
			i++;
		else
			j++;
	}
	std::vector<int> out;
	for (const int i : at)
	{
		int before = i, after = i;
		while (before >= 0 && match[size_t(before)] < 0)
			before--;
		while (after < n && match[size_t(after)] < 0)
			after++;
		const int low = before >= 0 ? match[size_t(before)] : -1, high = after < n ? match[size_t(after)] : m;
		out.push_back(before == i ? low : std::clamp(low + (i - before), 0, std::max(0, std::min(high, m - 1))));
	}
	out.push_back(m);
	return out;
}

void addTo(QString &s, const QString &comment)
{
	s = s.isEmpty() ? comment : s + QLatin1Char(' ') + comment;
}

// What the notes know a routine by when the usecode is another file: its instructions, without
// what changes when other code moves or its strings are translated.
QByteArray print(const QByteArray &code, const std::vector<Ucode::Instruction> &ins, int start, int end)
{
	QCryptographicHash hash(QCryptographicHash::Sha1);
	for (const Ucode::Instruction &i : ins)
	{
		if (i.at < start || i.at >= end)
			continue;
		const bool bare = i.op == 0x0d || i.op == 0x11 || i.op == 0x51 || i.op == 0x52 || i.op == 0x57 || i.op == 0x58;
		hash.addData(code.mid(i.at, bare ? 1 : i.size));
	}
	return hash.result().toHex().left(16);
}

const QSet<QString> &reserved()
{
	static const QSet<QString> words = {"asm", "routine", "class", "if", "else", "while", "foreach", "in", "break", "continue",
		"return", "await", "spawn", "implies", "exclusive", "suspend", "set_process_info", "after", "push", "frame", "own", "byte", "int",
		"long", "string", "strings", "list", "bytes", "ptr", "word", "flag", "pid", "true", "false", "temp", "result"};
	return words;
}

QString whyNotWord(const QString &name)
{
	static const QRegularExpression good(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
	static const QRegularExpression placed(QStringLiteral("^((local|arg)_[0-9a-f]+|func_[0-9a-f]{4})$"));
	if (!good.match(name).hasMatch())
		return QObject::tr("a name is letters, digits and _, and does not start with a digit");
	if (reserved().contains(name))
		return QObject::tr("%1 is a word of the language").arg(name);
	if (placed.match(name).hasMatch())
		return QObject::tr("%1 says where something is, so it cannot be a name").arg(name);
	return QString();
}

bool isEvent(const QString &name)
{
	for (int e = 0; e < Ucode::EventCount; e++)
		if (!name.isEmpty() && Ucode::eventName(e) == name)
			return true;
	return false;
}

QJsonArray list(const QStringList &l)
{
	return QJsonArray::fromStringList(l);
}

QStringList strings(const QJsonValue &v)
{
	QStringList out;
	for (const QJsonValue &s : v.toArray())
	{
		// Only what the text could have held: a line is a comment or blank.
		const QString t = s.toString().simplified();
		out << (t.isEmpty() || t.startsWith(QLatin1String("//")) ? s.toString().remove(QChar('\n')) : QStringLiteral("// ") + t);
	}
	return out;
}

QString comment(const QJsonValue &v)
{
	return strings(QJsonArray{v}).first().trimmed();
}

}

bool UcNotes::Routine::empty() const
{
	return name.isEmpty() && vars.isEmpty() && before.isEmpty() && heading.isEmpty() && above.isEmpty() && beside.isEmpty()
		&& closing.isEmpty();
}

bool UcNotes::Routine::operator==(const Routine &o) const
{
	return name == o.name && vars == o.vars && before == o.before && heading == o.heading && above == o.above
		&& beside == o.beside && closing == o.closing;
}

bool UcNotes::Class::empty() const
{
	return top.isEmpty() && title.isEmpty() && bottom.isEmpty() && routines.isEmpty();
}

bool UcNotes::Class::operator==(const Class &o) const
{
	return top == o.top && title == o.title && bottom == o.bottom && routines == o.routines;
}

// Nothing is kept for what has no notes, so that taking the last one away is having none.
void UcNotes::tidy(int classId)
{
	const auto c = classes_.find(classId);
	if (c == classes_.end())
		return;
	for (auto r = c->routines.begin(); r != c->routines.end();)
		r = r->empty() ? c->routines.erase(r) : std::next(r);
	if (c->empty())
		classes_.erase(c);
}

QString UcNotes::routineName(int classId, int start) const
{
	const auto c = classes_.constFind(classId);
	return c == classes_.constEnd() ? QString() : c->routines.value(start).name;
}

QString UcNotes::varName(int classId, int start, const QString &var) const
{
	const auto c = classes_.constFind(classId);
	return c == classes_.constEnd() ? QString() : c->routines.value(start).vars.value(var);
}

QString UcNotes::variableNamed(int classId, int start, const QString &name) const
{
	return classes_.value(classId).routines.value(start).vars.key(name);
}

void UcNotes::setRoutineName(int classId, int start, const QString &name)
{
	classes_[classId].routines[start].name = name;
	tidy(classId);
}

void UcNotes::setVarName(int classId, int start, const QString &var, const QString &name)
{
	auto &vars = classes_[classId].routines[start].vars;
	if (name.isEmpty())
		vars.remove(var);
	else
		vars[var] = name;
	tidy(classId);
}

QString UcNotes::whyNotRoutine(const Usecode &u, int classId, int start, const QString &name) const
{
	const QString why = whyNotWord(name);
	if (!why.isEmpty())
		return why;
	static const QRegularExpression offsetLike(QStringLiteral("^[0-9a-f]{4}$"));
	if (offsetLike.match(name).hasMatch())
		return QObject::tr("%1 could be an offset").arg(name);
	if (isEvent(name))
		return QObject::tr("%1 is an event's name").arg(name);
	const Class c = classes_.value(classId);
	for (auto r = c.routines.cbegin(); r != c.routines.cend(); ++r)
		if (r.key() != start && r->name == name)
			return QObject::tr("the class already has a routine %1").arg(name);
	QVector<Ucdecomp::Routine> routines;
	QString error;
	if (!Ucdecomp::decompile(u.record(classId), classId, &routines, &error))
		return error;
	for (const Ucdecomp::Routine &r : routines)
		if (r.start == start)
			return r.name == plainName(start) ? QString() : QObject::tr("it is the event %1, which keeps its name").arg(r.name);
	return QObject::tr("the class has no routine at %1").arg(hex4(start));
}

QString UcNotes::whyNotVar(const Usecode &u, int classId, int start, const QString &var, const QString &name) const
{
	const QString why = whyNotWord(name);
	if (!why.isEmpty())
		return why;
	const auto vars = classes_.value(classId).routines.value(start).vars;
	for (auto v = vars.cbegin(); v != vars.cend(); ++v)
		if (v.key() != var && v.value() == name)
			return QObject::tr("%1 is already the name of %2").arg(name, v.key());
	QVector<Ucdecomp::Routine> routines;
	QString error;
	if (!Ucdecomp::decompile(u.record(classId), classId, &routines, &error))
		return error;
	bool used = false;
	Words words;
	words.word = [&](const QString &w) {
		used |= w == name;
		return w;
	};
	for (const Ucdecomp::Routine &r : routines)
		if (r.start == start)
			for (const QString &l : bodyOf(r))
				words.map(l);
	return used ? QObject::tr("%1 is used in the routine already").arg(name) : QString();
}

QString UcNotes::show(const Usecode &u, int classId, const FlagName &flagName, QString *error, QMap<int, QVector<int>> *lines) const
{
	QVector<Ucdecomp::Routine> routines;
	if (!Ucdecomp::decompile(u.record(classId), classId, &routines, error))
		return QString();
	const Class c = classes_.value(classId);
	QStringList out = c.top;
	QString title = QStringLiteral("class %1").arg(classId);
	if (!u.className(classId).isEmpty())
		title += QLatin1Char(' ') + u.className(classId);
	out << title + (c.title.isEmpty() ? QString() : QStringLiteral("    ") + c.title);
	for (const Ucdecomp::Routine &r : routines)
	{
		const Routine n = c.routines.value(r.start);
		Words words;
		words.word = [&](const QString &w) { return n.vars.value(w, w); };
		words.member = [&](int cls, const QString &m) {
			bool ok = false;
			const int start = m.toInt(&ok, 16);
			const QString name = ok && m.size() == 4 ? routineName(cls, start) : QString();
			return name.isEmpty() ? m : name;
		};
		words.flag = [&](const QString &inside) {
			const QStringList p = inside.split(QChar(':'));
			QString name = flagName ? flagName(p[0].toInt(), p.size() > 1 ? p[1].toInt() : 1) : QString();
			name.remove(QChar('"')).remove(QChar('\\'));
			name = name.simplified();
			return name.isEmpty() ? inside : inside + QStringLiteral(" \"%1\"").arg(name);
		};
		out << QString() << n.before;
		out << (r.lifted ? QStringLiteral("routine %1 {    // %2") : QStringLiteral("asm routine %1 {    // %2, not lifted: %3").replace(QStringLiteral("%3"), r.why))
			.arg(n.name.isEmpty() ? r.name : n.name, hex4(r.start)) + (n.heading.isEmpty() ? QString() : QLatin1Char(' ') + n.heading);
		QVector<int> at{int(out.size())};
		const QStringList body = bodyOf(r);
		for (int i = 0; i <= body.size(); i++)
		{
			const QString line = i < body.size() ? body[i] : QStringLiteral("}");
			int indent = 0;
			while (indent < line.size() && line[indent].isSpace())
				indent++;
			if (line.mid(indent).startsWith(QChar('}')))
				indent += 4;
			for (const QString &l : n.above.value(i))
				out << (l.isEmpty() ? l : QString(indent, QChar(' ')) + l);
			if (i < body.size())
			{
				out << words.map(line) + (n.beside.contains(i) ? QStringLiteral("    ") + n.beside.value(i) : QString());
				at << int(out.size());
			}
		}
		out << QStringLiteral("}") + (n.closing.isEmpty() ? QString() : QStringLiteral("    ") + n.closing);
		at << int(out.size());
		if (lines)
			lines->insert(r.start, at);
	}
	out << c.bottom;
	return out.join(QChar('\n')) + QLatin1Char('\n');
}

bool UcNotes::read(const Usecode &u, int classId, const QString &text, Reading *out, QVector<Uclink::Problem> *problems) const
{
	*out = Reading();
	problems->clear();
	out->plain = text;
	QVector<Uclink::Section> sections;
	QVector<Uclink::Problem> shape;
	if (!Uclink::cut(text, classId, &sections, &shape))
		return true;
	QVector<Ucdecomp::Routine> had;
	if (!Ucdecomp::decompile(u.record(classId), classId, &had, nullptr))
		return true;
	QHash<int, const Ucdecomp::Routine *> byStart;
	for (const Ucdecomp::Routine &r : had)
		byStart.insert(r.start, &r);

	QStringList lines = text.split(QChar('\n'));
	const Class mine = classes_.value(classId);
	Words words;
	words.member = [&](int cls, const QString &m) {
		const auto c = classes_.constFind(cls);
		if (c != classes_.constEnd())
			for (auto r = c->routines.cbegin(); r != c->routines.cend(); ++r)
				if (r->name == m)
					return hex4(r.key());
		return m;
	};
	words.flag = [](const QString &inside) {
		const int quote = int(inside.indexOf(QChar('"')));
		return quote < 0 ? inside : inside.left(quote).trimmed();
	};

	// Between routines: comments and blank lines, and the class line. Each belongs to the routine
	// after it.
	auto between = [&](int from, int to) {
		QStringList got;
		for (int i = from; i < to; i++)
		{
			if (!Ucparse::withoutComment(lines[i]).trimmed().isEmpty())
			{
				out->around.top = got;
				out->around.title = commentOf(lines[i]);
				got.clear();
			}
			else
				got << commentOf(lines[i]);
			lines[i] = trimmedRight(Ucparse::withoutComment(lines[i]));
		}
		return got;
	};
	static const QRegularExpression offset(QStringLiteral("^//\\s*[0-9a-f]{4}\\b"));
	int at = 0;
	for (const Uclink::Section &s : sections)
	{
		Reading::Section r;
		r.name = s.name;
		r.line = s.line;
		r.start = s.start;
		const int head = s.line - 1;
		r.notes.before = between(at, head);
		// The line that is always between two routines.
		if (!r.notes.before.isEmpty() && r.notes.before.first().isEmpty())
			r.notes.before.removeFirst();
		const Ucdecomp::Routine *old = byStart.value(s.start);
		const Routine known = s.start >= 0 ? mine.routines.value(s.start) : Routine();

		QString code = trimmedRight(Ucparse::withoutComment(lines[head]));
		QString note = commentOf(lines[head]);
		if (s.start >= 0)
		{
			note = note.mid(offset.match(note).capturedEnd());
			const QString why = old && !old->lifted ? QStringLiteral(", not lifted: ") + old->why : QString();
			if (!why.isEmpty() && note.startsWith(why))
				note = note.mid(why.size());
			if (!known.name.isEmpty() && old)
			{
				if (s.name == known.name)
					code.replace(QRegularExpression(QStringLiteral("\\b%1\\b").arg(s.name)), old->name);
				else
					problems->append({s.line, QObject::tr("the routine at %1 is called %2; to rename it, put the cursor on its name and press F2")
						.arg(hex4(s.start), known.name)});
			}
			else if (old && old->name != s.name && old->name == plainName(s.start))
				problems->append({s.line, QObject::tr("the routine at %1 is called %2; to rename it, put the cursor on its name and press F2")
					.arg(hex4(s.start), old->name)});
			lines[head] = code + QStringLiteral("    // ") + hex4(s.start);
		}
		else
		{
			for (auto k = mine.routines.cbegin(); k != mine.routines.cend(); ++k)
				if (k->name == s.name)
					problems->append({s.line, QObject::tr("the class already has a routine %1. A changed one keeps its // offset").arg(s.name)});
			if (!isEvent(s.name) && reserved().contains(s.name))
				problems->append({s.line, whyNotWord(s.name)});
			if (note.startsWith(QLatin1String("//")))
				note = note.mid(2);
			lines[head] = code;
		}
		note = note.trimmed();
		while (note.startsWith(QLatin1String("//")))
			note = note.mid(2).trimmed();
		r.notes.heading = note;

		QHash<QString, QString> vars;
		for (auto v = known.vars.cbegin(); v != known.vars.cend(); ++v)
			vars.insert(v.value(), v.key());
		words.word = [&](const QString &w) { return vars.value(w, w); };
		QStringList above;
		for (int i = 0; i < s.body.size(); i++)
		{
			QString &line = lines[head + 1 + i];
			const QString said = commentOf(line);
			line = words.map(trimmedRight(Ucparse::withoutComment(line)));
			if (line.isEmpty())
			{
				above << said;
				continue;
			}
			if (!above.isEmpty())
				r.notes.above.insert(int(r.code.size()), above);
			above.clear();
			if (!said.isEmpty())
				r.notes.beside.insert(int(r.code.size()), said);
			r.code << line;
		}
		if (!above.isEmpty())
			r.notes.above.insert(int(r.code.size()), above);
		at = head + 1 + int(s.body.size());
		r.notes.closing = commentOf(lines[at]);
		lines[at] = trimmedRight(Ucparse::withoutComment(lines[at]));
		at++;
		out->sections.append(r);
	}
	QStringList rest = between(at, int(lines.size()));
	while (!rest.isEmpty() && rest.last().isEmpty())
		rest.removeLast();
	out->around.bottom = rest;
	out->plain = lines.join(QChar('\n'));
	return problems->isEmpty();
}

UcNotes UcNotes::settle(const Usecode &before, const Usecode &after, int classId, const Reading &reading) const
{
	QVector<Ucdecomp::Routine> old, now;
	if (!Ucdecomp::decompile(before.record(classId), classId, &old, nullptr)
		|| !Ucdecomp::decompile(after.record(classId), classId, &now, nullptr))
		return *this;
	UcNotes out = *this;
	Class &c = out.classes_[classId];
	const Class had = c;
	c = reading.around;
	// The routines keep their order, and new ones follow them in the text's.
	int added = int(old.size());
	for (const Reading::Section &s : reading.sections)
	{
		int i = 0;
		if (s.start < 0)
			i = added++;
		else
			while (i < old.size() && old[i].start != s.start)
				i++;
		if (i >= now.size())
			continue;
		const Ucdecomp::Routine &r = now[i];
		const QStringList body = bodyOf(r);
		Routine n = s.notes;
		n.above.clear();
		n.beside.clear();
		const std::vector<int> to = align(s.code, body);
		for (auto a = s.notes.above.cbegin(); a != s.notes.above.cend(); ++a)
			n.above[to[size_t(a.key())]] += a.value();
		for (auto b = s.notes.beside.cbegin(); b != s.notes.beside.cend(); ++b)
		{
			if (body.isEmpty())
				n.above[0] << b.value();
			else
				addTo(n.beside[to[size_t(b.key())]], b.value());
		}
		if (s.start < 0)
			n.name = isEvent(s.name) ? QString() : s.name;
		else
		{
			const Routine k = had.routines.value(s.start);
			n.name = k.name;
			// A variable the routine no longer has does not keep its name.
			Words words;
			words.word = [&](const QString &w) {
				if (k.vars.contains(w))
					n.vars.insert(w, k.vars.value(w));
				return w;
			};
			for (const QString &l : body)
				words.map(l);
		}
		c.routines.insert(r.start, n);
	}
	out.tidy(classId);
	return out;
}

UcNotes UcNotes::moved(const Usecode &before, const Usecode &after, int classId) const
{
	UcNotes out = *this;
	if (!classes_.contains(classId))
		return out;
	const QVector<int> from = Uclink::routines(before.record(classId)), to = Uclink::routines(after.record(classId));
	QMap<int, Routine> routines;
	for (auto r = classes_[classId].routines.cbegin(); r != classes_[classId].routines.cend(); ++r)
		if (const int i = int(from.indexOf(r.key())); i >= 0 && i < to.size())
			routines.insert(to[i], r.value());
	out.classes_[classId].routines = routines;
	return out;
}

UcNotes::Reading UcNotes::carried(const Usecode &before, const Usecode &after, int classId, Reading reading) const
{
	const Class had = classes_.value(classId);
	QVector<Ucdecomp::Routine> old, now;
	if (had.empty() || !before.hasClass(classId) || !Ucdecomp::decompile(before.record(classId), classId, &old, nullptr)
		|| !Ucdecomp::decompile(after.record(classId), classId, &now, nullptr))
		return reading;
	reading.around = had;
	reading.around.routines.clear();
	QSet<int> used;
	for (int pass = 0; pass < 2; pass++)
		for (int k = 0; k < reading.sections.size() && k < now.size(); k++)
		{
			Reading::Section &s = reading.sections[k];
			for (const Ucdecomp::Routine &r : old)
			{
				const Routine n = had.routines.value(r.start);
				const QString name = n.name.isEmpty() ? r.name : n.name;
				// First by name; then one that was given another name, by its code.
				if (used.contains(r.start) || used.contains(-1 - k) || (pass ? bodyOf(r) != bodyOf(now[k]) : name != s.name))
					continue;
				used << r.start << -1 - k;
				s.notes = n;
				s.name = name;
				s.code = bodyOf(r);
			}
		}
	return reading;
}

QString UcNotes::named(const QString &message, int classId, int line, const Reading &reading) const
{
	const Reading::Section *in = nullptr;
	for (const Reading::Section &s : reading.sections)
		if (s.line <= line)
			in = &s;
	Words words;
	words.word = [&](const QString &w) {
		if (w.startsWith(QLatin1String("func_")))
		{
			const QString name = routineName(classId, w.mid(5).toInt(nullptr, 16));
			return name.isEmpty() ? w : name;
		}
		const QString name = in && in->start >= 0 ? varName(classId, in->start, w) : QString();
		return name.isEmpty() ? w : name;
	};
	words.member = [&](int cls, const QString &m) {
		const QString name = m.size() == 4 ? routineName(cls, m.toInt(nullptr, 16)) : QString();
		return name.isEmpty() ? m : name;
	};
	return words.map(message, false);
}

void UcNotes::setScene(int classId, const QJsonObject &scene)
{
	if (scene.isEmpty())
		scenes_.remove(classId);
	else
		scenes_.insert(classId, scene);
}

QByteArray UcNotes::toJson(const Usecode &u) const
{
	QMap<int, QJsonObject> classes;
	QMap<int, QJsonArray> routines;
	for (auto c = classes_.cbegin(); c != classes_.cend(); ++c)
	{
		QJsonObject o;
		if (!c->top.isEmpty())
			o["top"] = list(c->top);
		if (!c->title.isEmpty())
			o["title"] = c->title;
		if (!c->bottom.isEmpty())
			o["bottom"] = list(c->bottom);
		classes[c.key()] = o;
		QVector<Ucdecomp::Routine> now;
		Ucdecomp::decompile(u.record(c.key()), c.key(), &now, nullptr);
		const QByteArray code = u.code(c.key());
		std::vector<Ucode::Instruction> ins;
		Ucode::decode(code, &ins, nullptr);
		for (const Ucdecomp::Routine &r : now)
		{
			const auto n = c->routines.constFind(r.start);
			if (n == c->routines.constEnd())
				continue;
			QJsonObject j;
			j["at"] = hex4(r.start);
			j["print"] = QString::fromLatin1(print(code, ins, r.start, r.end));
			if (!n->name.isEmpty())
				j["name"] = n->name;
			QJsonObject vars;
			for (auto v = n->vars.cbegin(); v != n->vars.cend(); ++v)
				vars[v.key()] = v.value();
			if (!vars.isEmpty())
				j["variables"] = vars;
			if (!n->before.isEmpty())
				j["before"] = list(n->before);
			if (!n->heading.isEmpty())
				j["heading"] = n->heading;
			if (!n->closing.isEmpty())
				j["closing"] = n->closing;
			const QStringList body = bodyOf(r);
			QJsonArray lines;
			for (int i = 0; i <= body.size(); i++)
			{
				if (!n->above.contains(i) && !n->beside.contains(i))
					continue;
				QJsonObject l;
				l["line"] = i;
				if (i < body.size())
					l["code"] = body[i].trimmed();
				if (n->above.contains(i))
					l["above"] = list(n->above.value(i));
				if (n->beside.contains(i))
					l["beside"] = n->beside.value(i);
				lines.append(l);
			}
			if (!lines.isEmpty())
				j["comments"] = lines;
			routines[c.key()].append(j);
		}
	}
	for (const QJsonValue &v : lost_)
	{
		QJsonObject j = v.toObject();
		const int k = j.take("class").toInt();
		classes[k];
		routines[k].append(j);
	}
	QJsonObject all;
	for (auto c = classes.cbegin(); c != classes.cend(); ++c)
	{
		QJsonObject o = c.value();
		if (routines.contains(c.key()))
			o["routines"] = routines.value(c.key());
		all[QString::number(c.key())] = o;
	}
	QJsonObject root;
	root["about"] = QStringLiteral("The names and comments given to the usecode beside this file, by the U8 editor. The game does not read it.");
	root["format"] = 1;
	root["classes"] = all;
	if (!scenes_.isEmpty())
	{
		QJsonObject scenes;
		for (auto s = scenes_.cbegin(); s != scenes_.cend(); ++s)
			scenes[QString::number(s.key())] = s.value();
		root["scenes"] = scenes;
	}
	return QJsonDocument(root).toJson();
}

bool UcNotes::fromJson(const QByteArray &bytes, const Usecode &u, QString *error)
{
	*this = UcNotes();
	QJsonParseError parse;
	const QJsonObject root = QJsonDocument::fromJson(bytes, &parse).object();
	if (parse.error != QJsonParseError::NoError || root["format"].toInt() != 1)
	{
		if (error)
			*error = parse.error != QJsonParseError::NoError ? parse.errorString() : QObject::tr("it is of a kind this editor does not know");
		return false;
	}
	const QJsonObject scenes = root["scenes"].toObject();
	for (auto s = scenes.begin(); s != scenes.end(); ++s)
		setScene(s.key().toInt(), s.value().toObject());
	const QJsonObject all = root["classes"].toObject();
	for (auto c = all.begin(); c != all.end(); ++c)
	{
		const int k = c.key().toInt();
		const QJsonObject o = c.value().toObject();
		QVector<Ucdecomp::Routine> now;
		std::vector<Ucode::Instruction> ins;
		const bool there = u.hasClass(k) && Ucdecomp::decompile(u.record(k), k, &now, nullptr);
		QMap<int, QByteArray> prints;	// of the routines nobody has taken yet
		const QByteArray code = there ? u.code(k) : QByteArray();
		if (there && Ucode::decode(code, &ins, nullptr))
			for (const Ucdecomp::Routine &r : now)
				prints.insert(r.start, print(code, ins, r.start, r.end));
		Class made;
		made.top = strings(o["top"]);
		made.title = o["title"].isString() ? comment(o["title"]) : QString();
		made.bottom = strings(o["bottom"]);
		QVector<QPair<int, QJsonObject>> found;
		QVector<QJsonObject> left;
		for (const QJsonValue &v : o["routines"].toArray())
		{
			const QJsonObject j = v.toObject();
			const int at = j["at"].toString().toInt(nullptr, 16);
			if (prints.contains(at) && prints[at] == j["print"].toString().toLatin1())
			{
				prints.remove(at);
				found.append({at, j});
			}
			else
				left << j;
		}
		// The rest by what they do, when only one routine does that.
		for (QJsonObject j : left)
		{
			const QList<int> same = prints.keys(j["print"].toString().toLatin1());
			if (same.size() == 1)
			{
				prints.remove(same.first());
				found.append({same.first(), j});
				continue;
			}
			j["class"] = k;
			lost_.append(j);
		}
		for (const auto &f : found)
		{
			const QJsonObject &j = f.second;
			const auto r = std::find_if(now.cbegin(), now.cend(), [&](const Ucdecomp::Routine &x) { return x.start == f.first; });
			const QStringList body = bodyOf(*r);
			Routine n;
			n.name = j["name"].toString();
			if (!n.name.isEmpty() && (!whyNotWord(n.name).isEmpty() || r->name != plainName(r->start)))
				n.name.clear();
			const QJsonObject vars = j["variables"].toObject();
			for (auto v = vars.begin(); v != vars.end(); ++v)
				if (whyNotWord(v.value().toString()).isEmpty())
					n.vars.insert(v.key(), v.value().toString());
			n.before = strings(j["before"]);
			n.heading = j["heading"].toString().simplified();
			n.closing = j["closing"].isString() ? comment(j["closing"]) : QString();
			for (const QJsonValue &v : j["comments"].toArray())
			{
				const QJsonObject l = v.toObject();
				int i = std::clamp(l["line"].toInt(), 0, int(body.size()));
				// By its code, should the text of a routine come out in other lines one day.
				const QString want = l["code"].toString();
				if (!want.isEmpty() && (i >= body.size() || body[i].trimmed() != want))
					for (int d = 1; d < body.size(); d++)
					{
						if (i - d >= 0 && body[i - d].trimmed() == want)
						{
							i -= d;
							break;
						}
						if (i + d < body.size() && body[i + d].trimmed() == want)
						{
							i += d;
							break;
						}
					}
				if (l["above"].isArray())
					n.above[i] += strings(l["above"]);
				if (l["beside"].isString())
				{
					if (i < body.size())
						addTo(n.beside[i], comment(l["beside"]));
					else
						n.above[i] << comment(l["beside"]);
				}
			}
			made.routines.insert(f.first, n);
		}
		classes_.insert(k, made);
		tidy(k);
	}
	return true;
}
