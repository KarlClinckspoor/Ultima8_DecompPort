#include "data/ucstack.h"

#include <QCoreApplication>

#include <algorithm>

#include "data/ucode.h"
#include "data/usecode.h"

namespace Ucstack
{

namespace
{

// What an instruction adds to the stack (less than 0: takes), as source/U8/INTER.C runs it.
int adds(const Ucasm::Insn &i)
{
	const auto &a = i.args;
	switch (i.op)
	{
	case 0x02: case 0x08: case 0x13: case 0x57: case 0x77: return -4;
	case 0x00: case 0x01: case 0x09: case 0x12: case 0x31: case 0x4f: case 0x51: case 0x54: case 0x61: case 0x6a: return -2;
	case 0x74: return 1;
	case 0x0a: case 0x0b: case 0x0d: case 0x3e: case 0x3f: case 0x41: case 0x42: case 0x43: case 0x4e: case 0x55: case 0x56:
	case 0x58: case 0x59: case 0x5d: case 0x5e: case 0x60: case 0x6b: case 0x73: return 2;
	case 0x0c: case 0x40: case 0x4b: case 0x5f: case 0x69: case 0x6d: case 0x6f: return 4;
	case 0x0e: return 2 - int(a[0]) * int(a[1]);
	case 0x14: case 0x16: case 0x17: case 0x18: case 0x19: case 0x1a: case 0x1b: case 0x1c: case 0x1e: case 0x20: case 0x22: case 0x24:
	case 0x26: case 0x28: case 0x2a: case 0x2c: case 0x2e: case 0x32: case 0x34: case 0x36: case 0x39: case 0x3a: case 0x3c: case 0x3d:
		return -2;
	case 0x15: case 0x1d: case 0x1f: case 0x21: case 0x23: return -4;
	case 0x25: case 0x29: case 0x2b: case 0x2d: case 0x2f: case 0x33: case 0x35: case 0x37: return -6;
	case 0x38: return -int(a[0]);
	case 0x44: return (a[0] == 1 ? 2 : int(a[0])) - 4;
	case 0x45: return int(a[1]);
	case 0x4c: return int(a[0]) - 4;
	case 0x4d: return -4 - int(a[0]);
	case 0x6e: return int(a[0]);
	case 0x70:
	{
		// Takes the two words and the tokens; leaves the finder, by kind, and the first item.
		static const QHash<int, int> left{{2, 52}, {3, 52}, {4, 40}, {5, 42}, {6, 61}};
		return left.value(int(a[2])) + 2 - int(a[1]) - 4;
	}
	}
	return 0;
}

}

Use routine(const QVector<Ucasm::Insn> &code, int from, int to, int classId)
{
	Use out;
	const auto next = [&](int k) { return code[k].at + code[k].size; };
	const auto indexOf = [&](int at) {
		const auto it = std::lower_bound(code.begin() + from, code.begin() + to, at, [](const Ucasm::Insn &i, int v) { return i.at < v; });
		return it != code.begin() + to && it->at == at ? int(it - code.begin()) : -1;
	};
	QHash<int, int> depth, raised;
	QVector<QPair<int, int>> work{{from, 0}};
	while (!work.isEmpty())
	{
		auto [k, d] = work.takeLast();
		while (k >= from && k < to)
		{
			const auto it = depth.constFind(k);
			if (it != depth.constEnd())
			{
				if (*it >= d)
					break;
				// Ways that leave different amounts meet here. Once or twice is a `break`; on and on is a loop.
				if (++raised[k] > 12)
				{
					out.grows = true;
					break;
				}
			}
			depth.insert(k, d);
			const Ucasm::Insn &i = code[k];
			if (i.op == 0x50 || i.op == 0x79)
				break;
			if (i.op == 0x5a)
				d += 2 + int(i.args[0]);
			else if (i.op == 0x11)
				out.calls.append({d, int(i.args[0]), int(i.args[1])});
			else if (i.op == 0x10)
				out.calls.append({d, classId, (next(k) + int(i.args[0])) & 0xffff});
			else if (i.op == 0x57)
				out.starts.append({int(i.args[0]) + int(i.args[1]) + 8, int(i.args[2]), int(i.args[3])});
			else if (i.op == 0x58)
			{
				// Its code goes on with a copy of this frame; what is before it is no more than under this one.
				if (const int body = indexOf(int(i.args[1] + i.args[2]) & 0xffff); body >= 0)
					work.append({body + 1, d});
			}
			d += adds(i);
			out.most = std::max(out.most, d);
			if (i.op == 0x51)
				work.append({indexOf((next(k) + int(i.args[0])) & 0xffff), d});
			else if (i.op == 0x75 || i.op == 0x76)
				work.append({indexOf((next(k) + int(i.args[2])) & 0xffff), d - 4});
			else if (i.op == 0x52)
			{
				k = indexOf((next(k) + int(i.args[0])) & 0xffff);
				continue;
			}
			k++;
		}
	}
	return out;
}

File::File(const Usecode &u)
{
	for (int c = 0; c < u.classCount(); c++)
	{
		QVector<Ucasm::Insn> code;
		if (!u.hasClass(c) || !Ucasm::decodeInsns(u.record(c).mid(12), &code, nullptr))
			continue;
		for (int from = 0; from < code.size();)
		{
			int to = from;
			while (to < code.size() && code[to].op != 0x79)
				to++;
			to = std::min(to + 1, int(code.size()));
			uses_.insert({c, code[from].at}, routine(code, from, to, c));
			from = to;
		}
		for (int e = 0; e < 32; e++)
			if (const int at = u.eventOffset(c, e))
			{
				Process p;
				// The object, a long, where the object is, and where the last return goes.
				p.bytes = 14;
				p.name = QCoreApplication::translate("Ucstack", "%1 of class %2 %3").arg(Ucode::eventName(e)).arg(c).arg(u.className(c));
				roots_.append({p, {c, at}});
			}
	}
	for (auto it = uses_.cbegin(); it != uses_.cend(); ++it)
		for (const Call &s : it->starts)
		{
			Process p;
			p.bytes = s.depth;
			p.name = QStringLiteral("%1::%2").arg(s.classId).arg(s.start, 4, 16, QLatin1Char('0'));
			roots_.append({p, {s.classId, s.start}});
		}
}

int File::deep(QPair<int, int> routine, QVector<QPair<int, int>> *path) const
{
	const auto had = known_.constFind(routine);
	if (had != known_.constEnd())
	{
		*path = had->second;
		return had->first;
	}
	const auto it = uses_.constFind(routine);
	// How often one that calls itself does is not known: it counts once.
	if (it == uses_.constEnd() || in_.contains(routine))
		return 0;
	in_.append(routine);
	int most = it->most;
	QVector<QPair<int, int>> way;
	for (const Call &c : it->calls)
	{
		QVector<QPair<int, int>> further;
		const int d = c.depth + 4 + deep({c.classId, c.start}, &further);
		if (d > most)
		{
			most = d;
			way = further;
		}
	}
	in_.removeLast();
	way.prepend(routine);
	known_.insert(routine, {most, way});
	*path = way;
	return most;
}

void File::each(const std::function<void(const Process &)> &f) const
{
	for (const auto &[root, at] : roots_)
	{
		Process p = root;
		p.bytes += deep(at, &p.path);
		f(p);
	}
}

File::Process File::deepest() const
{
	Process most;
	each([&](const Process &p) {
		if (p.bytes > most.bytes)
			most = p;
	});
	return most;
}

QVector<File::Process> File::over() const
{
	QVector<Process> out;
	each([&](const Process &p) {
		if (p.bytes > Size)
			out.append(p);
	});
	return out;
}

}
