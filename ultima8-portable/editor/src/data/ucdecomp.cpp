#include "data/ucdecomp.h"

#include <QHash>
#include <QMap>
#include <QSet>
#include <QObject>

#include <algorithm>
#include <functional>
#include <memory>
#include <vector>

#include "data/ucasm.h"
#include "data/ucast.h"
#include "data/ucode.h"
#include "data/usecode.h"

using namespace Ucast;

namespace Ucdecomp
{

namespace
{

struct Fail
{
	QString why;
};

[[noreturn]] void fail(const QString &why)
{
	throw Fail{why};
}

// ---- The decompiler, one routine ----

struct Ent
{
	E e;
	size_t pos = 0;		// how many statements there were when it was pushed
	bool implied = false;	// the process id an implies left on the stack
	int size() const { return e->size; }
};

struct Loop
{
	bool in = false;
	int start = -1;
	int exit = -1;
	const Loop *around = nullptr;	// the loop this one is in
};

struct Temp
{
	enum Kind { None, CallT, Val } kind = None;
	S call;
	E val;
	bool adjusted = false;	// the call's stack adjustment has run
};

using MutE = std::shared_ptr<Expr>;

MutE mk(Expr::Kind kind, uint8_t op, int size, char type)
{
	MutE e = newExpr(kind);
	e->op = op;
	e->size = size;
	e->type = type;
	return e;
}

E mkConst(int64_t v, uint8_t op, int size)
{
	MutE e = mk(Expr::Const, op, size, size == 4 ? 'l' : 'i');
	e->v = v;
	return e;
}

E mkVar(int64_t off, uint8_t op, int size, char type, std::vector<int64_t> args = {})
{
	MutE e = mk(Expr::Var, op, size, type);
	e->s = varNameOf(off);
	e->v = off;
	e->opArgs = std::move(args);
	return e;
}

E mkNamedVar(const QString &name, uint8_t op, int size)
{
	MutE e = mk(Expr::Var, op, size, size == 4 ? 'l' : 'i');
	e->s = name;
	return e;
}

E mkBin(const QString &op, uint8_t opcode, int size, char type, const E &a, const E &b)
{
	MutE e = mk(Expr::Bin, opcode, size, type);
	e->s = op;
	e->k = {a, b};
	return e;
}

E mkUn(const QString &op, uint8_t opcode, const E &a)
{
	MutE e = mk(Expr::Un, opcode, 2, 'i');
	e->s = op;
	e->k = {a};
	return e;
}

E mkCast(const QString &type, uint8_t opcode, int size, char t, const E &a)
{
	MutE e = mk(Expr::Cast, opcode, size, t);
	e->s = type;
	e->k = {a};
	return e;
}

MutE mkCall(const QString &name, uint8_t opcode, std::vector<int64_t> args, std::vector<E> k, char type = 'i')
{
	MutE e = mk(Expr::Call, opcode, 2, type);
	e->s = name;
	e->opArgs = std::move(args);
	e->k = std::move(k);
	return e;
}

class Dec
{
public:
	Dec(const QVector<Ucasm::Insn> &ins) : ins_(ins)
	{
		for (int k = 0; k < ins.size(); k++)
			at_.insert(ins[k].at, k);
		int ri = ins.size() - 1;
		while (ri > 0 && ins[ri].name != QStringLiteral("return"))
			ri--;
		while (ri > 0 && (ins[ri - 1].name.startsWith(QStringLiteral("free_")) || ins[ri - 1].name == QStringLiteral("give_heap")))
			ri--;
		retStart_ = ri;
		retEnd_ = ins.size() - 2;
		for (int k = 0; k < ins.size(); k++)
			if (ins[k].name == QStringLiteral("branch"))
			{
				const int t = (ins[k].at + ins[k].size + int(ins[k].args.last())) & 0xffff;
				auto it = at_.constFind(t);
				if (it != at_.constEnd() && *it <= k)
					backward_[*it].append(k);
			}
	}

	Block run(int lo, int hi)
	{
		Block b = parse(lo, hi, Loop());
		if (!stack_.empty())
			fail(QStringLiteral("leftover stack"));
		return b;
	}

private:
	const QVector<Ucasm::Insn> &ins_;
	QHash<int, int> at_;
	QHash<int, QVector<int>> backward_;
	int retStart_ = 0, retEnd_ = 0;
	int cur_ = 0;
	int skip_ = 0;			// instructions after the current one that it took with it
	std::vector<Ent> stack_;
	Block stmts_;
	Temp temp_;
	int tmpn_ = 0;
	std::vector<RawOp> pending_;	// instructions the text does not show, for the next statement
	size_t mark_ = 0;		// how many of them came before the current statement's first push

	void push(const E &e, bool implied = false)
	{
		if (onlyFinders())
			mark_ = pending_.size();
		Ent x;
		x.e = e;
		x.pos = stmts_.size();
		x.implied = implied;
		stack_.push_back(x);
	}
	Ent pop(int size = 0)
	{
		if (stack_.empty())
			fail(QStringLiteral("stack empty"));
		Ent x = stack_.back();
		stack_.pop_back();
		if (size && x.size() != size)
			fail(QStringLiteral("size %1 != %2").arg(x.size()).arg(size));
		return x;
	}
	std::vector<E> topArgs(int nbytes)
	{
		std::vector<E> out;
		if (nbytes == 0)
			return out;
		int got = 0;
		int i = int(stack_.size());
		while (got < nbytes)
		{
			if (--i < 0)
				fail(QStringLiteral("args underflow"));
			out.push_back(stack_[i].e);
			got += stack_[i].size();
		}
		if (got != nbytes)
			fail(QStringLiteral("args misaligned %1/%2").arg(got).arg(nbytes));
		return out;
	}
	// The entries under the top `skip` bytes that total `bytes`, deepest first.
	std::vector<E> beneath(int skip, int bytes)
	{
		std::vector<E> out;
		if (bytes == 0)
			return out;
		int i = int(stack_.size());
		int got = 0;
		while (got < skip)
		{
			if (--i < 0)
				fail(QStringLiteral("hoist underflow"));
			got += stack_[i].size();
		}
		int taken = 0;
		while (taken < bytes)
		{
			if (--i < 0)
				fail(QStringLiteral("hoist underflow"));
			out.insert(out.begin(), stack_[i].e);
			taken += stack_[i].size();
		}
		if (taken != bytes)
			fail(QStringLiteral("hoist misaligned"));
		return out;
	}
	void addStmt(const S &s)
	{
		// What came before the statement's first push goes before it; what came after (a free of the
		// old value, between a value and its store) is its middle.
		const size_t m = std::min(mark_, pending_.size());
		s->raw.assign(pending_.begin(), pending_.begin() + m);
		s->mid.assign(pending_.begin() + m, pending_.end());
		pending_.clear();
		mark_ = 0;
		stmts_.push_back(s);
	}
	bool onlyFinders() const
	{
		for (const Ent &x : stack_)
			if (x.size() != -1)
				return false;
		return true;
	}
	void rawOp(const Ucasm::Insn &i)
	{
		RawOp r;
		r.op = i.op;
		r.args.assign(i.args.begin(), i.args.end());
		// A call's frees come before its stack adjustment; anything else goes with the next statement.
		if (temp_.kind == Temp::CallT && !temp_.adjusted && !stmts_.empty() && stmts_.back() == temp_.call
			&& !temp_.call->consumed && i.name.endsWith(QLatin1String("_sp")))
			temp_.call->expr->post.push_back(r);
		else
			pending_.push_back(r);
	}

	int target(const Ucasm::Insn &i) const
	{
		const int t = (i.at + i.size + int(i.args.last())) & 0xffff;
		auto it = at_.constFind(t);
		if (it != at_.constEnd())
			return *it;
		if (t == ins_.last().at + ins_.last().size)
			return ins_.size();
		fail(QStringLiteral("bad target"));
	}

	static QString varName(int64_t off) { return Ucast::varNameOf(off); }

	E tempValue(uint8_t op)
	{
		if (temp_.kind == Temp::None)
			fail(QStringLiteral("no temp"));
		const int size = op == 0x5f ? 4 : 2;
		if (temp_.kind == Temp::CallT)
		{
			S st = temp_.call;
			E e;
			if (!st->consumed && !stmts_.empty() && stmts_.back() == st)
			{
				stmts_.pop_back();
				pending_.insert(pending_.begin(), st->raw.begin(), st->raw.end());
				st->raw.clear();
				st->consumed = true;
				auto c = std::make_shared<Expr>(*st->expr);
				c->tempOp = op;
				c->size = size;
				c->type = size == 4 ? 'l' : 'i';
				st->expr = c;
				e = c;
			}
			else
			{
				if (st->var.isEmpty())
					st->var = QStringLiteral("tmp%1").arg(tmpn_++);
				e = mkNamedVar(st->var, op, size);
			}
			temp_.kind = Temp::Val;
			temp_.val = e;
			return e;
		}
		if (temp_.val->kind == Expr::Var && (temp_.val->s == QLatin1String("temp") || temp_.val->s.startsWith(QLatin1String("tmp"))))
			return mkNamedVar(temp_.val->s, op, size);
		return temp_.val;
	}

	void callStmt(const E &call)
	{
		S st = stmt(Stmt::Call);
		st->expr = call;
		addStmt(st);
		temp_.kind = Temp::CallT;
		temp_.call = st;
		temp_.adjusted = false;
	}

	S simpleStmt(const QString &text, uint8_t op)
	{
		S s = plain(text);
		s->op = op;
		return s;
	}

	// The stack adjustment that follows the call at cur_ (past the frees of its arguments).
	bool nextAdjusts(int *bytes) const
	{
		int j = cur_ + 1;
		while (j < ins_.size() && ins_[j].name.startsWith(QLatin1String("free_")))
			j++;
		if (j < ins_.size() && ins_[j].name == QLatin1String("add_sp") && ins_[j].args[0] < 0)
		{
			*bytes = int(-ins_[j].args[0]);
			return true;
		}
		return false;
	}

	void step(const Ucasm::Insn &i)
	{
		static const QHash<QString, QString> bins{{"add", "+"}, {"sub", "-"}, {"mul", "*"}, {"div", "/"}, {"mod", "%"},
			{"eq", "=="}, {"ne", "!="}, {"lt", "<"}, {"le", "<="}, {"gt", ">"}, {"ge", ">="}, {"and", "&&"},
			{"or", "||"}, {"bit_and", "&"}, {"bit_or", "|"}, {"concat_strings", "+"}, {"concat_lists", "+"}};
		const QString &n = i.name;
		const auto &a = i.args;
		auto is = [&](const char *name) { return n == QLatin1String(name); };
		if (is("push_imm") || is("push_byte_imm"))
			push(mkConst(a[0], i.op, 2));
		else if (is("push_long_imm"))
			push(mkConst(a[0], i.op, 4));
		else if (is("push_token"))
		{
			MutE t = mk(Expr::Const, i.op, 1, 'i');
			t->v = a[0];
			t->s = QStringLiteral("token");
			push(t);
		}
		else if (is("push_local") || is("push_byte_local"))
			push(mkVar(a[0], i.op, 2, 'i'));
		else if (is("push_long_local"))
			push(mkVar(a[0], i.op, 4, 'l'));
		else if (is("push_string_local"))
			push(mkVar(a[0], i.op, 2, 's'));
		else if (is("push_list_local"))
			push(mkVar(a[0], i.op, 2, 'L', {a[0], a[1]}));
		else if (is("push_string_list_local"))
			push(mkVar(a[0], i.op, 2, 'S'));
		else if (is("push_bytes_local"))
			push(mkVar(a[0], i.op, int(a[1]), 'b', {a[0], a[1]}));
		else if (is("push_address") || is("push_string_address"))
		{
			MutE e = mk(Expr::Addr, i.op, 4, 'p');
			e->v = a[0];
			e->k = {mkVar(a[0], 0, 2, 'i')};
			push(e);
		}
		else if (is("push_string"))
		{
			MutE e = mk(Expr::Str, i.op, 2, 's');
			e->bytes = i.text;
			push(e);
		}
		else if (is("string_to_ptr"))
			push(mkCast(QStringLiteral("ptr"), i.op, 4, 'p', pop(2).e));
		else if (is("load_ptr"))
		{
			Ent p = pop(4);
			MutE e = mk(Expr::Deref, i.op, int(a[0]), 'b');
			e->k = {p.e};
			e->opArgs = {a[0]};
			push(e);
		}
		else if (is("store") || is("store_byte") || is("store_long"))
		{
			Ent x = pop(is("store_long") ? 4 : 2);
			S s = stmt(Stmt::Assign);
			s->lhs = varName(a[0]);
			s->expr = x.e;
			s->op = i.op;
			s->opArgs = {a[0]};
			addStmt(s);
		}
		else if (is("store_bytes"))
		{
			// The engine leaves the value on the stack, where nothing uses it.
			Ent x = pop(int(a[1]));
			S s = stmt(Stmt::Assign);
			s->lhs = varName(a[0]);
			s->expr = x.e;
			s->op = i.op;
			s->opArgs = {a[0], a[1]};
			addStmt(s);
			skipDrop(int(a[1]));
		}
		else if (is("store_list_element"))
		{
			// The value stays on the stack here too.
			Ent index = pop(2);
			Ent x = pop(int(a[1]));
			MutE e = mk(Expr::Call, i.op, a[1] == 1 ? 2 : int(a[1]), 'i');
			e->s = QStringLiteral("element");
			e->k = {mkVar(a[0], 0, 2, 'L'), index.e};
			S s = stmt(Stmt::Assign);
			s->lhs = fmt(e);
			s->lhsE = e;
			s->expr = x.e;
			s->op = i.op;
			s->opArgs = {a[0], a[1], a[2]};
			addStmt(s);
			skipDrop(int(a[1]));
		}
		else if (is("store_ptr"))
		{
			Ent p = pop(4);
			Ent x = pop(int(a[0]));
			MutE d = mk(Expr::Deref, 0, int(a[0]), 'b');
			d->k = {p.e};
			S s = stmt(Stmt::Assign);
			s->lhs = fmt(d);
			s->lhsE = p.e;
			s->expr = x.e;
			s->op = i.op;
			s->opArgs = {a[0]};
			addStmt(s);
		}
		else if (is("push_flag"))
		{
			MutE e = mk(Expr::Flag, i.op, 2, 'i');
			e->v = a[0];
			e->w = int(a[1]);
			e->opArgs = {a[0], a[1]};
			push(e);
		}
		else if (is("store_flag"))
		{
			Ent x = pop(2);
			E f = Ucast::flag(a[0], int(a[1]));
			S s = stmt(Stmt::Assign);
			s->lhs = fmt(f);
			s->expr = x.e;
			s->op = i.op;
			s->opArgs = {a[0], a[1]};
			addStmt(s);
		}
		else if (bins.contains(n))
		{
			Ent b = pop();
			Ent aa = pop();
			const bool strings = n == QLatin1String("concat_strings");
			const bool lists = n == QLatin1String("concat_lists");
			push(mkBin(bins[n], i.op, 2, strings ? 's' : lists ? 'L' : 'i', aa.e, b.e));
		}
		else if (n.endsWith(QLatin1String("_long")) && bins.contains(n.left(n.size() - 5)))
		{
			const QString base = n.left(n.size() - 5);
			Ent b = pop(4);
			Ent aa = pop(4);
			const bool test = base == QLatin1String("eq") || base == QLatin1String("ne") || base == QLatin1String("lt")
				|| base == QLatin1String("le") || base == QLatin1String("gt") || base == QLatin1String("ge")
				|| base == QLatin1String("and") || base == QLatin1String("or");
			push(mkBin(bins[base], i.op, test ? 2 : 4, test ? 'i' : 'l', aa.e, b.e));
		}
		else if (is("eq_strings"))
		{
			Ent b = pop(2);
			Ent aa = pop(2);
			push(mkBin(QStringLiteral("=="), i.op, 2, 'i', aa.e, b.e));
		}
		else if (is("not"))
			push(mkUn(QStringLiteral("!"), i.op, pop(2).e));
		else if (is("not_long"))
			push(mkUn(QStringLiteral("!"), i.op, pop(4).e));
		else if (is("bit_not"))
			push(mkUn(QStringLiteral("~"), i.op, pop(2).e));
		else if (is("shift_left") || is("shift_right"))
		{
			Ent top = pop(2);
			Ent under = pop(2);
			push(mkBin(is("shift_left") ? QStringLiteral("<<") : QStringLiteral(">>"), i.op, 2, 'i', top.e, under.e));
		}
		else if (is("word_to_long"))
			push(mkCast(QStringLiteral("long"), i.op, 4, 'l', pop(2).e));
		else if (is("long_to_word"))
			push(mkCast(QStringLiteral("int"), i.op, 2, 'i', pop(4).e));
		else if (is("push_pid"))
			push(mk(Expr::Pid, i.op, 2, 'i'));
		else if (is("give_heap"))
			rawOp(i);
		else if (is("push_result"))
			push(mkNamedVar(QStringLiteral("result"), i.op, 4));
		else if (is("pop_result"))
		{
			Ent x = pop(4);
			S s = stmt(Stmt::Assign);
			s->lhs = QStringLiteral("result");
			s->expr = x.e;
			s->op = i.op;
			addStmt(s);
		}
		else if (is("make_list"))
		{
			const int size = int(a[0]), count = int(a[1]);
			std::vector<E> els;
			int got = 0;
			while (got < size * count)
			{
				Ent x = pop();
				got += x.size();
				els.push_back(x.e);
			}
			if (got != size * count)
				fail(QStringLiteral("make_list misaligned"));
			push(mkCall(QStringLiteral("list"), i.op, {a[0], a[1]}, els, 'L'));
		}
		else if (is("in_list"))
		{
			Ent lst = pop(2);
			Ent el = pop(int(a[0]));
			MutE e = mk(Expr::Bin, i.op, 2, 'i');
			e->s = QStringLiteral("in");
			e->k = {el.e, lst.e};
			e->opArgs = {a[0], a[1]};
			push(e);
		}
		else if (is("list_xor") || is("string_list_xor") || is("list_subtract") || is("string_list_subtract"))
		{
			Ent right = pop(2);
			Ent left = pop(2);
			MutE e = mk(Expr::Bin, i.op, 2, 'L');
			e->s = n.endsWith(QLatin1String("xor")) ? QStringLiteral("^") : QStringLiteral("-");
			e->k = {left.e, right.e};
			e->opArgs = {a[0]};
			push(e);
		}
		else if (is("list_element"))
		{
			Ent index = pop(2);
			Ent list = pop(2);
			MutE e = mk(Expr::Call, i.op, a[0] == 1 ? 2 : int(a[0]), 'i');
			e->s = QStringLiteral("element");
			e->k = {list.e, index.e};
			e->opArgs = {a[0], a[1]};
			push(e);
		}
		else if (is("set_process_info"))
		{
			Ent r = pop(2);
			Ent t = pop(2);
			S s = plain(QStringLiteral("set_process_info(%1, %2)").arg(fmt(t.e), fmt(r.e)));
			s->op = i.op;
			s->cond = t.e;
			s->expr = r.e;
			addStmt(s);
		}
		else if (is("exclusive"))
			addStmt(simpleStmt(QStringLiteral("exclusive()"), i.op));
		else if (is("push_sp_address"))
		{
			const int off = int(-a[0]);
			int got = 0;
			E tgt;
			for (auto it = stack_.rbegin(); it != stack_.rend(); ++it)
			{
				if (got == off)
				{
					tgt = it->e;
					break;
				}
				got += it->size();
				if (got > off)
					break;
			}
			if (!tgt)
				fail(QStringLiteral("sp address misaligned"));
			MutE e = mk(Expr::Ref, i.op, 4, 'p');
			e->k = {tgt};
			e->opArgs = {a[0]};
			push(e);
		}
		else if (is("search"))
		{
			const int local = int(a[0]), nbytes = int(a[1]), kind = int(a[2]);
			Ent r = pop(2);
			Ent q = pop(2);
			std::vector<E> args{r.e, q.e};
			std::vector<E> toks;
			int got = 0;
			while (got < nbytes)
			{
				Ent x = pop();
				got += x.size();
				toks.push_back(x.e);
			}
			if (got != nbytes)
				fail(QStringLiteral("search tokens misaligned"));
			std::reverse(toks.begin(), toks.end());
			args.insert(args.end(), toks.begin(), toks.end());
			static const char *const kinds[] = {"", "", "area", "area_deep", "container", "container_deep", "on_top_of"};
			push(mk(Expr::Finder, 0, -1, 'b'));
			MutE c = mk(Expr::Call, i.op, 2, 'i');
			c->s = QStringLiteral("search_") + (kind >= 2 && kind <= 6 ? QString::fromLatin1(kinds[kind]) : QString::number(kind));
			c->k = args;
			c->v = local;
			c->opArgs = {a[0], a[1], a[2]};
			push(c);
		}
		else if (is("search_next"))
		{
			MutE c = mk(Expr::Call, i.op, 2, 'i');
			c->s = QStringLiteral("search_next");
			push(c);
		}
		else if (is("call_intrinsic"))
		{
			const int nbytes = int(a[0]);
			const Ucode::Intrinsic *in = Ucode::intrinsic(int(a[1]));
			QString name = in ? QString::fromLatin1(in->name) : QStringLiteral("intrinsic_%1").arg(a[1]);
			name = name.section(QChar('('), 0, 0);
			std::vector<E> args = topArgs(nbytes);
			int total = nbytes;
			nextAdjusts(&total);
			MutE c = mkCall(name, i.op, {a[0], a[1]}, args);
			if (total > nbytes)
				c->hoist = beneath(nbytes, total - nbytes);
			callStmt(c);
		}
		else if (is("call") || is("call_near"))
		{
			int nb = 0;
			nextAdjusts(&nb);
			const QString name = is("call") ? QStringLiteral("%1::%2").arg(a[0]).arg(a[1], 4, 16, QLatin1Char('0'))
				: QStringLiteral("near_%1").arg((i.at + i.size + a[0]) & 0xffff, 4, 16, QLatin1Char('0'));
			callStmt(mkCall(name, i.op, std::vector<int64_t>(a.begin(), a.end()), topArgs(nb)));
		}
		else if (is("spawn_inline"))
		{
			// The process id it leaves, which the implies after it uses; parse() makes the block.
			MutE c = mk(Expr::Call, i.op, 2, 'i');
			c->s = QStringLiteral("inline");
			c->opArgs.assign(a.begin(), a.end());
			c->v = i.at;
			push(c);
		}
		else if (is("spawn"))
		{
			Ent ptr = pop(4);
			std::vector<E> args{ptr.e};
			for (const E &x : topArgs(int(a[0])))
				args.push_back(x);
			int total = int(a[0]);
			nextAdjusts(&total);
			MutE c = mkCall(QStringLiteral("spawn %1::%2").arg(a[2]).arg(a[3], 4, 16, QLatin1Char('0')), i.op,
				std::vector<int64_t>(a.begin(), a.end()), args);
			if (total > int(a[0]))
				c->hoist = beneath(int(a[0]), total - int(a[0]));
			callStmt(c);
		}
		else if (is("add_sp"))
		{
			const int k = int(a[0]);
			temp_.adjusted = true;
			if (k < 0)
			{
				int got = 0;
				bool finder = false;
				while (got < -k)
				{
					Ent x = pop();
					if (x.size() == -1)
					{
						got = -k;
						finder = true;
						break;
					}
					got += x.size();
				}
				if (got != -k)
					fail(QStringLiteral("add_sp misaligned"));
				if (finder)
				{
					// The search loop's cleanup belongs to the loop, not to what follows it.
					if (!stmts_.empty() && stmts_.back()->kind == Stmt::While)
					{
						RawOp r;
						r.op = i.op;
						r.args.assign(i.args.begin(), i.args.end());
						stmts_.back()->tail.push_back(r);
					}
					else
						rawOp(i);
				}
			}
			else if (k > 0)
				fail(QStringLiteral("add_sp +"));
		}
		else if (is("push_temp") || is("push_temp_byte") || is("push_temp_long"))
			push(tempValue(i.op));
		else if (is("pop_temp") || is("pop_temp_long"))
		{
			Ent x = pop(is("pop_temp") ? 2 : 4);
			if (x.implied)
			{
				temp_.kind = Temp::Val;
				temp_.val = x.e;
			}
			else
			{
				S s = stmt(Stmt::Assign);
				s->lhs = QStringLiteral("temp");
				s->expr = x.e;
				s->op = i.op;
				addStmt(s);
				temp_.kind = Temp::Val;
				temp_.val = mkNamedVar(QStringLiteral("temp"), 0, 2);
			}
		}
		else if (is("implies"))
		{
			if (a[0] != 1 || a[1] != 1)
				fail(QStringLiteral("implies %1,%2").arg(a[0]).arg(a[1]));
			Ent x = pop(2);
			Ent own = pop(2);
			if (own.implied && !stmts_.empty() && stmts_.back()->kind == Stmt::Implies
				&& (stmts_.back()->chain.empty() ? stmts_.back()->expr : stmts_.back()->chain.back()) == own.e)
			{
				// The process the last implies left on the stack waits in turn: a longer chain.
				stmts_.back()->chain.push_back(x.e);
			}
			else if (own.e->kind != Expr::Pid)
			{
				// A pid pushed just under a temporary stays on the stack: keep its push.
				if (!stack_.empty() && stack_.back().e->kind == Expr::Pid)
				{
					stack_.pop_back();
					S lone = plain(QStringLiteral("push pid"));
					lone->op = 0x59;
					lone->expr = Ucast::make(Expr::Pid);
					addStmt(lone);
				}
				// A started earlier waits for B: a process chain, not this process waiting.
				S w = stmt(Stmt::Implies);
				w->cond = own.e;
				w->expr = x.e;
				addStmt(w);
			}
			else
			{
				// A call made before the wait and used after it cannot be written before an await yet.
				std::function<bool(const E &)> calls = [&](const E &e) {
					if (!e)
						return false;
					if (e->kind == Expr::Call)
						return true;
					for (const E &k : e->k)
						if (calls(k))
							return true;
					return false;
				};
				for (const Ent &held : stack_)
					if (!held.implied && held.size() != -1 && calls(held.e))
					{
						// What was called before the wait would come after it, were the wait a statement.
						auto next = [&](int k, const char *name) { return cur_ + k < ins_.size() && ins_[cur_ + k].name == QLatin1String(name); };
						if (!next(1, "pop_temp") || !next(2, "suspend") || !next(3, "push_result") || !pending_.empty())
							fail(QStringLiteral("value held across await"));
						skip_ = 3;
						MutE w = mk(Expr::Call, i.op, 4, 'l');
						w->s = QStringLiteral("await");
						w->k = {x.e};
						temp_.kind = Temp::None;
						push(w);
						return;
					}
				S w = stmt(Stmt::Wait);
				w->expr = x.e;
				addStmt(w);
			}
			push(x.e, true);
		}
		else if (is("suspend"))
		{
			if (!(!stmts_.empty() && stmts_.back()->kind == Stmt::Wait && temp_.kind == Temp::Val))
				addStmt(simpleStmt(QStringLiteral("suspend()"), i.op));
		}
		else if (n.startsWith(QLatin1String("free_")))
			rawOp(i);
		else if (is("return") || is("locals") || is("end"))
		{
		}
		else
			fail(QStringLiteral("op %1").arg(n));
	}

	// In a loop the compiler takes off what a store leaves on the stack.
	void skipDrop(int size)
	{
		if (cur_ + 1 < ins_.size() && ins_[cur_ + 1].name == QLatin1String("add_sp") && ins_[cur_ + 1].args[0] == -size)
			skip_ = 1;
	}

	void jumpStmt(const QString &text, bool toBack)
	{
		S s = plain(text);
		s->op = 0x52;
		if (toBack)
			s->opArgs = {1};
		addStmt(s);
	}

	Block parse(int lo, int hi, const Loop &loop)
	{
		Block saved = std::move(stmts_);
		stmts_.clear();
		int i = lo;
		while (i < hi)
		{
			const Ucasm::Insn &ins = ins_[i];
			cur_ = i;
			if (backward_.contains(i) && i != (loop.in ? loop.start : -1))
			{
				int b = -1;
				for (int x : backward_[i])
					if (x < hi)
						b = std::max(b, x);
				if (b >= 0)
				{
					i = loopAt(i, b, loop);
					continue;
				}
			}
			if (ins.name == QLatin1String("branch_false"))
			{
				E cond = pop(2).e;
				if (!onlyFinders())
					leftOver(false);
				const int t = target(ins);
				const Ucasm::Insn *before = t - 1 > i ? &ins_[t - 1] : nullptr;
				// A branch just before the end may belong to a nested if that ends at the same place,
				// or to a nested else whose then part jumps here.
				bool nested = false;
				for (int q = i + 1; q < t - 1 && !nested; q++)
					if ((ins_[q].name == QLatin1String("branch_false") || ins_[q].name == QLatin1String("branch")) && target(ins_[q]) == t)
						nested = true;
				if (before && before->name == QLatin1String("branch") && !nested)
				{
					const int x = target(*before);
					if (x > t && retStart_ <= x && x <= retEnd_)
					{
						S s = stmt(Stmt::If);
						s->cond = cond;
						addStmt(s);
						s->a = sub(i + 1, t - 1, loop);
						S r = plain(QStringLiteral("return"));
						r->op = 0x52;
						r->opArgs = {x - retStart_};
						s->a.push_back(r);
						i = t;
						continue;
					}
					// Or it leaves a loop: this one, or one around it.
					if (loop.in && (x == loop.exit || x == loop.start || x > hi))
					{
					}
					else if (x > t)
					{
						S s = stmt(Stmt::If);
						s->cond = cond;
						addStmt(s);
						s->a = sub(i + 1, t - 1, loop);
						s->b = sub(t, x, loop);
						s->hasElse = true;
						i = x;
						continue;
					}
				}
				S s = stmt(Stmt::If);
				s->cond = cond;
				addStmt(s);
				s->a = sub(i + 1, t, loop);
				// A then part that ends by jumping to what follows: an else with nothing in it.
				if (!s->a.empty() && s->a.back()->kind == Stmt::Plain && s->a.back()->hidden && s->a.back()->op == 0x52
					&& s->a.back()->tail.empty())
				{
					S j = s->a.back();
					s->a.pop_back();
					if (!j->raw.empty() || !j->mid.empty())
					{
						S keep = plain(QString());
						keep->hidden = true;
						keep->op = 0;
						keep->raw = j->raw;
						keep->mid = j->mid;
						s->a.push_back(keep);
					}
					s->hasElse = true;
				}
				i = t;
				continue;
			}
			if (ins.name == QLatin1String("branch"))
			{
				const int t = target(ins);
				// First: over a block at the routine's end the jump would pass for a return.
				if (inlineAt(ins, t))
				{
					i = t;
					continue;
				}
				// A jump to the next instruction shows nothing, unless it is a return (into the end).
				if (t == i + 1 && t != retStart_)
				{
					S s = plain(QString());
					s->hidden = true;
					s->op = 0x52;
					addStmt(s);
					i++;
					continue;
				}
				if (loop.in && t == loop.exit - 1)
					jumpStmt(QStringLiteral("continue"), true);
				else if (loop.in && t == loop.exit)
					jumpStmt(QStringLiteral("break"), false);
				else if (loop.in && (t == loop.start || t == onward(loop)))
					jumpStmt(QStringLiteral("continue"), false);
				else if (retStart_ <= t && t <= retEnd_)
				{
					jumpStmt(QStringLiteral("return"), false);
					stmts_.back()->opArgs = {t - retStart_};	// how many cleanup instructions it skips
				}
				else if (!outOf(loop, t))
					fail(QStringLiteral("goto"));
				i++;
				continue;
			}
			if (ins.name == QLatin1String("return"))
			{
				// The routine's end, which every routine has: not shown.
				S r = plain(QStringLiteral("return"));
				r->op = 0x50;
				r->hidden = true;
				addStmt(r);
				i++;
				continue;
			}
			if (ins.name == QLatin1String("for_each") || ins.name == QLatin1String("for_each_string"))
				fail(QStringLiteral("for_each"));
			if (const int j = cleanedUp(i, hi, loop); j > i)
			{
				i = j;
				continue;
			}
			step(ins);
			i += 1 + skip_;
			skip_ = 0;
		}
		leftOver(true);
		// Cleanup left at the end of the range ran inside it: it goes after the last statement.
		if (!pending_.empty() && (lo < hi))
		{
			if (stmts_.empty())
			{
				S nothing = plain(QString());
				nothing->hidden = true;
				nothing->op = 0;
				stmts_.push_back(nothing);
			}
			stmts_.back()->tail.insert(stmts_.back()->tail.end(), pending_.begin(), pending_.end());
			pending_.clear();
		}
		Block r = std::move(stmts_);
		stmts_ = std::move(saved);
		return r;
	}

	// What was pushed and never used stays pushed: keep each push where it was made. Not at the end: a
	// search the code is in stays, and what is left was pushed by the statements before this one.
	void leftOver(bool end)
	{
		size_t shift = 0;
		std::vector<Ent> keep;
		for (const Ent &x : stack_)
		{
			if (x.size() == -1 || (x.e->kind == Expr::Call && x.e->s == QLatin1String("search_next")))
			{
				keep.push_back(x);
				continue;
			}
			if (!end && (x.implied || !pending_.empty()))
				fail(QStringLiteral("stack not empty at branch"));
			S p = plain(QStringLiteral("push ") + fmt(x.e));
			p->op = 0xff;
			p->expr = x.e;
			const size_t at = std::min(x.pos + shift, stmts_.size());
			stmts_.insert(stmts_.begin() + at, p);
			shift++;
		}
		stack_.clear();
		if (!end)
			stack_ = keep;
	}

	// Where `continue` goes in a search: to the search_next before the jump back. -1 in other loops.
	int onward(const Loop &l) const
	{
		return l.in && l.exit - 2 > l.start && ins_[l.exit - 2].name == QLatin1String("search_next") ? l.exit - 2 : -1;
	}

	// What the compiler puts before a break or continue that leaves loops with something on the stack: each
	// list freed and taken off, each search taken off. Where the jump after them is; i when it is not that.
	int cleanedUp(int i, int hi, const Loop &loop) const
	{
		if (!loop.in || !stack_.empty())
			return i;
		int j = i;
		while (j + 1 < hi)
		{
			const bool list = ins_[j].name == QLatin1String("free_list_sp") || ins_[j].name == QLatin1String("free_string_list_sp");
			if (list && ins_[j].args[0] == 2 && ins_[j + 1].name == QLatin1String("add_sp") && ins_[j + 1].args[0] == -4)
				j += 2;
			else if (ins_[j].name == QLatin1String("add_sp") && ins_[j].args[0] <= -40)
				j++;
			else
				break;
		}
		if (j == i || j >= hi || ins_[j].name != QLatin1String("branch"))
			return i;
		const int t = target(ins_[j]);
		for (const Loop *l = &loop; l && l->in; l = l->around)
			if (t == l->exit || (l != &loop && (t == l->start || t == onward(*l))))
				return j;
		return i;
	}

	// A jump to the start or past the end of a loop further out: "continue 2", "break 2".
	bool outOf(const Loop &loop, int t)
	{
		int n = 1;
		for (const Loop *l = &loop; l && l->in; l = l->around, n++)
			if (n > 1 && (t == l->start || t == l->exit || t == onward(*l)))
			{
				jumpStmt((t != l->exit ? QStringLiteral("continue %1") : QStringLiteral("break %1")).arg(n), false);
				return true;
			}
		return false;
	}

	// The jump over the code of a spawn_inline, right after what it waits for: that code, as a block.
	bool inlineAt(const Ucasm::Insn &branch, int t)
	{
		const S s = stmts_.empty() ? nullptr : stmts_.back();
		if (!s || s->kind != Stmt::Implies || s->cond->kind != Expr::Call || s->cond->s != QLatin1String("inline"))
			return false;
		const auto &a = s->cond->opArgs;
		const int from = int(&branch - ins_.constData()) + 1;
		// class, the routine's start, the way from there to the code, 2, the bytes of arguments after the first
		if (from + 1 >= t || t > ins_.size() || a[1] != ins_.first().at || ((a[1] + a[2]) & 0xffff) != ins_[from].at || a[3] != 2
			|| ins_[from].name != QLatin1String("locals") || ins_[from].args[0] != 0 || ins_[t - 1].name != QLatin1String("return"))
			fail(QStringLiteral("spawn_inline of another form"));
		s->kind = Stmt::After;
		s->opArgs = {a[4]};
		s->cond = nullptr;
		const int wasStart = retStart_, wasEnd = retEnd_;
		const int wasCur = cur_;
		retStart_ = retEnd_ = t - 1;
		while (retStart_ > from + 1 && ins_[retStart_ - 1].name.startsWith(QLatin1String("free_")))
			retStart_--;
		s->a = sub(from + 1, t, Loop());
		retStart_ = wasStart;
		retEnd_ = wasEnd;
		cur_ = wasCur;
		return true;
	}

	// for_each: [list, cursor] on the stack, the loop's top, a branch back to it.
	int forEachAt(int start, int b, const Loop &around)
	{
		const Ucasm::Insn &fe = ins_[start];
		const int T = b + 1;
		if (target(fe) != T)
			fail(QStringLiteral("for_each exit"));
		cur_ = start;
		Ent cursor = pop(2);
		E list = pop(2).e;
		Loop inner;
		inner.in = true;
		inner.start = start;
		inner.exit = T;
		inner.around = &around;
		S w = stmt(Stmt::While);
		w->each = true;
		w->lhs = varName(fe.args[0]);
		w->cond = list;
		w->expr = cursor.e;
		w->op = fe.op;
		w->opArgs = {fe.args[0], fe.args[1]};
		addStmt(w);
		w->a = sub(start + 1, b, inner);
		return T;
	}

	int loopAt(int start, int b, const Loop &around)
	{
		if (ins_[start].name == QLatin1String("for_each") || ins_[start].name == QLatin1String("for_each_string"))
			return forEachAt(start, b, around);
		const int T = b + 1;
		Loop inner;
		inner.in = true;
		inner.start = start;
		inner.exit = T;
		inner.around = &around;
		Block saved = std::move(stmts_);
		stmts_.clear();
		const std::vector<Ent> stack0 = stack_;
		const Temp temp0 = temp_;
		const int tmpn0 = tmpn_;
		const std::vector<RawOp> pending0 = pending_;
		int j = start;
		E cond;
		try
		{
			while (j < b)
			{
				const Ucasm::Insn &ins = ins_[j];
				cur_ = j;
				if (ins.name == QLatin1String("branch_false") && target(ins) == T)
				{
					cond = pop(2).e;
					if (!onlyFinders())
						fail(QStringLiteral("stack not empty at loop test"));
					break;
				}
				if (ins.name == QLatin1String("branch") || ins.name == QLatin1String("branch_false")
					|| ins.name == QLatin1String("for_each") || ins.name == QLatin1String("for_each_string")
					|| ins.name == QLatin1String("return"))
					fail(QStringLiteral("loop head"));
				step(ins);
				j += 1 + skip_;
				skip_ = 0;
			}
			if (!cond)
				fail(QStringLiteral("loop without test"));
		}
		catch (const Fail &)
		{
			stack_ = stack0;
			temp_ = temp0;
			tmpn_ = tmpn0;
			pending_ = pending0;
			skip_ = 0;
			stmts_ = std::move(saved);
			S w = stmt(Stmt::While);
			w->endless = true;
			addStmt(w);
			w->a = sub(start, b, inner);
			return T;
		}
		Block pre = std::move(stmts_);
		stmts_ = std::move(saved);
		S w = stmt(Stmt::While);
		w->cond = cond;
		w->pre = std::move(pre);
		addStmt(w);
		w->a = sub(j + 1, b, inner);
		return T;
	}

	Block sub(int lo, int hi, const Loop &loop)
	{
		std::vector<Ent> savedStack = std::move(stack_);
		const Temp savedTemp = temp_;
		stack_.clear();
		Block r = parse(lo, hi, loop);
		stack_ = std::move(savedStack);
		temp_ = savedTemp;
		return r;
	}
};

}

Block declarations(const QVector<Ucasm::Insn> &body, int frame);

// A word read (push_local) from a variable declared a block of bytes: marked, so the text says
// (word)x and the compiler does not pass the whole block.
void markWords(const Block &tree, const Block &decls)
{
	QSet<QString> blocks;
	for (const S &d : decls)
		if (d->lhs.contains(QLatin1String("bytes<")))
			for (const QString &n : d->text.split(QStringLiteral(", ")))
				blocks.insert(n);
	if (blocks.isEmpty())
		return;
	std::function<void(const E &)> expr = [&](const E &e) {
		if (!e)
			return;
		if (e->kind == Expr::Var && (e->op == 0x3e || e->op == 0x3f) && blocks.contains(e->s))
			const_cast<Expr *>(e.get())->w = 1;
		for (const E &k : e->k)
			expr(k);
		for (const E &h : e->hoist)
			expr(h);
	};
	std::function<void(const Block &)> block = [&](const Block &b) {
		for (const S &s : b)
		{
			expr(s->expr);
			expr(s->cond);
			expr(s->lhsE);
			for (const E &c : s->chain)
				expr(c);
			block(s->pre);
			block(s->a);
			block(s->b);
		}
	};
	block(tree);
}

bool decompile(const QByteArray &record, int classId, QVector<Routine> *out, QString *error)
{
	out->clear();
	if (record.size() < 12 + 0x80)
	{
		if (error)
			*error = QObject::tr("there is no script here: this class has none");
		return false;
	}
	const QByteArray code = record.mid(12);
	QVector<Ucasm::Insn> all;
	if (!Ucasm::decodeInsns(code, &all, error))
		return false;
	auto word = [&](int at) { return uint32_t(uint8_t(code[at])) | uint32_t(uint8_t(code[at + 1])) << 8
		| uint32_t(uint8_t(code[at + 2])) << 16 | uint32_t(uint8_t(code[at + 3])) << 24; };
	QHash<int, QString> eventAt;
	for (int e = 31; e >= 0; e--)
		if (const uint32_t off = word(e * 4))
			eventAt.insert(int(off), Ucode::eventName(e));
	int first = 0;
	while (first < all.size())
	{
		int last = first;
		while (last < all.size() && all[last].op != 0x79)
			last++;
		if (last < all.size())
			last++;
		Routine r;
		r.start = all[first].at;
		r.end = last < all.size() ? all[last].at : code.size();
		const QString ev = eventAt.value(r.start);
		r.name = ev.isEmpty() ? QStringLiteral("func_%1").arg(r.start, 4, 16, QLatin1Char('0')) : ev;
		const QVector<Ucasm::Insn> body = all.mid(first, last - first);
		try
		{
			Dec d(body);
			const bool locals = body.first().name == QLatin1String("locals");
			const int lo = locals ? 1 : 0;
			const int hi = body.last().name == QLatin1String("end") ? body.size() - 1 : body.size();
			r.tree = d.run(lo, hi);
			r.hasFrame = locals;
			r.frame = locals ? int(body.first().args[0]) : 0;
			const Block decls = declarations(body, locals ? r.frame : -1);
			markWords(r.tree, decls);
			r.tree.insert(r.tree.begin(), decls.begin(), decls.end());
			QStringList lines;
			render(r.tree, 1, &lines);
			r.lifted = true;
			r.text = lines.join(QChar('\n'));
		}
		catch (const Fail &f)
		{
			r.why = f.why;
			r.tree.clear();
			r.text = Ucasm::printRange(record, classId, r.start, r.end);
		}
		out->append(r);
		first = last;
	}
	return true;
}

// What the code says each local and argument is, as declaration lines: `frame N;` first (when the
// routine has `locals`), then a line per type with its names, arguments first.
Block declarations(const QVector<Ucasm::Insn> &body, int frame)
{
	QMap<int64_t, QString> type;
	auto set = [&](int64_t off, const QString &t) {
		if (!type.contains(off))
			type.insert(off, t);
	};
	for (const Ucasm::Insn &i : body)
	{
		const auto &a = i.args;
		switch (i.op)
		{
		case 0x00: case 0x3e: set(a[0], QStringLiteral("byte")); break;
		case 0x01: case 0x3f: set(a[0], QStringLiteral("int")); break;
		case 0x02: case 0x40: set(a[0], QStringLiteral("long")); break;
		case 0x41: case 0x62: case 0x69: case 0x76: set(a[0], QStringLiteral("string")); break;
		case 0x43: case 0x63: set(a[0], QStringLiteral("strings")); break;
		case 0x42: set(a[0], QStringLiteral("list<%1>").arg(a[1])); break;
		case 0x03: case 0x45: set(a[0], QStringLiteral("bytes<%1>").arg(a[1])); break;
		case 0x75: set(a[0], a[1] == 4 ? QStringLiteral("long") : QStringLiteral("int")); break;
		default: break;
		}
	}
	// Strings and lists are that, though push_local passes their handles; a block of bytes is
	// that, whatever else reads part of it.
	for (const Ucasm::Insn &i : body)
	{
		const auto &a = i.args;
		switch (i.op)
		{
		case 0x41: case 0x62: case 0x69: case 0x76: type.insert(a[0], QStringLiteral("string")); break;
		case 0x43: case 0x63: type.insert(a[0], QStringLiteral("strings")); break;
		case 0x42: type.insert(a[0], QStringLiteral("list<%1>").arg(a[1])); break;
		case 0x09: type.insert(a[0], a[2] ? QStringLiteral("strings") : QStringLiteral("list<%1>").arg(a[1])); break;
		case 0x6c: type.insert(a[0], a[1] == 1 ? QStringLiteral("string") : a[1] == 3 ? QStringLiteral("strings") : QStringLiteral("list<2>")); break;
		default: break;
		}
	}
	for (const Ucasm::Insn &i : body)
		if (i.op == 0x64 && !type.value(i.args[0]).startsWith(QLatin1String("list")) && type.value(i.args[0]) != QLatin1String("strings"))
			type.insert(i.args[0], QStringLiteral("list<2>"));
	for (const Ucasm::Insn &i : body)
		if (i.op == 0x03 || i.op == 0x45)
			type.insert(i.args[0], QStringLiteral("bytes<%1>").arg(i.args[1]));
	// list_local frees say only that it is a list; push_list_local says its element size.
	for (const Ucasm::Insn &i : body)
		if (i.op == 0x64 && !type.contains(i.args[0]))
			type.insert(i.args[0], QStringLiteral("list<2>"));
	// An argument whose string or list the routine takes over (give_heap): "own".
	for (const Ucasm::Insn &i : body)
		if (i.op == 0x6c && type.contains(i.args[0]) && !type[i.args[0]].startsWith(QLatin1String("own")))
		{
			const QString &t = type[i.args[0]];
			const int usual = t == QLatin1String("string") ? 1 : t == QLatin1String("strings") ? 3 : 2;
			type[i.args[0]] = (i.args[1] == usual ? QStringLiteral("own ") : QStringLiteral("own<%1> ").arg(i.args[1])) + t;
		}
	Block out;
	if (frame >= 0)
	{
		S f = stmt(Stmt::Decl);
		f->lhs = QStringLiteral("frame");
		f->text = QString::number(frame);
		out.push_back(f);
	}
	QStringList order;
	QHash<QString, QStringList> names;
	auto add = [&](int64_t off) {
		const QString &t = type[off];
		if (!names.contains(t))
			order << t;
		names[t] << varNameOf(off);
	};
	for (auto it = type.cbegin(); it != type.cend(); ++it)
		if (it.key() > 0)
			add(it.key());
	for (auto it = type.cend(); it != type.cbegin();)
	{
		--it;
		if (it.key() < 0)
			add(it.key());
	}
	for (const QString &t : order)
	{
		S d = stmt(Stmt::Decl);
		d->lhs = t;
		d->text = names[t].join(QStringLiteral(", "));
		out.push_back(d);
	}
	return out;
}

QString classText(const QByteArray &record, int classId, const Usecode *names, QString *error)
{
	QVector<Routine> routines;
	if (!decompile(record, classId, &routines, error))
		return QString();
	QString out = QStringLiteral("class %1").arg(classId);
	if (names && !names->className(classId).isEmpty())
		out += QStringLiteral(" %1").arg(names->className(classId));
	out += QStringLiteral("\n");
	for (const Routine &r : routines)
	{
		if (r.lifted)
			out += QStringLiteral("\nroutine %1 {    // %2\n%3\n}\n").arg(r.name).arg(r.start, 4, 16, QLatin1Char('0')).arg(r.text);
		else
			out += QStringLiteral("\nasm routine %1 {    // %2, not lifted: %3\n%4}\n").arg(r.name).arg(r.start, 4, 16, QLatin1Char('0'))
				.arg(r.why, r.text);
	}
	return out;
}

}
