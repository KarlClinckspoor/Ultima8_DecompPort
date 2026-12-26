#include "data/ucpatch.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QObject>
#include <QSet>

#include <algorithm>
#include <cstring>
#include <vector>

#include "data/uclink.h"
#include "data/ucode.h"
#include "data/usecode.h"

namespace Ucpatch
{

namespace
{

enum { End = 0x79, PushString = 0x0d, SpawnInline = 0x58, NoTarget = -1, Outside = -2, HashBytes = 4 };

// Where a branch's distance is in its operands, or -1.
int branchAt(int op)
{
	return op == 0x51 || op == 0x52 ? 0 : op == 0x75 || op == 0x76 ? 2 : -1;
}

// Where a call or spawn's class is in its operands (its routine is the word after), or -1.
int referenceAt(int op)
{
	return op == 0x11 || op == SpawnInline ? 0 : op == 0x57 ? 2 : -1;
}

struct Insn
{
	int op = 0;
	QByteArray args;	// with zeros where the branch, routine and place are
	QByteArray text;	// a string's
	int to = NoTarget;	// a branch's instruction (as many as there are: the routine's end)
	int cls = -1, routine = -1;	// what it calls
	int at = 0, size = 0;	// in the routine's bytes
};

struct Routine
{
	int start = 0;
	QByteArray bytes;
	std::vector<Insn> insns;
	bool odd = false;	// it branches out of itself, or into an instruction
	bool lost = false;	// it calls what is no routine's start
};

QByteArray shortHash(const QByteArray &bytes)
{
	return QCryptographicHash::hash(bytes, QCryptographicHash::Sha1).left(HashBytes);
}

// An instruction without its text and places. Line numbers are only for a debugger.
QByteArray key(const Insn &i)
{
	QByteArray b(1, char(i.op));
	if (i.op != 0x5b && i.op != 0x5c)
		b += i.args;
	if (i.cls >= 0)
		b += QByteArray::number(i.cls) + ':' + QByteArray::number(i.routine);
	return shortHash(b);
}

void put16(QByteArray &b, int at, int v)
{
	b[at] = char(v & 0xff);
	b[at + 1] = char(v >> 8 & 0xff);
}

// The classes of a file, their routines found when asked for.
class Classes
{
public:
	explicit Classes(const QVector<QByteArray> &records) : records_(records) {}
	const QVector<int> &starts(int cls)
	{
		auto i = starts_.find(cls);
		if (i == starts_.end())
			i = starts_.insert(cls, Uclink::routines(records_.value(cls + 2)));
		return *i;
	}
	QByteArray record(int cls) const { return records_.value(cls + 2); }
	bool routines(int cls, std::vector<Routine> *out)
	{
		const QByteArray code = record(cls).mid(12);
		std::vector<Ucode::Instruction> ins;
		out->clear();
		if (code.size() <= 0x80 || !Ucode::decode(code, &ins, nullptr) || ins.empty() || ins.back().op != End)
			return false;
		size_t first = 0;
		for (size_t n = 0; n < ins.size(); n++)
		{
			if (ins[n].op != End)
				continue;
			Routine r;
			r.start = ins[first].at;
			r.bytes = code.mid(r.start, ins[n].at + ins[n].size - r.start);
			QHash<int, int> places;
			for (size_t k = first; k <= n; k++)
				places.insert(ins[k].at, int(k - first));
			places.insert(r.start + int(r.bytes.size()), int(n + 1 - first));
			auto word = [&](int at) { return int(read16(code.constData() + at)); };
			for (size_t k = first; k <= n; k++)
			{
				const Ucode::Instruction &c = ins[k];
				Insn i;
				i.op = c.op;
				i.at = c.at - r.start;
				i.size = c.size;
				if (c.op == PushString)
					i.text = code.mid(c.at + 3, c.size - 4);
				else
					i.args = code.mid(c.at + 1, c.size - 1);
				if (const int b = branchAt(c.op); b >= 0)
				{
					i.to = places.value(c.at + c.size + int16_t(word(c.at + 1 + b)), Outside);
					if (i.to == Outside)
						r.odd = true;
					else
						put16(i.args, b, 0);
				}
				if (const int a = referenceAt(c.op); a >= 0)
				{
					const int start = word(c.at + 1 + a + 2);
					i.cls = word(c.at + 1 + a);
					i.routine = int(starts(i.cls).indexOf(start));
					if (i.routine < 0)
						r.odd = r.lost = true;
					put16(i.args, a, 0);
					put16(i.args, a + 2, 0);
					if (c.op == SpawnInline)
					{
						i.to = i.cls == cls && start == r.start ? places.value(start + int16_t(word(c.at + 5)), Outside) : Outside;
						if (i.to == Outside)
							r.odd = true;
						put16(i.args, 4, 0);
					}
				}
				r.insns.push_back(i);
			}
			out->push_back(r);
			first = n + 1;
		}
		return true;
	}

private:
	const QVector<QByteArray> &records_;
	QHash<int, QVector<int>> starts_;
};

// What instructions are matched by: all but the text, and the text.
struct Token
{
	QByteArray key, text;
	bool string = false;
	bool same(const Token &o) const { return key == o.key; }
	bool exact(const Token &o) const { return key == o.key && text == o.text; }
};

std::vector<Token> tokens(const std::vector<Insn> &insns)
{
	std::vector<Token> out;
	for (const Insn &i : insns)
		out.push_back({key(i), i.op == PushString ? shortHash(i.text) : QByteArray(), i.op == PushString});
	return out;
}

// For each of a, its place in b or -1: in order, as many as can be, those with the same text rather.
// exact: only those. False when the two are too long to compare.
bool align(const std::vector<Token> &a, const std::vector<Token> &b, bool exact, std::vector<int> *out)
{
	auto worth = [&](size_t i, size_t j) { return a[i].exact(b[j]) ? 3 : !exact && a[i].same(b[j]) ? 2 : 0; };
	out->assign(a.size(), -1);
	bool all = a.size() == b.size();
	for (size_t i = 0; all && i < a.size(); i++)
		all = worth(i, i) != 0;
	size_t a0 = 0, b0 = 0, a1 = a.size(), b1 = b.size();
	while (a0 < a1 && b0 < b1 && (all || a[a0].exact(b[b0])))
		(*out)[a0++] = int(b0++);
	while (a0 < a1 && b0 < b1 && a[a1 - 1].exact(b[b1 - 1]))
		(*out)[--a1] = int(--b1);
	const size_t n = a1 - a0, m = b1 - b0;
	if (!n || !m)
		return true;
	if (n * m > 150000000)
		return false;
	std::vector<uint16_t> best((n + 1) * (m + 1), 0);
	auto at = [&](size_t i, size_t j) -> uint16_t & { return best[i * (m + 1) + j]; };
	for (size_t i = n; i-- > 0;)
		for (size_t j = m; j-- > 0;)
		{
			const int w = worth(a0 + i, b0 + j);
			at(i, j) = std::max({at(i + 1, j), at(i, j + 1), uint16_t(w ? at(i + 1, j + 1) + w : 0)});
		}
	for (size_t i = 0, j = 0; i < n && j < m;)
	{
		const int w = worth(a0 + i, b0 + j);
		if (w && at(i, j) == at(i + 1, j + 1) + w)
		{
			(*out)[a0 + i] = int(b0 + j);
			i++, j++;
		}
		else if (at(i, j) == at(i + 1, j))
			i++;
		else
			j++;
	}
	return true;
}

struct Edit
{
	int at = 0, take = 0;
	std::vector<Insn> put;		// to: an instruction of the old routine; in: of all that is put in
	QVector<QByteArray> had;	// the hash of each text taken out
	int first = 0;			// the number of put[0] among all that is put in
	bool textOnly() const
	{
		if (take != int(put.size()))
			return false;
		return std::all_of(put.begin(), put.end(), [](const Insn &i) { return i.op == PushString; }) && had.size() == take;
	}
};

// Branches of what is put in: to >= 0 is the old routine's instruction; the others are below this.
enum { PutBase = 1 << 20, NewRoutine = 1 << 20 };

QJsonObject insnToJson(const Insn &i)
{
	QJsonObject o{{"op", i.op}};
	if (i.op == PushString)
		o["text"] = QString::fromLatin1(i.text.toBase64());
	else if (!i.args.isEmpty())
		o["args"] = QString::fromLatin1(i.args.toHex());
	if (i.to >= PutBase)
		o["in"] = i.to - PutBase;
	else if (i.to >= 0)
		o["to"] = i.to;
	if (i.cls >= 0)
	{
		o["class"] = i.cls;
		if (i.routine >= NewRoutine)
			o["new"] = i.routine - NewRoutine;
		else
			o["r"] = i.routine;
	}
	return o;
}

bool insnFromJson(const QJsonObject &o, Insn *i)
{
	i->op = o["op"].toInt(-1);
	if (i->op < 0 || i->op > 0xff)
		return false;
	if (i->op == PushString)
	{
		i->text = QByteArray::fromBase64(o["text"].toString().toLatin1());
		return i->text.size() <= 0xffff;
	}
	i->args = QByteArray::fromHex(o["args"].toString().toLatin1());
	if (i->args.size() != (i->op == 0x5c ? 11 : Ucode::operandBytes(uint8_t(i->op))))
		return false;
	if (branchAt(i->op) >= 0 || i->op == SpawnInline)
	{
		i->to = o.contains("in") ? o["in"].toInt(-1) : o["to"].toInt(-1);
		if (i->to < 0 || i->to >= PutBase)
			return false;
		if (o.contains("in"))
			i->to += PutBase;
	}
	if (referenceAt(i->op) >= 0)
	{
		i->cls = o["class"].toInt(-1);
		i->routine = o.contains("new") ? o["new"].toInt(-1) : o["r"].toInt(-1);
		if (i->cls < 0 || i->cls > 0xffff || i->routine < 0 || i->routine >= NewRoutine)
			return false;
		if (o.contains("new"))
			i->routine += NewRoutine;
	}
	return true;
}

// The edits that make one routine of the other.
bool compare(const Routine &was, const Routine &is, std::vector<Edit> *out)
{
	const std::vector<Token> a = tokens(was.insns), b = tokens(is.insns);
	std::vector<int> to;
	out->clear();
	if (!align(a, b, true, &to))
		return false;
	// A branch both have must go to the same place; if not it is changed. Places move as more is changed.
	std::vector<int> from;
	for (bool again = true; again;)
	{
		again = false;
		from.assign(b.size(), -1);
		for (size_t i = 0; i < to.size(); i++)
			if (to[i] >= 0)
				from[size_t(to[i])] = int(i);
		auto moved = [&](int t) {	// where the old routine's instruction is in the new one
			if (t == int(to.size()))
				return int(b.size());
			if (to[size_t(t)] >= 0)
				return to[size_t(t)];
			while (t > 0 && to[size_t(t - 1)] < 0)
				t--;
			return t ? to[size_t(t - 1)] + 1 : 0;
		};
		for (size_t i = 0; i < to.size(); i++)
			if (to[i] >= 0 && was.insns[i].to != NoTarget && moved(was.insns[i].to) != is.insns[size_t(to[i])].to)
			{
				to[i] = -1;
				again = true;
			}
	}
	int count = 0;
	std::vector<int> number(b.size(), -1);
	for (size_t j = 0; j < b.size(); j++)
		if (from[j] < 0)
			number[j] = count++;
	size_t i = 0, j = 0;
	while (i < a.size() || j < b.size())
	{
		if (i < a.size() && to[i] == int(j))
		{
			i++, j++;
			continue;
		}
		Edit e;
		e.at = int(i);
		for (; i < a.size() && to[i] < 0; i++)
			if (a[i].string)
				e.had << a[i].text;
		e.take = int(i) - e.at;
		for (; j < b.size() && from[j] < 0; j++)
		{
			Insn p = is.insns[j];
			if (p.to >= 0)
				p.to = p.to == int(b.size()) ? int(a.size()) : from[size_t(p.to)] >= 0 ? from[size_t(p.to)] : PutBase + number[size_t(p.to)];
			if (p.op == SpawnInline && p.to >= PutBase)
				return false;
			e.put.push_back(p);
		}
		out->push_back(e);
	}
	return true;
}

bool isWas(const Routine &a, const Routine &b)
{
	if (a.insns.size() != b.insns.size())
		return false;
	for (size_t i = 0; i < a.insns.size(); i++)
	{
		const Insn &x = a.insns[i], &y = b.insns[i];
		if (x.op != y.op || x.args != y.args || x.text != y.text || x.to != y.to || x.cls != y.cls || x.routine != y.routine)
			return false;
	}
	return true;
}

// Which routine of the class an event starts: -1 none, -2 a place inside one.
int eventRoutine(const QByteArray &record, int event, const std::vector<Routine> &routines)
{
	const int at = int(read32(record.constData() + 12 + event * 4));
	if (!at)
		return -1;
	for (size_t n = 0; n < routines.size(); n++)
		if (routines[n].start == at)
			return int(n);
	return -2;
}

QByteArray rowOf(const QByteArray &table, int cls)
{
	return table.mid(cls * 13, 13);
}

}

QJsonObject make(int classId, const QVector<QByteArray> &was, const QVector<QByteArray> &is)
{
	Classes before(was), after(is);
	std::vector<Routine> a, b;
	const QByteArray x = before.record(classId), y = after.record(classId);
	if (!before.routines(classId, &a) || !after.routines(classId, &b) || b.size() < a.size())
		return {};
	for (int f = 0; f < 3; f++)	// the three numbers before the code go with its size
		if (qint64(read32(x.constData() + f * 4)) - x.size() != qint64(read32(y.constData() + f * 4)) - y.size())
			return {};
	const int had = int(a.size());
	// A routine added to a class, this one or another, is known by its number among the new ones.
	auto named = [&](std::vector<Insn> &insns) {
		for (Insn &i : insns)
			if (i.cls >= 0)
				if (const int old = int(before.starts(i.cls).size()); old && i.routine >= old)
					i.routine += NewRoutine - old;
	};
	QHash<int, int> events;		// new routine: event
	quint32 bits = 0;
	for (int e = 0; e < Ucode::EventCount; e++)
	{
		const int p = eventRoutine(x, e, a), q = eventRoutine(y, e, b);
		if (p == q && p != -2)
			continue;
		if (p != -1 || q < had || events.contains(q))
			return {};
		events.insert(q, e);
		bits |= 1u << e;
	}
	QByteArray wanted = rowOf(was.value(1), classId);
	if (wanted.size() != 13)
		return {};
	const quint32 all = read32(wanted.constData()) | bits;
	put16(wanted, 0, int(all & 0xffff));
	put16(wanted, 2, int(all >> 16));
	if (wanted != rowOf(is.value(1), classId))
		return {};

	QJsonArray patches, added;
	for (int n = 0; n < had; n++)
	{
		if (isWas(a[size_t(n)], b[size_t(n)]))
		{
			if (a[size_t(n)].lost && a[size_t(n)].bytes != b[size_t(n)].bytes)
				return {};
			continue;
		}
		std::vector<Edit> edits;
		if (a[size_t(n)].odd || b[size_t(n)].odd)
			return {};
		named(b[size_t(n)].insns);
		if (!compare(a[size_t(n)], b[size_t(n)], &edits))
			return {};
		QByteArray code, texts;
		for (const Token &t : tokens(a[size_t(n)].insns))
		{
			code += t.key;
			texts += t.text;
		}
		QJsonArray list;
		for (const Edit &e : edits)
		{
			QJsonObject o{{"at", e.at}, {"take", e.take}};
			QJsonArray put, texts;
			for (const Insn &i : e.put)
				put.append(insnToJson(i));
			for (const QByteArray &t : e.had)
				texts.append(QString::fromLatin1(t.toHex()));
			o["put"] = put;
			if (!texts.isEmpty())
				o["had"] = texts;
			list.append(o);
		}
		QJsonObject r{{"r", n}, {"code", QString::fromLatin1(code.toBase64())}, {"edits", list}};
		if (!texts.isEmpty())
			r["texts"] = QString::fromLatin1(texts.toBase64());
		patches.append(r);
	}
	for (size_t n = size_t(had); n < b.size(); n++)
	{
		if (b[n].odd)
			return {};
		named(b[n].insns);
		QJsonArray put;
		for (Insn i : b[n].insns)
		{
			if (i.op == SpawnInline)
				return {};
			if (i.to >= 0)
				i.to += PutBase;
			put.append(insnToJson(i));
		}
		QJsonObject o{{"put", put}};
		if (events.contains(int(n)))
			o["event"] = events[int(n)];
		added.append(o);
	}
	QJsonObject out{{"routines", had}, {"patches", patches}};
	if (!added.isEmpty())
		out["added"] = added;
	return out;
}

QByteArray row(const QJsonObject &patch, QByteArray row)
{
	if (row.size() != 13)
		return row;
	quint32 bits = read32(row.constData());
	for (const QJsonValue &v : patch["added"].toArray())
		if (const int e = v.toObject()["event"].toInt(-1); e >= 0 && e < Ucode::EventCount)
			bits |= 1u << e;
	put16(row, 0, int(bits & 0xffff));
	put16(row, 2, int(bits >> 16));
	return row;
}

QByteArray apply(const QByteArray &file, const QHash<int, QJsonObject> &patches, const QVector<QByteArray> &original,
	QHash<int, Outcome> *outcomes, QString *error)
{
	Usecode u;
	if (!u.setData(file, error))
		return QByteArray();
	QVector<QByteArray> records(2);
	for (int c = 0; c < u.classCount(); c++)
		records << u.record(c);
	Classes now(records), sold(original);

	struct Added
	{
		std::vector<Insn> insns;
		int event = -1;
		int number = 0;		// what calls it use: where it starts, or for Uclink::relink
		bool there = false;
	};
	struct Class
	{
		std::vector<Routine> routines;
		std::vector<Added> added;
		int had = 0;
		bool changed = false;
	};
	QHash<int, Class> classes;
	auto damaged = [&](int c) { (*outcomes)[c] = {Result::Damaged, 0, QString(), {}, 0}; };
	auto clash = [&](int c, const QString &why) { (*outcomes)[c] = {Result::Clash, 0, why, {}, 0}; };

	// The new routines first: any class may call them.
	for (auto p = patches.cbegin(); p != patches.cend(); ++p)
	{
		Class c;
		c.had = p.value()["routines"].toInt();
		if (!now.routines(p.key(), &c.routines) || int(c.routines.size()) < c.had || c.had < 1)
		{
			clash(p.key(), QObject::tr("the class has other routines here"));
			continue;
		}
		int next = 0xfff0;
		QSet<int> taken;
		bool good = true;
		for (const QJsonValue &v : p.value()["added"].toArray())
		{
			Added a;
			a.event = v.toObject()["event"].toInt(-1);
			for (const QJsonValue &i : v.toObject()["put"].toArray())
			{
				Insn insn;
				good = good && insnFromJson(i.toObject(), &insn);
				a.insns.push_back(insn);
			}
			if (!good || a.insns.empty() || a.insns.back().op != End || a.event >= Ucode::EventCount)
			{
				good = false;
				break;
			}
			// Another mod, or this one before, may have added the same.
			for (int n = c.had; n < int(c.routines.size()) && !a.there; n++)
			{
				const std::vector<Insn> &have = c.routines[size_t(n)].insns;
				bool same = have.size() == a.insns.size() && !taken.contains(n)
					&& (a.event < 0 || eventRoutine(now.record(p.key()), a.event, c.routines) == n);
				for (size_t i = 0; same && i < have.size(); i++)
				{
					const Insn &x = have[i], &y = a.insns[i];
					same = x.op == y.op && x.args == y.args && x.text == y.text && x.cls == y.cls && (y.routine >= NewRoutine || x.routine == y.routine)
						&& (y.to < 0 ? x.to == y.to : x.to == y.to - PutBase);
				}
				if (same)
				{
					a.there = true;
					a.number = c.routines[size_t(n)].start;
					taken.insert(n);
				}
			}
			if (!a.there)
			{
				if (a.event >= 0 && eventRoutine(now.record(p.key()), a.event, c.routines) != -1)
				{
					clash(p.key(), QObject::tr("the class has another routine for the event %1 here").arg(Ucode::eventName(a.event)));
					break;
				}
				while (now.starts(p.key()).contains(next))
					next--;
				a.number = next--;
				c.changed = true;
			}
			c.added.push_back(a);
		}
		if (!good)
			damaged(p.key());
		if (!outcomes->contains(p.key()))
			classes.insert(p.key(), c);
	}

	// Where the routine an instruction calls starts, as Uclink::relink is to be told it; -1: not there.
	auto placeOf = [&](const Insn &i) {
		if (i.routine >= NewRoutine)
		{
			const auto c = classes.constFind(i.cls);
			const size_t n = size_t(i.routine - NewRoutine);
			return c != classes.constEnd() && n < c->added.size() ? c->added[n].number : -1;
		}
		return now.starts(i.cls).value(i.routine, -1);
	};
	// Instructions to bytes. where: the instruction a branch goes to, by its to.
	auto encode = [&](const std::vector<Insn> &insns, const std::function<int(size_t)> &where, std::vector<int> *places, QString *why) {
		QByteArray out;
		places->clear();
		for (const Insn &i : insns)
		{
			places->push_back(int(out.size()));
			out += char(i.op);
			if (i.op == PushString)
			{
				QByteArray size(2, '\0');
				put16(size, 0, int(i.text.size()));
				out += size + i.text + '\0';
			}
			else
				out += i.args;
		}
		places->push_back(int(out.size()));
		for (size_t n = 0; n < insns.size(); n++)
		{
			const Insn &i = insns[n];
			if (const int b = branchAt(i.op); b >= 0)
			{
				const int far = (*places)[size_t(where(n))] - (*places)[n + 1];
				if (far < -32768 || far > 32767)
					*why = QObject::tr("a branch would be too far");
				put16(out, (*places)[n] + 1 + b, far);
			}
			if (const int a = referenceAt(i.op); a >= 0)
			{
				const int at = (*places)[n] + 1 + a, start = placeOf(i);
				if (start < 0)
					*why = QObject::tr("it calls a routine of class %1 that is not here").arg(i.cls);
				put16(out, at, i.cls);
				put16(out, at + 2, start);
			}
		}
		return out;
	};

	QHash<int, QVector<Uclink::Piece>> pieces;
	for (auto p = patches.cbegin(); p != patches.cend(); ++p)
	{
		if (!classes.contains(p.key()))
			continue;
		const Class &c = classes[p.key()];
		QVector<Uclink::Piece> made;
		Outcome result;
		QString why;
		bool good = true, done = c.changed, there = !c.added.empty() && !c.changed;
		std::vector<Routine> first;
		sold.routines(p.key(), &first);
		for (const QJsonValue &v : p.value()["patches"].toArray())
		{
			const QJsonObject o = v.toObject();
			const int n = o["r"].toInt(-1);
			const QByteArray code = QByteArray::fromBase64(o["code"].toString().toLatin1());
			const QByteArray texts = QByteArray::fromBase64(o["texts"].toString().toLatin1());
			if (n < 0 || n >= c.had || code.isEmpty() || code.size() % HashBytes)
			{
				good = false;
				break;
			}
			const QByteArray string = key(Insn{PushString, {}, {}, NoTarget, -1, -1, 0, 0});
			std::vector<Token> was;
			for (int i = 0, t = 0; i < code.size(); i += HashBytes)
			{
				Token k{code.mid(i, HashBytes), {}, false};
				k.string = k.key == string;
				if (k.string)
					k.text = texts.mid(HashBytes * t++, HashBytes);
				was.push_back(k);
			}
			std::vector<Edit> edits;
			int count = 0, last = -1;
			for (const QJsonValue &w : o["edits"].toArray())
			{
				Edit e;
				e.at = w.toObject()["at"].toInt(-1);
				e.take = w.toObject()["take"].toInt(-1);
				e.first = count;
				for (const QJsonValue &i : w.toObject()["put"].toArray())
				{
					Insn insn;
					good = good && insnFromJson(i.toObject(), &insn);
					// A new routine that is here already is one of the class's.
					if (const size_t k = size_t(insn.routine - NewRoutine); insn.routine >= NewRoutine && classes.contains(insn.cls))
						if (const std::vector<Added> &of = classes[insn.cls].added; k < of.size() && of[k].there)
							insn.routine = int(now.starts(insn.cls).indexOf(of[k].number));
					e.put.push_back(insn);
				}
				for (const QJsonValue &t : w.toObject()["had"].toArray())
					e.had << QByteArray::fromHex(t.toString().toLatin1());
				count += int(e.put.size());
				good = good && e.at > last && e.take >= 0 && qint64(e.at) + e.take <= qint64(was.size()) && (e.take || !e.put.empty());
				if (!good)
					break;
				last = e.at + e.take;
				edits.push_back(e);
			}
			for (const Edit &e : edits)
				for (const Insn &i : e.put)
					good = good && (i.to < 0 || (i.to >= PutBase ? i.to - PutBase < count : i.to <= int(was.size())));
			if (!good)
				break;

			// The routine as the mod leaves it, to see what is so already.
			std::vector<Token> is;
			std::vector<int> isOf(was.size() + 1, -1), isPut;	// the old routine's and what is put in, in it
			{
				size_t e = 0;
				for (size_t i = 0; i <= was.size(); i++)
				{
					if (e < edits.size() && size_t(edits[e].at) == i)
					{
						for (const Token &t : tokens(edits[e].put))
						{
							isPut.push_back(int(is.size()));
							is.push_back(t);
						}
						i += size_t(edits[e].take);
						e++;
					}
					isOf[i] = int(is.size());
					if (i < was.size())
						is.push_back(was[i]);
				}
			}
			const Routine &here = c.routines[size_t(n)];
			const std::vector<Token> have = tokens(here.insns);
			std::vector<int> wasAt, isAt;
			if (here.odd || !align(was, have, false, &wasAt) || !align(is, have, false, &isAt))
			{
				why = QObject::tr("a routine cannot be compared");
				break;
			}
			wasAt.push_back(int(have.size()));
			isAt.push_back(int(have.size()));
			std::vector<Token> soldTokens;
			if (size_t(n) < first.size())
				soldTokens = tokens(first[size_t(n)].insns);
			std::vector<int> soldAt;
			if (soldTokens.empty() || !align(was, soldTokens, false, &soldAt))
				soldAt.assign(was.size(), -1);

			auto oldPlace = [&](int k) { return wasAt[size_t(k)] >= 0 ? wasAt[size_t(k)] : isOf[size_t(k)] >= 0 ? isAt[size_t(isOf[size_t(k)])] : -1; };
			auto isThere = [&](const Edit &e) {
				const int start = e.at ? isOf[size_t(e.at - 1)] : -1, before = start < 0 ? -1 : isAt[size_t(start)];
				if (e.at && before < 0)
					return false;
				for (size_t k = 0; k <= e.put.size(); k++)
					if (isAt[size_t(start) + 1 + k] != before + 1 + int(k))
						return false;
				for (size_t k = 0; k < e.put.size(); k++)
				{
					const Insn &want = e.put[k], &got = here.insns[size_t(before + 1) + k];
					if (want.text != got.text)
						return false;
					if (want.to >= 0 && got.to != (want.to >= PutBase ? isAt[size_t(isPut[size_t(want.to - PutBase)])] : oldPlace(want.to)))
						return false;
				}
				return true;
			};
			struct Chosen
			{
				const Edit *edit;
				int at;
			};
			std::vector<Chosen> chosen;
			for (const Edit &e : edits)
			{
				if (isThere(e))
				{
					there = true;
					continue;
				}
				// All it takes out, and the instructions on both sides, must be here and together.
				const int before = e.at ? wasAt[size_t(e.at - 1)] : -1;
				bool ready = !e.at || before >= 0;
				for (int k = 0; ready && k <= e.take; k++)
					ready = wasAt[size_t(e.at + k)] == before + 1 + k;
				bool translated = false;
				for (int k = 0, t = 0; ready && k < e.take; k++)
				{
					if (!was[size_t(e.at + k)].string)
						continue;
					const QByteArray text = have[size_t(before + 1 + k)].text;
					if (text == e.had.value(t++))
						continue;
					// Another text than the mod's maker had: this language's own, or another mod's.
					translated = true;
					const int s = soldAt[size_t(e.at + k)];
					ready = s >= 0 && soldTokens[size_t(s)].text == text;
				}
				if (!ready)
				{
					why = QObject::tr("changed here too, in the same place (routine at %1)").arg(here.start, 4, 16, QLatin1Char('0'));
					break;
				}
				if (translated && e.textOnly())
				{
					result.left += e.take;
					continue;
				}
				chosen.push_back({&e, before + 1});
			}
			if (!why.isEmpty())
				break;
			if (chosen.empty())
				continue;

			// The routine here with the edits.
			std::vector<Insn> made2;
			std::vector<int> newOf(have.size() + 1, -1), putAt(size_t(count), -1);
			std::vector<bool> fresh;
			size_t e = 0;
			for (size_t i = 0; i <= have.size();)
			{
				if (e < chosen.size() && chosen[e].at == int(i))
				{
					const Edit &edit = *chosen[e++].edit;
					const int start = int(made2.size());
					for (size_t k = 0; k < edit.put.size(); k++)
					{
						putAt[size_t(edit.first) + k] = int(made2.size());
						made2.push_back(edit.put[k]);
						fresh.push_back(true);
					}
					for (int k = 0; k < edit.take; k++)
						newOf[i++] = start;
				}
				newOf[i] = int(made2.size());
				if (i < have.size())
				{
					made2.push_back(here.insns[i]);
					fresh.push_back(false);
				}
				i++;
			}
			auto where = [&](size_t k) {
				const int to = made2[k].to;
				int place = !fresh[k] ? newOf[size_t(to)] : to >= PutBase ? putAt[size_t(to - PutBase)] : -1;
				if (fresh[k] && to < PutBase)
					if (const int old = oldPlace(to); old >= 0)
						place = newOf[size_t(old)];
				if (place < 0)
				{
					why = QObject::tr("a branch leads to what was changed here too (routine at %1)").arg(here.start, 4, 16, QLatin1Char('0'));
					return 0;
				}
				return place;
			};
			std::vector<int> places;
			Uclink::Piece piece;
			piece.start = here.start;
			piece.code = encode(made2, where, &places, &why);
			// Uclink puts right where a spawn_inline goes: it is told by the old place.
			for (size_t i = 0; i < have.size(); i++)
				piece.moved.insert(here.insns[i].at, places[size_t(newOf[i])]);
			for (size_t k = 0; k < made2.size(); k++)
				if (made2[k].op == SpawnInline)
				{
					const int old = fresh[k] ? oldPlace(made2[k].to) : made2[k].to;
					if (old < 0 || old >= int(have.size()))
						why = QObject::tr("a branch leads to what was changed here too (routine at %1)").arg(here.start, 4, 16, QLatin1Char('0'));
					else
						put16(piece.code, places[k] + 5, here.insns[size_t(old)].at);
				}
			if (!why.isEmpty())
				break;
			made.append(piece);
			done = true;
		}
		for (const Added &a : c.added)
		{
			if (a.there || !good || !why.isEmpty())
				continue;
			for (const Insn &i : a.insns)
				good = good && (i.to < 0 || (i.to >= PutBase && i.to - PutBase <= int(a.insns.size())));
			if (!good)
				break;
			std::vector<int> places;
			Uclink::Piece piece;
			piece.start = a.number;
			piece.added = true;
			piece.event = a.event;
			piece.code = encode(a.insns, [&](size_t k) { return a.insns[k].to - PutBase; }, &places, &why);
			made.append(piece);
		}
		if (!good)
			damaged(p.key());
		else if (!why.isEmpty())
			clash(p.key(), why);
		else
		{
			for (const Added &a : c.added)
				result.added << (a.there ? now.starts(p.key()).indexOf(a.number) : int(c.routines.size()) + result.fresh++);
			result.result = done ? Result::Done : there ? Result::There : result.left ? Result::Left : Result::There;
			(*outcomes)[p.key()] = result;
			if (!made.isEmpty())
				pieces.insert(p.key(), made);
		}
	}
	for (const Outcome &o : std::as_const(*outcomes))
		if (o.result == Result::Clash || o.result == Result::Damaged)
			return QByteArray();
	return pieces.isEmpty() ? QByteArray() : Uclink::relink(u, pieces, nullptr, error);
}

}
