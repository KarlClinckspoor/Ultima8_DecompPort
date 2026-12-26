#include "data/uclink.h"

#include <QHash>
#include <QObject>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <map>
#include <vector>

#include "data/language.h"
#include "data/ucasm.h"
#include "data/ucstack.h"
#include "data/uccomp.h"
#include "data/ucdecomp.h"
#include "data/ucode.h"
#include "data/ucparse.h"
#include "data/usecode.h"

namespace Uclink
{

namespace
{

void put16(QByteArray &b, int at, int v)
{
	b[at] = char(v & 0xff);
	b[at + 1] = char((v >> 8) & 0xff);
}

void put32(QByteArray &b, int at, uint32_t v)
{
	put16(b, at, int(v & 0xffff));
	put16(b, at + 2, int(v >> 16));
}

const QString identifier = QStringLiteral("[A-Za-z_]\\w*");

}

// The text cut into routines. Braces are counted at the ends of lines, which is where the
// language has them.
bool cut(const QString &text, int classId, QVector<Section> *out, QVector<Problem> *problems)
{
	static const QRegularExpression head(QStringLiteral("^(asm\\s+)?routine\\s+(%1)\\s*\\{$").arg(identifier));
	static const QRegularExpression place(QStringLiteral("//\\s*([0-9a-f]{4})\\b"));
	static const QRegularExpression classLine(QStringLiteral("^class\\s+(\\d+)\\b"));
	const QStringList lines = text.split(QChar('\n'));
	bool inside = false;
	int depth = 0;
	for (int n = 0; n < lines.size(); n++)
	{
		const QString line = Ucparse::withoutComment(lines[n]).trimmed();
		if (!inside)
		{
			if (line.isEmpty())
				continue;
			const QRegularExpressionMatch cm = classLine.match(line);
			if (cm.hasMatch())
			{
				if (cm.captured(1).toInt() != classId)
				{
					problems->append({n + 1, QObject::tr("this is class %1's text, not class %2's").arg(cm.captured(1)).arg(classId)});
					return false;
				}
				continue;
			}
			const QRegularExpressionMatch m = head.match(line);
			if (!m.hasMatch())
			{
				problems->append({n + 1, QObject::tr("`routine name {` is expected here")});
				return false;
			}
			Section s;
			s.name = m.captured(2);
			s.line = n + 1;
			s.assembly = !m.captured(1).isEmpty();
			const QRegularExpressionMatch p = place.match(lines[n]);
			if (p.hasMatch())
				s.start = p.captured(1).toInt(nullptr, 16);
			out->append(s);
			inside = true;
			depth = 1;
			continue;
		}
		if (line.startsWith(QChar('}')))
			depth--;
		if (depth == 0)
		{
			if (line != QLatin1String("}"))
			{
				problems->append({n + 1, QObject::tr("the } that ends a routine is on a line of its own")});
				return false;
			}
			inside = false;
			continue;
		}
		if (!out->last().assembly && line.endsWith(QChar('{')))
			depth++;
		out->last().body << lines[n];
	}
	if (inside)
	{
		problems->append({out->last().line, QObject::tr("the routine %1 is not closed: a } is missing").arg(out->last().name)});
		return false;
	}
	return true;
}

namespace
{

// The code of a body, whatever its spacing and comments.
QString essence(const QStringList &body, bool assembly)
{
	QStringList out;
	for (const QString &l : body)
	{
		const QString t = assembly ? l.trimmed() : Ucparse::withoutComment(l).trimmed();
		if (!t.isEmpty())
			out << t;
	}
	return out.join(QChar('\n'));
}

// <class>::name written with the routine's number, outside strings.
QString numbered(const QString &line, int classId, const QHash<QString, int> &numbers)
{
	static const QRegularExpression ref(QStringLiteral("\\b(\\d+)::(%1)").arg(identifier));
	QString out;
	int done = 0;
	auto it = ref.globalMatch(line);
	while (it.hasNext())
	{
		const QRegularExpressionMatch m = it.next();
		if (m.captured(1).toInt() != classId || !numbers.contains(m.captured(2)))
			continue;
		bool inString = false;
		for (int i = 0; i < m.capturedStart(); i++)
		{
			if (inString && line[i] == '\\')
				i++;
			else if (line[i] == '"')
				inString = !inString;
		}
		if (inString)
			continue;
		out += line.mid(done, m.capturedStart(2) - done) + QStringLiteral("%1").arg(numbers[m.captured(2)], 4, 16, QLatin1Char('0'));
		done = int(m.capturedEnd(2));
	}
	return out + line.mid(done);
}

int eventNumber(const QString &name)
{
	for (int e = 0; e < Ucode::EventCount; e++)
		if (!name.isEmpty() && Ucode::eventName(e) == name)
			return e;
	return -1;
}

}

QByteArray blankClass(const Usecode &u, int classId, const QString &name, QString *error)
{
	QByteArray base = u.file();
	if (classId < 0 || classId >= u.classCount())
	{
		if (error)
			*error = QObject::tr("class %1 is not in the file").arg(classId);
		return QByteArray();
	}
	// The table of record 1: 4 bytes of events and 9 of name a class.
	const int row = int(read32(base.constData() + 0x80 + 8)) + classId * 13;
	put32(base, row, 0);
	const QByteArray letters = name.toLatin1().left(8);
	for (int i = 0; i < 9; i++)
		base[row + 4 + i] = i < letters.size() ? letters[i] : '\0';
	QByteArray record;
	if (!name.isEmpty())
	{
		// As in most of the game's classes. It reads only the code after them.
		record = QByteArray(12 + 0x80, '\0');
		put32(record, 0, uint32_t(record.size() + 168));
		put32(record, 4, uint32_t(record.size()));
		put32(record, 8, uint32_t(record.size() + 86));
	}
	return Language::replaceUsecodeClasses(base, {{classId, record}}, error);
}

QString whyNotName(const Usecode &u, int classId, const QString &name)
{
	static const QRegularExpression form(QStringLiteral("^[A-Za-z][A-Za-z0-9_]{0,7}$"));
	if (!form.match(name).hasMatch())
		return QObject::tr("The name is a letter, then up to 7 letters, digits or _.");
	for (int k = 0; k < u.classCount(); k++)
		if (k != classId && u.className(k).compare(name, Qt::CaseInsensitive) == 0)
			return QObject::tr("Class %1 has that name.").arg(k);
	return QString();
}

QByteArray newClass(const Usecode &u, int classId, const QString &name, int event, QString *error)
{
	auto no = [&](const QString &why) {
		if (error)
			*error = why;
		return QByteArray();
	};
	if (u.hasClass(classId))
		return no(QObject::tr("Class %1 has code already.").arg(classId));
	if (const QString why = whyNotName(u, classId, name); !why.isEmpty())
		return no(why);
	if (Ucode::eventName(event).isEmpty())
		return no(QObject::tr("The game sends no event %1.").arg(event));
	const QByteArray blank = blankClass(u, classId, name, error);
	Usecode with;
	if (blank.isEmpty() || !with.setData(blank, error))
		return QByteArray();
	Result r;
	QVector<Problem> problems;
	const QString text = QStringLiteral("class %1 %2\n\nroutine %3 {\n    long arg_6;\n}\n").arg(classId).arg(name, Ucode::eventName(event));
	if (!apply(with, classId, text, &r, &problems))
		return no(problems.value(0).text);
	return r.file;
}

QVector<int> routines(const QByteArray &record)
{
	QVector<int> out;
	std::vector<Ucode::Instruction> ins;
	if (record.size() <= 12 + 0x80 || !Ucode::decode(record.mid(12), &ins, nullptr))
		return out;
	out << 0x80;
	for (const Ucode::Instruction &i : ins)
		if (i.op == 0x79 && i.at + i.size + 12 < record.size())
			out << i.at + i.size;
	return out;
}

QVector<Reference> references(const QByteArray &record)
{
	QVector<Reference> out;
	std::vector<Ucode::Instruction> ins;
	if (record.size() <= 12 + 0x80 || !Ucode::decode(record.mid(12), &ins, nullptr))
		return out;
	for (const Ucode::Instruction &i : ins)
		if (const int at = i.op == 0x11 || i.op == 0x58 ? i.at + 13 : i.op == 0x57 ? i.at + 15 : 0)
			out.append({at, read16(record.constData() + at), read16(record.constData() + at + 2)});
	return out;
}

QByteArray relink(const Usecode &u, const QHash<int, QVector<Piece>> &pieces, int *references, QString *error)
{
	auto fail = [&](const QString &why) {
		if (error)
			*error = why;
		return QByteArray();
	};
	// Of each class that changes: where its routines were and are.
	struct Span
	{
		int start, end, at, size;
		bool changed;
		QHash<int, int> moved;
	};
	struct Class
	{
		std::vector<Span> spans;	// in the old order
		QHash<int, int> added;		// a new routine's number: where it is
		QByteArray code;		// the new code, its references still the old ones
		int addedFrom = 0;		// where the new routines begin
		// Whether what is at a place in the new code is compiled: a new routine, or a changed one that does
		// not tell where its old instructions are.
		bool made(int at) const
		{
			for (const Span &s : spans)
				if (at >= s.at && at < s.at + s.size)
					return s.changed && s.moved.isEmpty();
			return at >= addedFrom;
		}
	};
	std::map<int, Class> classes;
	std::vector<Ucode::Instruction> ins;
	for (auto p = pieces.cbegin(); p != pieces.cend(); ++p)
	{
		const QByteArray old = u.code(p.key());
		if (!Ucode::decode(old, &ins, error))
			return QByteArray();
		Class &c = classes[p.key()];
		c.code = old.left(0x80);
		int start = 0x80;
		QSet<int> placed;
		for (const Ucode::Instruction &i : ins)
		{
			if (i.op != 0x79 && &i != &ins.back())
				continue;
			const int end = i.at + i.size;
			Span s{start, end, int(c.code.size()), 0, false, {}};
			QByteArray code = old.mid(start, end - start);
			for (const Piece &piece : p.value())
				if (!piece.added && piece.start == start)
				{
					code = piece.code;
					s.changed = true;
					s.moved = piece.moved;
					placed.insert(start);
				}
			s.size = int(code.size());
			c.code += code;
			c.spans.push_back(s);
			start = end;
		}
		c.addedFrom = int(c.code.size());
		for (const Piece &piece : p.value())
		{
			if (piece.added)
			{
				c.added.insert(piece.start, int(c.code.size()));
				if (piece.event >= 0)
					put32(c.code, piece.event * 4, uint32_t(piece.start) | 0x80000000u);	// marked: made right below
				c.code += piece.code;
			}
			else if (!placed.contains(piece.start))
				return fail(QObject::tr("class %1 has no routine at %2").arg(p.key()).arg(piece.start, 4, 16, QLatin1Char('0')));
		}
		if (c.code.size() + 12 > 0xffff)
			return fail(QObject::tr("class %1 would be %2 bytes; a class must stay under 64K").arg(p.key()).arg(c.code.size() + 12));
	}

	QString bad;
	auto where = [&](int cls, int offset) {
		const auto c = classes.find(cls);
		if (c == classes.end())
			return offset;
		const auto a = c->second.added.constFind(offset);
		if (a != c->second.added.constEnd())
			return *a;
		for (const Span &s : c->second.spans)
			if (offset >= s.start && offset < s.end)
			{
				if (s.changed && offset != s.start)
				{
					if (const auto m = s.moved.constFind(offset - s.start); m != s.moved.constEnd())
						return s.at + *m;
					break;
				}
				return s.at + (offset - s.start);
			}
		// A class made from nothing (blankClass) begins with its first routine, where it always did.
		if (c->second.spans.empty() && offset == 0x80)
			return offset;
		bad = QObject::tr("something refers to %1::%2, which is inside a routine that changed").arg(cls).arg(offset, 4, 16, QLatin1Char('0'));
		return offset;
	};

	int moved = 0;
	QHash<int, QByteArray> records;
	QByteArray base = u.file();
	for (int k = 0; k < u.classCount(); k++)
	{
		if (!u.hasClass(k))
			continue;
		const auto c = classes.find(k);
		const QByteArray record = u.record(k);
		QByteArray code = c != classes.end() ? c->second.code : record.mid(12);
		const int movedBefore = moved;
		if (!Ucode::decode(code, &ins, error))
			return QByteArray();
		auto word = [&](int at) { return int(read16(code.constData() + at)); };
		for (const Ucode::Instruction &i : ins)
		{
			if (i.op == 0x11 || i.op == 0x57)
			{
				const int at = i.at + (i.op == 0x11 ? 1 : 3);
				const int to = where(word(at), word(at + 2));
				if (to != word(at + 2))
				{
					put16(code, at + 2, to);
					moved++;
				}
			}
			else if (i.op == 0x58)
			{
				// Spawn inline: class, the routine's start, and how far into it.
				const int start = word(i.at + 3), delta = int16_t(word(i.at + 5));
				const int s = where(word(i.at + 1), start);
				// Code compiled here says where its own blocks are by itself.
				const int to = c != classes.end() && c->second.made(i.at) ? s + delta : where(word(i.at + 1), start + delta);
				if (s != start || to - s != delta)
				{
					put16(code, i.at + 3, s);
					put16(code, i.at + 5, to - s);
					moved++;
				}
			}
		}
		if (c != classes.end())
		{
			uint32_t added = 0;
			for (int e = 0; e < 32; e++)
				if (const uint32_t off = read32(code.constData() + e * 4))
				{
					if (off & 0x80000000u)
						added |= 1u << e;
					put32(code, e * 4, uint32_t(where(k, int(off & 0x7fffffffu))));
				}
			if (added)
			{
				// The table the game asks which events a class has (record 1): 13 bytes a class.
				const int table = int(read32(base.constData() + 0x80 + 8));
				put32(base, table + k * 13, read32(base.constData() + table + k * 13) | added);
			}
		}
		if (!bad.isEmpty())
			return fail(bad);
		if (c == classes.end() && moved == movedBefore)
			continue;
		// The three numbers before the code all move with its size.
		const int64_t delta = int64_t(code.size()) + 12 - record.size();
		QByteArray made(12, '\0');
		for (int f = 0; f < 3; f++)
			put32(made, f * 4, uint32_t(int64_t(read32(record.constData() + f * 4)) + delta));
		records.insert(k, made + code);
	}
	if (references)
		*references = moved;
	return Language::replaceUsecodeClasses(base, records, error);
}

// Why the game would not keep going with a routine, or this editor could not show it again; empty when all is
// well. had: the routine it was.
static QString notKept(const QByteArray &record, int classId, const Ucast::Block &tree, const Uccomp::Signatures &sigs, const Ucdecomp::Routine *had)
{
	constexpr int At = 0x80;
	QString error;
	QByteArray alone = record.left(12) + QByteArray(At, '\0') + Uccomp::compile(tree, &sigs, &error, nullptr, classId, At);
	alone[12] = char(At);
	QVector<Ucdecomp::Routine> made;
	if (!Ucdecomp::decompile(alone, classId, &made, &error) || made.size() != 1)
		return QObject::tr("this makes code that cannot be read back: %1").arg(error);
	if (!made.first().lifted)
		return QObject::tr("this makes code that cannot be shown as a script again (%1)").arg(made.first().why);
	auto grows = [classId](const QByteArray &code, int from, int to) {
		QVector<Ucasm::Insn> all, own;
		if (!Ucasm::decodeInsns(code.mid(12), &all, nullptr))
			return false;
		for (const Ucasm::Insn &i : all)
			if (i.at >= from && i.at < to)
				own << i;
		return Ucstack::routine(own, 0, int(own.size()), classId).grows;
	};
	if (grows(alone, At, int(alone.size())) && !(had && grows(record, had->start, had->end)))
		return QObject::tr("a loop in it leaves something on the game's stack at every turn: a `push` or a call in a jump out of the loop");
	return QString();
}

bool apply(const Usecode &u, int classId, const QString &text, Result *out, QVector<Problem> *problems)
{
	*out = Result();
	problems->clear();
	const QByteArray record = u.record(classId);
	QVector<Ucdecomp::Routine> had;
	QString error;
	if (!Ucdecomp::decompile(record, classId, &had, &error))
	{
		problems->append({0, error});
		return false;
	}
	QVector<Section> sections;
	if (!cut(text, classId, &sections, problems))
		return false;

	QHash<int, const Ucdecomp::Routine *> byStart;
	QHash<QString, int> numbers;	// what each name stands for in <class>::name
	for (const Ucdecomp::Routine &r : had)
	{
		byStart.insert(r.start, &r);
		numbers.insert(r.name, r.start);
	}
	static const QRegularExpression offsetLike(QStringLiteral("^[0-9a-f]{4}$"));
	QSet<int> seen;
	int next = 0xfff0;
	for (Section &s : sections)
	{
		// A new routine's own comment can look like an offset ("// fade in").
		if (s.start >= 0 && !byStart.contains(s.start) && !numbers.contains(s.name))
			s.start = -1;
		if (s.start >= 0)
		{
			const Ucdecomp::Routine *r = byStart.value(s.start);
			if (!r)
				problems->append({s.line, QObject::tr("the class has no routine at %1; a new routine has no // offset")
					.arg(s.start, 4, 16, QLatin1Char('0'))});
			else if (r->name != s.name)
				problems->append({s.line, QObject::tr("the routine at %1 is called %2").arg(s.start, 4, 16, QLatin1Char('0')).arg(r->name)});
			else if (seen.contains(s.start))
				problems->append({s.line, QObject::tr("%1 is here twice; a new routine has no // offset").arg(s.name)});
			seen.insert(s.start);
			continue;
		}
		if (numbers.contains(s.name))
			problems->append({s.line, QObject::tr("the class already has a routine %1. A changed one keeps its // offset").arg(s.name)});
		else if (offsetLike.match(s.name).hasMatch())
			problems->append({s.line, QObject::tr("%1 could be an offset; give the routine another name").arg(s.name)});
		else if (s.assembly)
			problems->append({s.line, QObject::tr("a new routine cannot be assembly")});
		else
		{
			while (byStart.contains(next))
				next--;
			numbers.insert(s.name, next--);
		}
	}
	for (const Ucdecomp::Routine &r : had)
		if (!seen.contains(r.start))
			problems->append({0, QObject::tr("the routine %1 (// %2) is missing: a routine can be emptied, not taken away").arg(r.name)
				.arg(r.start, 4, 16, QLatin1Char('0'))});
	if (!problems->isEmpty())
		return false;

	// What the calls in this text can count on: the file's routines, and the new ones.
	Uccomp::Signatures sigs;
	bool have = false;
	struct Job
	{
		const Section *section;
		Ucast::Block tree;
	};
	std::vector<Job> jobs;
	QVector<Piece> pieces;
	for (const Section &s : sections)
	{
		const Ucdecomp::Routine *r = s.start >= 0 ? byStart.value(s.start) : nullptr;
		if (r && essence(s.body, s.assembly || !r->lifted) == essence(r->text.split(QChar('\n')), !r->lifted) && s.assembly == !r->lifted)
			continue;
		if (r && !r->lifted)
		{
			problems->append({s.line, QObject::tr("%1 is only shown as assembly (%2) and cannot be changed here").arg(s.name, r->why)});
			continue;
		}
		if (s.assembly)
		{
			problems->append({s.line, QObject::tr("%1 is not assembly").arg(s.name)});
			continue;
		}
		if (!have)
			sigs = Uccomp::signatures(u);
		have = true;
		Job job{&s, {}};
		QStringList body;
		for (const QString &l : s.body)
			body << numbered(l, classId, numbers);
		int line = 0;
		if (!Ucparse::parseBlock(body.join(QChar('\n')), &job.tree, &error, &line))
		{
			problems->append({s.line + line, error});
			continue;
		}
		// Without a frame a routine would use its caller's locals and arguments.
		bool framed = false;
		for (const Ucast::S &st : job.tree)
			framed |= st->kind == Ucast::Stmt::Decl && st->lhs == QLatin1String("frame");
		if (!framed && (!r || r->hasFrame))
		{
			Ucast::S f = Ucast::stmt(Ucast::Stmt::Decl);
			f->lhs = QStringLiteral("frame");
			f->text = QString::number(Uccomp::localBytes(job.tree));
			job.tree.insert(job.tree.begin(), f);
		}
		const int number = r ? r->start : numbers.value(s.name);
		Uccomp::Signatures::Args &args = sigs.routines[Uccomp::routineKey(classId, number)];
		const int needs = Uccomp::argumentBytes(job.tree);
		const int event = eventNumber(s.name);
		// The game starts an event with the object's address and one long.
		const int given = event >= 0 ? 8 : r ? std::max(args.passed, args.needs) : needs;
		if (needs > given)
		{
			problems->append({s.line, event >= 0
				? QObject::tr("an event has two arguments, `long arg_6;` (the object) and `long arg_10;`; this one uses more")
				: QObject::tr("%1 uses %2 bytes of arguments, but what calls it passes %3. Make a new routine for more").arg(s.name).arg(needs).arg(given)});
			continue;
		}
		args.needs = r ? std::min(needs, given) : needs;
		args.passed = std::max(args.passed, args.needs);
		args.borrows = !r && Uccomp::borrows(job.tree);
		jobs.push_back(std::move(job));
	}
	auto r0 = [&](const Section &s) { return s.start >= 0 ? byStart.value(s.start) : nullptr; };
	for (const Job &job : jobs)
	{
		const Section &s = *job.section;
		int line = 0;
		Piece p;
		p.added = s.start < 0;
		p.start = p.added ? numbers.value(s.name) : s.start;
		p.event = p.added ? eventNumber(s.name) : -1;
		p.code = Uccomp::compile(job.tree, &sigs, &error, &line, classId, p.start);
		if (p.code.isEmpty())
		{
			problems->append({s.line + line, error});
			continue;
		}
		if (const QString why = notKept(u.record(classId), classId, job.tree, sigs, r0(s)); !why.isEmpty())
		{
			problems->append({s.line, why});
			continue;
		}
		pieces.append(p);
		(p.added ? out->added : out->changed) << s.name;
	}
	std::sort(problems->begin(), problems->end(), [](const Problem &a, const Problem &b) { return a.line < b.line; });
	if (!problems->isEmpty())
		return false;
	out->sizeBefore = out->sizeAfter = int(record.size());
	out->file = u.file();
	if (pieces.isEmpty())
		return true;
	out->file = relink(u, {{classId, pieces}}, &out->references, &error);
	if (out->file.isEmpty())
	{
		problems->append({0, error});
		return false;
	}
	Usecode after;
	if (!after.setData(out->file, &error))
	{
		problems->append({0, error});
		return false;
	}
	if (const Ucstack::File::Process most = Ucstack::File(after).deepest(); most.bytes > Ucstack::Size && most.bytes > Ucstack::File(u).deepest().bytes)
	{
		// Said at the routine of this text that is in it, the deepest first.
		QVector<Ucdecomp::Routine> now;
		Ucdecomp::decompile(after.record(classId), classId, &now, nullptr);
		int line = 0;
		for (const auto &[c, at] : most.path)
			for (const Ucdecomp::Routine &r : now)
				for (const Section &s : sections)
					if (c == classId && r.start == at && r.name == s.name && (out->changed + out->added).contains(s.name))
						line = s.line;
		if (!line)
			for (const Section &s : sections)
				if (!line && (out->changed + out->added).contains(s.name))
					line = s.line;
		problems->append({line, QObject::tr("%1 would take %2 bytes of the game's stack, with the %n routine(s) it calls: there are %3. Use fewer locals, "
			"shorter lists or fewer calls inside calls", nullptr, int(most.path.size()) - 1).arg(most.name).arg(most.bytes).arg(int(Ucstack::Size))});
		return false;
	}
	for (const Piece &p : pieces)
	{
		int old = 0;
		if (!p.added)
			old = byStart[p.start]->end - p.start;
		out->sizeAfter += int(p.code.size()) - old;
	}
	return true;
}

}
