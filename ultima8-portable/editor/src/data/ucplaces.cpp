#include "data/ucplaces.h"

#include <QHash>
#include <QRegularExpression>

#include "data/disasm.h"
#include "data/ucasm.h"
#include "data/ucdecomp.h"
#include "data/ucgen.h"
#include "data/usecode.h"

UcPlaces::UcPlaces(const Usecode &u, int classId, const UcNotes &notes, const UcNotes::FlagName &flagName)
{
	QVector<Ucdecomp::Routine> all;
	QMap<int, QVector<int>> lines;
	if (!u.hasClass(classId) || !Ucdecomp::decompile(u.record(classId), classId, &all, nullptr))
		return;
	text_ = notes.show(u, classId, flagName, nullptr, &lines).split(QLatin1Char('\n'));
	const QByteArray code = u.record(classId).mid(12);
	QVector<Ucasm::Insn> instructions;
	Ucasm::decodeInsns(code, &instructions, nullptr);
	for (const Ucdecomp::Routine &r : std::as_const(all))
	{
		const QVector<int> of = lines.value(r.start);	// the heading, each line of the body, the }
		if (of.size() < 2)
			continue;
		Routine mine;
		mine.start = r.start;
		mine.end = r.end;
		mine.first = of.first();
		mine.last = of.last();
		mine.name = notes.routineName(classId, r.start).isEmpty() ? r.name : notes.routineName(classId, r.start);
		for (const Ucast::S &s : r.tree)
			if (s->kind == Ucast::Stmt::Decl && s->lhs != QLatin1String("frame"))
				for (const QString &place : s->text.split(QStringLiteral(", ")))
				{
					const int n = place.section(QLatin1Char('_'), 1).toInt();
					const QString named = notes.varName(classId, r.start, place);
					mine.variables << Variable{place, named.isEmpty() ? place : named, s->lhs, place.startsWith(QLatin1String("arg")) ? n : -n};
				}
		at_[r.start] = mine.first;
		if (r.lifted)
		{
			QStringList body;
			QHash<const Ucast::Stmt *, int> lineOf, codeOf;
			Ucast::render(r.tree, 1, &body, &lineOf);
			const QByteArray made = Ucgen::generate(r.tree, r.hasFrame, r.frame, nullptr, classId, r.start, &codeOf);
			mine.exact = !made.isEmpty() && made.startsWith(code.mid(r.start, r.end - r.start));
			// Two at one place (a statement with no code of its own before another): the later line.
			for (auto l = lineOf.cbegin(); mine.exact && l != lineOf.cend(); ++l)
				if (codeOf.contains(l.key()) && l.key()->kind != Ucast::Stmt::Decl && l.value() + 1 < of.size() - 1)
				{
					int &line = at_[r.start + codeOf[l.key()]];
					line = qMax(line, of[l.value() + 1]);
				}
		}
		else
		{
			static const QRegularExpression label(QStringLiteral("^\\w+:$"));
			int k = 1;
			for (const Ucasm::Insn &i : std::as_const(instructions))
			{
				if (i.at < r.start || i.at >= r.end)
					continue;
				while (k < of.size() - 1 && label.match(text(of[k]).trimmed()).hasMatch())
					k++;
				if (k < of.size() - 1)
					at_[i.at] = of[k++];
			}
		}
		routines_ << mine;
	}
}

const UcPlaces::Routine *UcPlaces::routineAt(int offset) const
{
	for (const Routine &r : routines_)
		if (offset >= r.start && offset < r.end)
			return &r;
	return nullptr;
}

int UcPlaces::lineOf(int offset) const
{
	const Routine *r = routineAt(offset);
	auto it = at_.upperBound(offset);
	return !r || it == at_.cbegin() ? 0 : (--it).value();
}

int UcPlaces::offsetOf(int line) const
{
	for (const Routine &r : routines_)
		if (line >= r.first && line <= r.last)
		{
			int best = -1, bestLine = 0;
			for (auto it = at_.lowerBound(r.start); it != at_.cend() && it.key() < r.end; ++it)
				if (it.value() >= line && (best < 0 || it.value() < bestLine))
				{
					best = it.key();
					bestLine = it.value();
				}
			return best;
		}
	return -1;
}

QPair<int, int> UcPlaces::range(int offset) const
{
	const Routine *r = routineAt(offset);
	auto it = at_.upperBound(offset);
	if (!r || it == at_.cbegin())
		return {offset, offset + 1};
	const int to = it == at_.cend() ? r->end : qMin(it.key(), r->end);
	return {(--it).key(), to};
}
