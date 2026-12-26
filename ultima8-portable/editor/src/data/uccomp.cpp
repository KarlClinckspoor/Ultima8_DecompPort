#include "data/uccomp.h"

#include <QHash>
#include <QObject>
#include <QRegularExpression>
#include <QSet>
#include <QVector>

#include <algorithm>
#include <functional>

#include "data/ucasm.h"
#include "data/ucode.h"
#include "data/usecode.h"

using namespace Ucast;

namespace Uccomp
{

namespace
{

struct Bad
{
	QString why;
};

[[noreturn]] void bad(const QString &why)
{
	throw Bad{why};
}

// A value's type: b byte, i int, l long, s string, S string list, L list (n: element size),
// B bytes (n of them), p pointer, t token.
struct Ty
{
	char k = 'i';
	int n = 0;
	int size() const
	{
		switch (k)
		{
		case 't': return 1;
		case 'l': case 'p': return 4;
		case 'B': return n;
		default: return 2;
		}
	}
	bool isLong() const { return k == 'l'; }
};

Ty ty(char k, int n = 0)
{
	Ty t;
	t.k = k;
	t.n = n;
	return t;
}

Ty parseType(const QString &s)
{
	if (s == QLatin1String("byte")) return ty('b');
	if (s == QLatin1String("int")) return ty('i');
	if (s == QLatin1String("long")) return ty('l');
	if (s == QLatin1String("string")) return ty('s');
	if (s == QLatin1String("strings")) return ty('S');
	static const QRegularExpression sized(QStringLiteral("^(list|bytes)<(\\d+)>$"));
	const QRegularExpressionMatch m = sized.match(s);
	if (m.hasMatch())
		return ty(m.captured(1) == QLatin1String("list") ? 'L' : 'B', m.captured(2).toInt());
	bad(QObject::tr("unknown type '%1'").arg(s));
}

int64_t offsetOf(const QString &name)
{
	bool ok = false;
	if (name.startsWith(QLatin1String("local_")))
	{
		const int64_t n = name.mid(6).toLongLong(&ok);
		if (ok)
			return -n;
	}
	if (name.startsWith(QLatin1String("arg_")))
	{
		const int64_t n = name.mid(4).toLongLong(&ok);
		if (ok)
			return n;
	}
	bad(QObject::tr("%1 is not a local or an argument: declare it by its place (`int local_2;`), then name it with F2").arg(name));
}

// Intrinsics by name ("Item::getX"), every overload.
const QHash<QString, QVector<int>> &intrinsicsByName()
{
	static const QHash<QString, QVector<int>> table = [] {
		QHash<QString, QVector<int>> t;
		for (int n = 0; n < Ucode::intrinsicCount(); n++)
			t[QString::fromLatin1(Ucode::intrinsic(n)->name).section(QChar('('), 0, 0)].append(n);
		return t;
	}();
	return table;
}

class Comp
{
public:
	QByteArray run(const Block &body)
	{
		for (const S &s : body)
			if (s->kind == Stmt::Decl)
			{
				line_ = s->line;
				declare(s);
			}
		if (sigs_)
			for (const S &s : body)
				if (s->kind == Stmt::Decl && s->lhs != QLatin1String("frame"))
				{
					line_ = s->line;
					checkPlaces(s);
				}
		if (frame_ >= 0)
		{
			byte(0x5a);
			byte(frame_);
		}
		// Strings and lists the caller handed over become this routine's to free.
		{
			QVector<int64_t> offs = order_;
			std::sort(offs.begin(), offs.end());
			for (int64_t off : offs)
			{
				const Ty t = varType(Ucast::varNameOf(off));
				if (off > 0 && owned_.contains(Ucast::varNameOf(off)) && (t.k == 's' || t.k == 'L' || t.k == 'S'))
				{
					byte(0x6c);
					byte(int(off));
					byte(owned_.value(Ucast::varNameOf(off)));
				}
			}
		}
		for (int64_t off : order_)
		{
			const Ty t = varType(Ucast::varNameOf(off));
			more_ = std::max(more_, int(off) + (t.k == 'b' ? 1 : t.size()) - 10);
		}
		lret_ = newLabel();
		block(body);
		finalReturn();
		byte(0x79);
		for (const Fix &f : fixes_)
		{
			if (labels_[f.label] < 0)
				bad(QObject::tr("a jump to nowhere"));
			const int rel = (labels_[f.label] - f.end) & 0xffff;
			out_[f.pos] = char(rel & 0xff);
			out_[f.pos + 1] = char(rel >> 8);
		}
		return out_;
	}

private:
	struct Fix
	{
		int pos, end, label;
	};
	struct LoopLabels
	{
		int start, back, exit;
		uint8_t list = 0;	// foreach over a list: what frees it. It and the place in it are on the stack
		int finder = 0;		// a search: the bytes it has there
	};
	QByteArray out_;
	QVector<Fix> fixes_;
	QVector<int> labels_;
	QVector<LoopLabels> loops_;
	QHash<QString, Ty> vars_;
	const Expr *below_ = nullptr;	// a reference to the value pushed just before the call
	E left_, justLeft_;		// a value a `push x;` statement left on the stack
	QHash<QString, int> owned_;	// arguments whose strings or lists the routine takes over: give_heap's kind
	QVector<int64_t> order_;	// declared locals and arguments, in declaration order
	int frame_ = -1;
	int lret_ = -1;
	int more_ = 0;			// bytes of arguments declared after the first four
public:
	const Signatures *sigs_ = nullptr;
	int line_ = 0;			// of the statement being compiled
	int classId_ = -1, start_ = 0;	// the routine
private:

	// Declared locals fit in the frame, and all fit the signed byte the instructions hold.
	void checkPlaces(const S &s)
	{
		for (const QString &n : s->text.split(QStringLiteral(", ")))
		{
			const int64_t off = offsetOf(n);
			const int size = varType(n).k == 'b' ? 1 : varType(n).size();
			if (off < -128 || off > 127)
				bad(QObject::tr("%1 is too far: a routine reaches 128 bytes of locals and of arguments").arg(n));
			if (off < 0 && -off > std::max(frame_, 0))
				bad(QObject::tr("%1 is outside the frame: write `frame %2;` or more").arg(n).arg(-off));
			if (off < 0 && off + size > 0)
				bad(QObject::tr("%1 takes %2 bytes, so it must be local_%2 or higher").arg(n).arg(size));
			if (off > 0 && off < 6)
				bad(QObject::tr("%1 is not an argument: the first is arg_6").arg(n));
		}
	}

	// A name the text uses must be declared; its type decides the code.
	void known(const QString &name) const
	{
		// (arg_0 is no argument, but a shipped routine reads it.)
		if (sigs_ && !vars_.contains(name) && name != QLatin1String("arg_0"))
		{
			offsetOf(name);
			bad(QObject::tr("%1 is not declared: add a line such as `int %1;` at the top of the routine").arg(name));
		}
	}

	// A place whose address is used needs no declaration, but a local must be in the frame.
	void inFrame(int off, const QString &name) const
	{
		if (sigs_ && off < 0 && -off > std::max(frame_, 0))
			bad(QObject::tr("%1 is outside the frame: write `frame %2;` or more").arg(name).arg(-off));
	}

	// A value must take the bytes its place does.
	void fits(const E &e, const Ty &got, int size, const QString &place) const
	{
		if (!sigs_ || got.size() == size)
			return;
		if (got.size() == 4 && size == 2)
			bad(QObject::tr("%1 takes a word and %2 is a long: write (int)").arg(place, fmt(e)));
		if (got.size() == 2 && size == 4)
			bad(QObject::tr("%1 takes a long and %2 is a word: write (long)").arg(place, fmt(e)));
		bad(QObject::tr("%1 takes %2 bytes and %3 has %4").arg(place).arg(size).arg(fmt(e)).arg(got.size()));
	}

	// The game has 1,024 bytes of flags and looks no further than the number it is given; a flag's value is a word.
	void flagFits(int64_t flag, int width) const
	{
		if (!sigs_)
			return;
		if (width < 1 || width > 16)
			bad(QObject::tr("flag[%1:%2]: a flag is 1 to 16 bits wide").arg(flag).arg(width));
		if (flag < 0 || flag + width > 8192)
			bad(QObject::tr("flag[%1]: the last flag is 8191").arg(width > 1 ? QStringLiteral("%1:%2").arg(flag).arg(width) : QString::number(flag)));
	}

	// What a routine is given is declared by how long it is, and may be the number of a list or a string.
	bool untold(const E &e) const { return e->kind == Expr::Var && e->s.startsWith(QLatin1String("arg_")) && typeOf(e).k == 'i'; }

	// Strings and lists are the numbers of memory the game frees: another number there frees what is not its own.
	void holds(const E &e, const Ty &want, const QString &place) const
	{
		if (!sigs_ || (want.k != 's' && want.k != 'S' && want.k != 'L'))
			return;
		const Ty got = typeOf(e);
		// What was chosen in a conversation is a string, and the game's own scripts take it this way.
		if (e->kind == Expr::Cast && e->k.size() == 1 && e->k[0]->kind == Expr::Var && e->k[0]->s == QLatin1String("result"))
			return;
		if (got.k == want.k || (got.k == 'L' && want.k == 'S') || e->kind == Expr::Call || untold(e)
			|| (e->kind == Expr::Var && got.k == 'i' && e->s == QLatin1String("temp")))
			return;
		// numToStr(n) + " " says what it is on its other side.
		if (e->kind == Expr::Bin && e->s == QLatin1String("+"))
			for (const E &k : e->k)
				if (typeOf(k).k == want.k)
					return;
		bad(QObject::tr("%1 is a %2, and %3 is not").arg(place, want.k == 's' ? QObject::tr("string") : QObject::tr("list"), fmt(e)));
	}

	// The routine a call or a spawn names is there, and gets the arguments its code reaches.
	// extra: what may be of those bytes and not be given (a spawn's object pointer when it has none).
	void checkCall(const QString &target, int bytes, int extra = 0) const
	{
		if (!sigs_)
			return;
		const auto it = sigs_->routines.constFind(target);
		if (it == sigs_->routines.constEnd())
			bad(QObject::tr("there is no routine %1").arg(target));
		const int most = std::max(it->needs, it->passed);
		if (bytes < it->needs)
			bad(QObject::tr("%1 needs %2 bytes of arguments and gets %3 (a word is 2, a long or a pointer 4)").arg(target).arg(it->needs).arg(bytes));
		if (bytes - extra > most)
			bad(QObject::tr("%1 takes %2 bytes of arguments and gets %3 (a word is 2, a long or a pointer 4)").arg(target).arg(most).arg(bytes));
	}

	void declare(const S &s)
	{
		if (s->lhs == QLatin1String("frame"))
		{
			bool ok = false;
			frame_ = s->text.toInt(&ok);
			// The game reads the size as a signed byte (u8/inter.cpp).
			if (!ok || frame_ < 0 || frame_ > 127)
				bad(QObject::tr("frame %1: a routine has 0 to 127 bytes of locals").arg(s->text));
			return;
		}
		const bool own = s->lhs.startsWith(QLatin1String("own"));
		int kind = 0;
		if (s->lhs.startsWith(QLatin1String("own<")))
			kind = s->lhs.mid(4, 1).toInt();
		const Ty t = parseType(own ? s->lhs.section(QChar(' '), 1) : s->lhs);
		for (const QString &n : s->text.split(QStringLiteral(", ")))
		{
			if (own)
				owned_.insert(n, kind ? kind : t.k == 's' ? 1 : t.k == 'S' ? 3 : 2);
			vars_.insert(n, t);
			order_.append(offsetOf(n));
		}
	}

	int newLabel()
	{
		labels_.append(-1);
		return labels_.size() - 1;
	}
	void place(int label) { labels_[label] = out_.size(); }
	void byte(int v) { out_.append(char(v & 0xff)); }
	void word(int v)
	{
		byte(v);
		byte(v >> 8);
	}
	void dword(int64_t v)
	{
		word(int(v & 0xffff));
		word(int((v >> 16) & 0xffff));
	}
	void jump(uint8_t op, int label)
	{
		byte(op);
		const int pos = out_.size();
		word(0);
		fixes_.append({pos, int(out_.size()), label});
	}

	Ty varType(const QString &name) const
	{
		if (name == QLatin1String("result"))
			return ty('l');
		return vars_.value(name, ty('i'));
	}

	// ---- Types, without making code ----

	static bool isTest(const QString &op)
	{
		return op == QLatin1String("==") || op == QLatin1String("!=") || op == QLatin1String("<") || op == QLatin1String("<=")
			|| op == QLatin1String(">") || op == QLatin1String(">=") || op == QLatin1String("&&") || op == QLatin1String("||")
			|| op == QLatin1String("in");
	}

	Ty typeOf(const E &e) const
	{
		switch (e->kind)
		{
		case Expr::Const: return e->s == QLatin1String("token") ? ty('t') : ty('i');
		case Expr::Var: return e->w == 1 ? ty('i') : varType(e->s);
		case Expr::Str: return ty('s');
		case Expr::Bin:
		{
			if (isTest(e->s))
				return ty('i');
			const Ty a = typeOf(e->k[0]), b = typeOf(e->k[1]);
			if (a.k == 's' || a.k == 'S' || a.k == 'L')
				return a;
			if (a.isLong() || b.isLong())
				return ty('l');
			return ty('i');
		}
		case Expr::Un: return typeOf(e->k[0]).isLong() && e->s == QLatin1String("~") ? ty('l') : ty('i');
		case Expr::Cast:
			if (e->s == QLatin1String("long")) return ty('l');
			if (e->s == QLatin1String("ptr")) return ty('p');
			return ty('i');
		case Expr::Deref: return ty('i');
		case Expr::Addr: case Expr::Ref: return ty('p');
		case Expr::Flag: case Expr::Pid: return ty('i');
		case Expr::Call:
			if (e->s == QLatin1String("list"))
			{
				const Ty el = e->k.empty() ? ty('i') : typeOf(e->k[0]);
				return el.k == 's' ? ty('S') : ty('L', el.size());
			}
			if (e->s == QLatin1String("element"))
			{
				const Ty l = typeOf(e->k[0]);
				return l.k == 'S' ? ty('s') : l.n == 4 ? ty('l') : ty('i');
			}
			if (e->s == QLatin1String("await"))
				return ty('l');
			if (sigs_ && sigs_->result.value(sigKeyOf(e)) == 0x5f)
				return ty('l');
			return ty('i');
		case Expr::Finder: return ty('i');
		}
		return ty('i');
	}

	QString sigKeyOf(const E &e) const
	{
		if (e->s.startsWith(QLatin1String("spawn ")))
			return QString();
		if (e->s.contains(QStringLiteral("::")) && e->s[0].isDigit())
			return QStringLiteral("c:%1").arg(e->s);
		const int n = chooseIntrinsic(e);
		return n < 0 ? QString() : QStringLiteral("i:%1").arg(n);
	}

	// ---- Values ----

	// Pushes e, as `want` where the expression leaves a choice (a constant, a call's result).
	Ty value(const E &e, Ty want = ty('i'))
	{
		switch (e->kind)
		{
		case Expr::Const:
			if (e->s == QLatin1String("token"))
			{
				byte(0x74);
				byte(int(e->v));
				return ty('t');
			}
			if (want.k == 'l' || want.k == 'p')
			{
				byte(0x0c);
				dword(e->v);
				return ty('l');
			}
			if (sigs_ && (e->v < -32768 || e->v > 65535))
				bad(QObject::tr("%1 does not fit a word").arg(e->v));
			if (e->s != QLatin1String("word") && e->v >= -128 && e->v <= 127)
			{
				byte(0x0a);
				byte(int(e->v));
			}
			else
			{
				byte(0x0b);
				word(int(e->v));
			}
			return ty('i');
		case Expr::Var:
		{
			if (e->s == QLatin1String("result"))
			{
				byte(0x6d);
				return ty('l');
			}
			if (e->s == QLatin1String("temp") || e->s.startsWith(QLatin1String("tmp")))
			{
				byte(want.isLong() ? 0x5f : 0x5e);
				return want.isLong() ? ty('l') : ty('i');
			}
			known(e->s);
			Ty t = varType(e->s);
			const int off = int(offsetOf(e->s));
			// The first word of a block of bytes, or a list's handle where no copy is made.
			if ((t.k == 'B' && (want.k != 'B' || e->w == 1)) || ((t.k == 'L' || t.k == 'S') && want.k == 'h'))
				t = want.isLong() ? ty('l') : ty('i');
			switch (t.k)
			{
			case 'b': byte(0x3e); byte(off); break;
			case 'l': byte(0x40); byte(off); break;
			case 's': byte(0x41); byte(off); break;
			case 'S': byte(0x43); byte(off); break;
			case 'L': byte(0x42); byte(off); byte(t.n); break;
			case 'B': byte(0x45); byte(off); byte(t.n); break;
			default: byte(0x3f); byte(off); break;
			}
			return t.k == 'b' ? ty('i') : t;
		}
		case Expr::Str:
			// A % is shown as four spaces.
			if (sigs_ && e->bytes.size() + 3 * e->bytes.count('%') > MaxText)
				bad(QObject::tr("a text of %1 characters: the game takes %2 at once").arg(e->bytes.size()).arg(int(MaxText)));
			byte(0x0d);
			word(e->bytes.size());
			out_.append(e->bytes);
			byte(0);
			return ty('s');
		case Expr::Bin:
			return binary(e, want);
		case Expr::Un:
		{
			const Ty a = value(e->k[0]);
			if (e->s == QLatin1String("~"))
				fits(e->k[0], a, 2, QStringLiteral("'~'"));
			if (e->s == QLatin1String("~"))
				byte(0x3b);
			else
				byte(a.isLong() ? 0x31 : 0x30);
			return ty('i');
		}
		case Expr::Cast:
			if (e->s == QLatin1String("long"))
			{
				fits(e->k[0], value(e->k[0]), 2, QStringLiteral("(long)"));
				byte(0x60);
				return ty('l');
			}
			if (e->s == QLatin1String("int"))
			{
				if (const Ty t = value(e->k[0], ty('l')); sigs_ && t.size() != 4)
					bad(QObject::tr("%1 is a word already: leave out the (int)").arg(fmt(e->k[0])));
				byte(0x61);
				return ty('i');
			}
			if (e->k[0]->kind == Expr::Var && varType(e->k[0]->s).k == 's')
			{
				// A string variable's own string: loading it would make a copy nothing frees.
				known(e->k[0]->s);
				byte(0x69);
				byte(int(offsetOf(e->k[0]->s)));
				return ty('p');
			}
			if (sigs_ && e->k[0]->kind == Expr::Const)
				bad(QObject::tr("(ptr) is for strings; write (long)%1").arg(fmt(e->k[0])));
			fits(e->k[0], value(e->k[0]), 2, QStringLiteral("(ptr)"));
			byte(0x6b);
			return ty('p');
		case Expr::Deref:
			fits(e->k[0], value(e->k[0], ty('p')), 4, QStringLiteral("'*'"));
			byte(0x4c);
			byte(want.size() == 4 ? 4 : 2);
			return want.size() == 4 ? ty('l') : ty('i');
		case Expr::Addr:
		{
			const E &v = e->k[0];
			if (v->kind != Expr::Var)
				bad(QObject::tr("& of what is not a variable"));
			inFrame(int(offsetOf(v->s)), v->s);
			byte(varType(v->s).k == 's' ? 0x69 : 0x4b);
			byte(int(offsetOf(v->s)));
			return ty('p');
		}
		case Expr::Ref:
			bad(QObject::tr("&(...) outside a call's arguments"));
		case Expr::Flag:
			flagFits(e->v, e->w);
			byte(0x4e);
			word(int(e->v));
			byte(e->w);
			return ty('i');
		case Expr::Pid:
			byte(0x59);
			return ty('i');
		case Expr::Call:
		{
			const Ty t = call(e, true, want);
			return t;
		}
		case Expr::Finder:
			bad(QObject::tr("a finder is not a value"));
		}
		return ty('i');
	}

	Ty binary(const E &e, Ty want)
	{
		const QString &op = e->s;
		const Ty ta = typeOf(e->k[0]), tb = typeOf(e->k[1]);
		if (op == QLatin1String("<<") || op == QLatin1String(">>"))
		{
			fits(e->k[1], value(e->k[1]), 2, QStringLiteral("'%1'").arg(op));
			fits(e->k[0], value(e->k[0]), 2, QStringLiteral("'%1'").arg(op));
			byte(op == QLatin1String("<<") ? 0x3c : 0x3d);
			return ty('i');
		}
		if (op == QLatin1String("in"))
		{
			const Ty el = value(e->k[0]);
			const Ty l = value(e->k[1]);
			if (sigs_ && l.k != 'L' && l.k != 'S' && !untold(e->k[1]))
				bad(QObject::tr("%1 is not a list").arg(fmt(e->k[1])));
			fits(e->k[0], el, l.k == 'S' ? 2 : l.n ? l.n : 2, fmt(e->k[1]));
			byte(0x38);
			byte(el.size());
			byte(l.k == 'S' ? 1 : 0);
			return ty('i');
		}
		const bool lists = ta.k == 'L' || ta.k == 'S' || tb.k == 'L' || tb.k == 'S';
		if (lists && (op == QLatin1String("^") || op == QLatin1String("-") || op == QLatin1String("+")))
		{
			const bool strs = ta.k == 'S' || tb.k == 'S';
			const Ty lt = ta.k == 'L' ? ta : tb.k == 'L' ? tb : ty('S');
			for (const E &k : e->k)
				holds(k, lt, QObject::tr("what '%1' takes here").arg(op));
			value(e->k[0]);
			value(e->k[1]);
			if (op == QLatin1String("+"))
				byte(0x17);
			else
			{
				const bool x = op == QLatin1String("^");
				byte(strs ? (x ? 0x19 : 0x1a) : (x ? 0x18 : 0x1b));
				byte(strs ? 2 : lt.n);
			}
			return strs ? ty('S') : lt;
		}
		if (ta.k == 's' || tb.k == 's')
		{
			for (const E &k : e->k)
				holds(k, ty('s'), QObject::tr("what '%1' takes here").arg(op));
			value(e->k[0]);
			value(e->k[1]);
			if (op == QLatin1String("+"))
			{
				byte(0x16);
				return ty('s');
			}
			if (op == QLatin1String("=="))
			{
				byte(0x26);
				return ty('i');
			}
			bad(QObject::tr("'%1' on strings").arg(op));
		}
		static const QHash<QString, int> ops{{"+", 0x14}, {"-", 0x1c}, {"*", 0x1e}, {"/", 0x20}, {"%", 0x22},
			{"==", 0x24}, {"<", 0x28}, {"<=", 0x2a}, {">", 0x2c}, {">=", 0x2e}, {"&&", 0x32}, {"||", 0x34},
			{"!=", 0x36}, {"&", 0x39}, {"|", 0x3a}};
		if (!ops.contains(op))
			bad(QObject::tr("unknown operator '%1'").arg(op));
		const bool isLong = (ta.isLong() || tb.isLong() || (want.isLong() && !isTest(op))) && op != QLatin1String("&")
			&& op != QLatin1String("|");
		for (const E &k : e->k)
			fits(k, value(k, isLong ? ty('l') : ty('i')), isLong ? 4 : 2, QStringLiteral("'%1'").arg(op));
		byte(ops[op] + (isLong ? 1 : 0));
		return isLong && !isTest(op) ? ty('l') : ty('i');
	}

	// ---- Calls ----

	// The argument types a call takes: an intrinsic's signature, else what the arguments are.
	QVector<Ty> intrinsicArgs(int n) const
	{
		QVector<Ty> out;
		const Ucode::Intrinsic *in = Ucode::intrinsic(n);
		if (in->member)
			out << ty('p');
		for (const char *c = in->args; *c; c++)
			out << (*c == 'p' ? ty('p') : *c == 'l' ? ty('l') : ty('i'));
		return out;
	}

	int chooseIntrinsic(const E &e) const
	{
		const QVector<int> cands = intrinsicsByName().value(e->s);
		if (cands.isEmpty())
		{
			if (e->s.startsWith(QLatin1String("intrinsic_")))
			{
				bool ok = false;
				const int n = e->s.mid(10).toInt(&ok);
				return ok && Ucode::intrinsic(n) ? n : -1;
			}
			return -1;
		}
		int fallback = -1;
		for (int n : cands)
		{
			const QVector<Ty> want = intrinsicArgs(n);
			if (want.size() != int(e->k.size()))
				continue;
			bool fits = true;
			for (int k = 0; k < want.size(); k++)
				if ((typeOf(e->k[k]).size() == 4) != (want[k].size() == 4) && e->k[k]->kind != Expr::Const)
					fits = false;
			if (fits)
				return n;
			if (fallback < 0)
				fallback = n;
		}
		return fallback >= 0 ? fallback : cands.first();
	}

	// The frees after a call of what it was given and does not keep: a string made for a
	// (ptr) argument, a list made for it. Each names its argument's place below the top.
	void freeArguments(const std::vector<E> &args, const QVector<Ty> &want)
	{
		QVector<QPair<int, int>> frees;	// opcode, place
		int off = 0;
		for (size_t k = 0; k < args.size(); k++)
		{
			const E &a = args[k];
			const Ty t = a->kind == Expr::Ref ? ty('p') : k < size_t(want.size()) ? want[k] : typeOf(a);
			const Ty own = typeOf(a);
			if (a->kind == Expr::Cast && a->s == QLatin1String("ptr") && a->k[0]->kind != Expr::Var)
				frees.append({0x65, off});
			else if (own.k == 's' || own.k == 'S' || own.k == 'L')
				frees.append({own.k == 's' ? 0x65 : own.k == 'S' ? 0x67 : 0x66, off});
			off += t.size();
		}
		for (int k = frees.size(); k-- > 0;)
		{
			byte(frees[k].first);
			byte(frees[k].second);
		}
	}

	// Pushes the arguments, last first, with what &(...) points at pushed before them all.
	// Returns the bytes pushed.
	int arguments(const std::vector<E> &args, const QVector<Ty> &want, int *hoisted = nullptr)
	{
		int depth = 0;
		QHash<const Expr *, int> at;	// a referenced value: the depth just after it was pushed
		QHash<int, int> ownAt;		// the same for the arguments themselves
		for (size_t k = args.size(); k-- > 0;)
			if (args[k].get() == below_)
				at.insert(args[k].get(), 0);
			else if (args[k]->kind == Expr::Ref && args[k]->s != QLatin1String("@"))
			{
				const Ty t = value(args[k]->k[0]);
				depth += t.size();
				at.insert(args[k].get(), depth);
			}
		if (hoisted)
			*hoisted = depth;
		for (size_t k = args.size(); k-- > 0;)
		{
			const E &a = args[k];
			if (a->kind == Expr::Ref)
			{
				const int target = a->s == QLatin1String("@") ? ownAt.value(int(a->v), -1) : at.value(a.get(), -1);
				if (target < 0)
					bad(QObject::tr("&(@%1) is not an argument after it").arg(a->v));
				byte(0x6f);
				byte(-(depth - target));
				depth += 4;
				continue;
			}
			const Ty t = value(a, k < size_t(want.size()) ? want[k] : typeOf(a));
			if (k < size_t(want.size()))
				fits(a, t, want[k].size(), QObject::tr("argument %1").arg(k + 1));
			depth += t.size();
			ownAt.insert(int(k), depth);
		}
		return depth;
	}

	Ty call(const E &e, bool used, Ty want)
	{
		if (e->s == QLatin1String("list"))
		{
			if (sigs_ && e->k.size() > 127)
				bad(QObject::tr("a list is written with at most 127 things; this one has %1. Join two with +").arg(e->k.size()));
			int size = 2;
			const Ty first = e->k.empty() ? ty('i') : typeOf(e->k[0]);
			for (size_t k = e->k.size(); k-- > 0;)
			{
				const Ty t = value(e->k[k], first);
				if (k + 1 < e->k.size() || first.isLong())
					fits(e->k[k], t, first.size(), QObject::tr("a list whose first thing is %1").arg(fmt(e->k[0])));
				if (sigs_ && (t.k == 's') != (first.k == 's'))
					bad(QObject::tr("a list is all strings or all numbers: %1 is not as %2").arg(fmt(e->k[k]), fmt(e->k[0])));
				size = t.size();
			}
			byte(0x0e);
			byte(size);
			byte(int(e->k.size()));
			return ty('L', size);
		}
		if (e->s == QLatin1String("element"))
		{
			const Ty l = typeOf(e->k[0]);
			if (sigs_ && l.k != 'L' && l.k != 'S' && !untold(e->k[0]))
				bad(QObject::tr("%1 is not a list").arg(fmt(e->k[0])));
			value(e->k[0], ty('h'));
			fits(e->k[1], value(e->k[1]), 2, QObject::tr("an element's number"));
			byte(0x44);
			byte(l.k == 'S' ? 2 : l.n ? l.n : 2);
			byte(l.k == 'S' ? 1 : 0);
			return l.k == 'S' ? ty('s') : l.n == 4 ? ty('l') : ty('i');
		}
		if (e->s == QLatin1String("await"))
		{
			byte(0x59);
			wait(e->k[0]);
			byte(0x12);
			byte(0x53);
			byte(0x6d);
			return ty('l');
		}
		if (e->s == QLatin1String("search_next"))
		{
			byte(0x73);
			return ty('i');
		}
		int pushed = 0;
		std::function<void()> freeAfter;
		QString sigKey;
		bool noAdjust = false;
		if (e->s.startsWith(QLatin1String("spawn ")))
		{
			const QString target = e->s.mid(6);
			// The object pointer goes last, and the instruction takes it. push x; spawn f(&(x)):
			// the object is the value left on the stack.
			if (!below_ && left_ && e->k.size() == 1 && e->k[0]->kind == Expr::Ref && !e->k[0]->k.empty()
				&& fmt(e->k[0]->k[0]) == fmt(left_))
				below_ = e->k[0].get();
			left_ = nullptr;
			std::vector<E> args(e->k.begin() + 1, e->k.end());
			QVector<Ty> want, all{ty('p')};
			for (const E &a : args)
				want << typeOf(a);
			all << want;
			int hoisted = 0;
			if (sigs_ && e->k.empty())
				bad(QObject::tr("a spawn's first argument is the object it runs for (0 for none)"));
			pushed = arguments(e->k, all, &hoisted) - 4;
			// With no object (0), the routine's first argument is what comes after it.
			const bool none = !e->k.empty() && e->k[0]->kind == Expr::Const && e->k[0]->v == 0;
			checkCall(target, pushed - hoisted + 4, none ? 4 : 0);
			if (sigs_ && sigs_->routines.value(target).borrows)
				bad(QObject::tr("%1 runs after this routine has freed the string or list it is given: declare it `own` there").arg(target));
			below_ = nullptr;
			freeAfter = [=] { freeArguments(args, want); };
			byte(0x57);
			byte(pushed - hoisted);
			noAdjust = pushed == hoisted;
			byte(none ? 0 : 2);
			word(target.section(QStringLiteral("::"), 0, 0).toInt());
			word(target.section(QStringLiteral("::"), 1, 1).toInt(nullptr, 16));
		}
		else if (e->s.contains(QStringLiteral("::")) && e->s[0].isDigit())
		{
			QVector<Ty> want;
			for (const E &a : e->k)
				want << typeOf(a);
			int hoisted = 0;
			pushed = arguments(e->k, want, &hoisted);
			checkCall(e->s, pushed - hoisted);
			byte(0x11);
			word(e->s.section(QStringLiteral("::"), 0, 0).toInt());
			word(e->s.section(QStringLiteral("::"), 1, 1).toInt(nullptr, 16));
			freeAfter = [=] { freeArguments(e->k, want); };
			sigKey = QStringLiteral("c:%1").arg(e->s);
		}
		else
		{
			const int n = chooseIntrinsic(e);
			if (n < 0)
				bad(QObject::tr("unknown routine %1").arg(e->s));
			if (sigs_ && intrinsicArgs(n).size() != int(e->k.size()))
				bad(QObject::tr("%1 takes %2 arguments%3 and gets %4: %5").arg(e->s).arg(intrinsicArgs(n).size())
					.arg(Ucode::intrinsic(n)->member ? QObject::tr(", its object first,") : QString()).arg(e->k.size())
					.arg(QString::fromLatin1(Ucode::intrinsic(n)->name)));
			pushed = arguments(e->k, intrinsicArgs(n));
			byte(0x0f);
			byte(Ucode::intrinsicArgBytes(n));
			word(n);
			const QVector<Ty> want = intrinsicArgs(n);
			freeAfter = [=] { freeArguments(e->k, want); };
			sigKey = QStringLiteral("i:%1").arg(n);
		}
		if (freeAfter)
			freeAfter();
		if (pushed > 0 && !noAdjust)
		{
			byte(0x6e);
			byte(-pushed);
		}
		if (used)
		{
			uint8_t op = want.isLong() ? 0x5f : 0x5e;
			if (sigs_ && sigs_->result.contains(sigKey))
				op = sigs_->result[sigKey];
			byte(op);
			return op == 0x5f ? ty('l') : ty('i');
		}
		return ty('i');
	}

	// ---- Statements ----

	// The process id under it waits for the process x starts.
	void wait(const E &x)
	{
		value(x);
		byte(0x54);
		byte(1);
		byte(1);
	}

	// after (x, y) { ... }: a process of its own with a copy of the locals, and a way out of its own.
	void after(const S &s)
	{
		if (classId_ < 0)
			bad(QObject::tr("an after block needs a routine to be in"));
		// It runs at once, waiting for nothing, unless it stops there itself.
		if (sigs_ && (s->a.size() < 2 || !s->a[0]->text.startsWith(QLatin1String("set_process_info(")) || s->a[1]->text != QLatin1String("suspend()")))
			bad(QObject::tr("an after block begins with `set_process_info(1, 0);` (or another type and item) and `suspend();`"));
		byte(0x58);
		word(classId_);
		word(start_);
		const int code = int(out_.size());
		word(0);
		byte(2);
		byte(more_);
		wait(s->expr);
		for (const E &c : s->chain)
			wait(c);
		byte(0x12);
		const int end = newLabel();
		jump(0x52, end);
		out_[code] = char(out_.size() & 0xff);
		out_[code + 1] = char(out_.size() >> 8);
		byte(0x5a);
		byte(0);
		const QVector<LoopLabels> loops = loops_;
		const int lret = lret_;
		loops_.clear();
		lret_ = newLabel();
		block(s->a);
		place(lret_);
		byte(0x50);
		loops_ = loops;
		lret_ = lret;
		place(end);
	}

	void block(const Block &b)
	{
		for (const S &s : b)
			statement(s);
	}

	void freeLocals()
	{
		QVector<int64_t> offs = order_;
		std::sort(offs.begin(), offs.end(), [](int64_t a, int64_t b) { return a > b; });
		for (int64_t off : offs)
		{
			const Ty t = varType(Ucast::varNameOf(off));
			if (off < 0 && (t.k == 's' || t.k == 'S' || t.k == 'L'))
			{
				byte(t.k == 's' ? 0x62 : t.k == 'S' ? 0x63 : 0x64);
				byte(int(off));
			}
		}
	}

	void finalReturn()
	{
		place(lret_);
		freeLocals();
		byte(0x50);
	}

	// The instruction before leaves its value on the stack. Once is no harm; at every turn of a loop it is.
	void dropLeft(int size)
	{
		if (loops_.isEmpty())
			return;
		byte(0x6e);
		byte(-size);
	}

	// Jumps to a place of the nth loop out. What the loops it leaves keep on the stack goes first, unless the
	// jump ends in no loop: there it stays till the routine returns, as in the game's own code.
	void leave(int n, bool past)
	{
		const LoopLabels &to = loops_[loops_.size() - n];
		if (loops_.size() > n || !past)
			for (int k = 1; k < n + (past ? 1 : 0); k++)
			{
				const LoopLabels &l = loops_[loops_.size() - k];
				if (l.list)
				{
					byte(l.list);
					byte(2);
					byte(0x6e);
					byte(-4);
				}
				else if (l.finder && k < n)	// at its own exit the search does it
				{
					byte(0x6e);
					byte(-l.finder);
				}
			}
		jump(0x52, past ? to.exit : to.start);
	}

	void assign(const S &s)
	{
		const QString &lhs = s->lhs;
		if (lhs == QLatin1String("result"))
		{
			fits(s->expr, value(s->expr, ty('l')), 4, lhs);
			byte(0x08);
			return;
		}
		if (lhs == QLatin1String("temp"))
		{
			const Ty t = value(s->expr);
			byte(t.isLong() ? 0x13 : 0x12);
			return;
		}
		static const QRegularExpression flagRe(QStringLiteral("^flag\\[(\\d+)(?::(\\d+))?\\]$"));
		const QRegularExpressionMatch fm = flagRe.match(lhs);
		if (fm.hasMatch())
		{
			flagFits(fm.captured(1).toLongLong(), fm.captured(2).isEmpty() ? 1 : fm.captured(2).toInt());
			fits(s->expr, value(s->expr), 2, lhs);
			byte(0x4f);
			word(fm.captured(1).toInt());
			byte(fm.captured(2).isEmpty() ? 1 : fm.captured(2).toInt());
			return;
		}
		if (lhs.startsWith(QChar('*')))
		{
			const Ty t = value(s->expr);
			const E p = s->lhsE ? s->lhsE : Ucast::var(lhs.mid(1));
			fits(p, value(p, ty('p')), 4, QStringLiteral("'*'"));
			byte(0x4d);
			byte(t.size());
			return;
		}
		if (lhs.startsWith(QLatin1String("element(")) && s->lhsE && s->lhsE->k.size() == 2)
		{
			const E &list = s->lhsE->k[0];
			if (list->kind != Expr::Var)
				bad(QObject::tr("%1: only a list in a variable can be changed").arg(lhs));
			known(list->s);
			const Ty l = varType(list->s);
			if (l.k != 'L' && l.k != 'S')
				bad(QObject::tr("%1 is not declared a list").arg(list->s));
			const int size = l.k == 'S' ? 2 : l.n ? l.n : 2;
			fits(s->expr, value(s->expr, size == 4 ? ty('l') : ty('i')), size, lhs);
			value(s->lhsE->k[1]);
			byte(0x09);
			byte(int(offsetOf(list->s)));
			byte(size);
			byte(l.k == 'S' ? 1 : 0);
			dropLeft(size);
			return;
		}
		known(lhs);
		Ty t = varType(lhs);
		const int off = int(offsetOf(lhs));
		// A word or long put in the first part of a block of bytes.
		if (t.k == 'B' && typeOf(s->expr).size() != t.n && typeOf(s->expr).k != 'B')
			t = typeOf(s->expr).isLong() ? ty('l') : ty('i');
		holds(s->expr, t, lhs);
		const Ty got = value(s->expr, t.k == 'b' ? ty('i') : t);
		fits(s->expr, got, t.k == 'b' ? 2 : t.size(), lhs);
		if (sigs_ && s->expr->kind == Expr::Str && t.k != 's')
			bad(QObject::tr("%1 is not declared a string").arg(lhs));
		if (t.k == 's' || t.k == 'S' || t.k == 'L')
		{
			byte(t.k == 's' ? 0x62 : t.k == 'S' ? 0x63 : 0x64);
			byte(off);
		}
		switch (t.k)
		{
		case 'b': byte(0x00); byte(off); break;
		case 'l': byte(0x02); byte(off); break;
		case 'B': byte(0x03); byte(off); byte(t.n); dropLeft(t.n); break;
		default: byte(0x01); byte(off); break;
		}
	}

	void statement(const S &s)
	{
		// A value the statement before left on the stack (push x;), for a reference to it.
		left_ = justLeft_;
		justLeft_ = nullptr;
		line_ = s->line;
		switch (s->kind)
		{
		case Stmt::Decl:
			break;
		case Stmt::Assign:
			assign(s);
			break;
		case Stmt::Plain:
			if (s->text.startsWith(QLatin1String("set_process_info(")))
			{
				value(s->cond);
				value(s->expr);
				byte(0x77);
			}
			else if (s->text.startsWith(QLatin1String("push ")))
			{
				value(s->expr);
				justLeft_ = s->expr;
			}
			else if (s->text == QLatin1String("exclusive()"))
				byte(0x78);
			else if (s->text == QLatin1String("suspend()"))
				byte(0x53);
			else if (s->text == QLatin1String("return"))
				jump(0x52, lret_);
			else if (const int n = s->text.section(QLatin1Char(' '), 1).toInt(); n > 1 && !s->expr)
			{
				if (loops_.size() < n)
					bad(QObject::tr("%1: there are not that many loops around it").arg(s->text));
				leave(n, s->text.startsWith(QLatin1String("break")));
			}
			else if (s->text == QLatin1String("break"))
			{
				if (loops_.isEmpty())
					bad(QObject::tr("break outside a loop"));
				leave(1, true);
			}
			else if (s->text == QLatin1String("continue"))
			{
				if (loops_.isEmpty())
					bad(QObject::tr("continue outside a loop"));
				jump(0x52, loops_.last().start);
			}
			else if (s->text.startsWith(QLatin1String("if (!")) && s->cond)
			{
				// A second way out of a loop.
				if (loops_.isEmpty())
					bad(QObject::tr("break outside a loop"));
				test(s->cond);
				if (loops_.last().list && loops_.size() > 1)
				{
					const int go = newLabel(), stay = newLabel();
					jump(0x51, go);
					jump(0x52, stay);
					place(go);
					leave(1, true);
					place(stay);
				}
				else
					jump(0x51, loops_.last().exit);
			}
			else
				bad(QObject::tr("cannot compile '%1'").arg(s->text));
			break;
		case Stmt::Wait:
			byte(0x59);
			value(s->expr);
			byte(0x54);
			byte(1);
			byte(1);
			byte(0x12);
			byte(0x53);
			break;
		case Stmt::Implies:
		{
			value(s->cond);
			// implies(1, spawn f(&(1))): the spawn's object is the value just pushed.
			const E &x = s->expr;
			if (x->kind == Expr::Call && x->s.startsWith(QLatin1String("spawn ")) && x->k.size() == 1
				&& x->k[0]->kind == Expr::Ref && !x->k[0]->k.empty() && fmt(x->k[0]->k[0]) == fmt(s->cond))
				below_ = x->k[0].get();
			value(s->expr);
			below_ = nullptr;
			byte(0x54);
			byte(1);
			byte(1);
			for (const E &c : s->chain)
			{
				value(c);
				byte(0x54);
				byte(1);
				byte(1);
			}
			byte(0x12);
			break;
		}
		case Stmt::After:
			after(s);
			break;
		case Stmt::Call:
			call(s->expr, false, ty('i'));
			break;
		case Stmt::If:
		{
			test(s->cond);
			const int lelse = newLabel(), lend = newLabel();
			jump(0x51, lelse);
			block(s->a);
			if (s->hasElse)
			{
				jump(0x52, lend);
				place(lelse);
				block(s->b);
				place(lend);
			}
			else
				place(lelse);
			break;
		}
		case Stmt::While:
			loop(s);
			break;
		}
	}

	// A test for a branch, which takes a word.
	void test(const E &e)
	{
		const Ty t = value(e);
		if (sigs_ && t.size() != 2)
			bad(QObject::tr("a test is a word: compare %1 with something").arg(fmt(e)));
	}

	void loop(const S &s)
	{
		LoopLabels l{newLabel(), newLabel(), newLabel()};
		const bool search = !s->each && s->cond && s->cond->kind == Expr::Call && s->cond->s.startsWith(QLatin1String("search_"));
		if (s->each)
		{
			known(s->lhs);
			const Ty lt = value(s->cond);
			if (sigs_ && lt.k != 'L' && lt.k != 'S' && !untold(s->cond))
				bad(QObject::tr("foreach goes over a list, and %1 is not one").arg(fmt(s->cond)));
			l.list = lt.k == 'S' ? 0x67 : 0x66;
			byte(0x0b);
			word(0xffff);
			place(l.start);
			byte(lt.k == 'S' ? 0x76 : 0x75);
			byte(int(offsetOf(s->lhs)));
			byte(lt.k == 'S' ? 2 : lt.n ? lt.n : 2);
			const int pos = out_.size();
			word(0);
			fixes_.append({pos, int(out_.size()), l.exit});
			loops_.append(l);
			block(s->a);
			loops_.removeLast();
			place(l.back);
			jump(0x52, l.start);
			place(l.exit);
			return;
		}
		if (search)
		{
			static const QHash<QString, int> kinds{{"search_area", 2}, {"search_area_deep", 3}, {"search_container", 4},
				{"search_container_deep", 5}, {"search_on_top_of", 6}};
			const E &c = s->cond;
			if (sigs_ && (c->k.size() < 2 || (!kinds.contains(c->s) && c->s.mid(7).toInt() == 0)))
				bad(QObject::tr("%1 is not a search").arg(fmt(c)));
			inFrame(int(c->v), Ucast::varNameOf(c->v));
			int tokens = 0;
			for (size_t k = 2; k < c->k.size(); k++)
				tokens += value(c->k[k]).size();
			value(c->k[1]);
			value(c->k[0]);
			byte(0x70);
			byte(int(c->v));
			byte(tokens);
			byte(kinds.value(c->s, c->s.mid(7).toInt()));
			place(l.start);
			jump(0x51, l.exit);
			// `continue` goes on with the search, so it goes to search_next, which leaves the word the
			// jump at the start takes.
			// What the search left: the engine's finder (its size by kind, the tokens copied into
			// it) and the variable's place.
			static const QHash<int, int> left{{2, 52}, {3, 52}, {4, 40}, {5, 42}, {6, 61}};
			l.finder = left.value(kinds.value(c->s, c->s.mid(7).toInt()), tokens + 4);
			LoopLabels inside = l;
			inside.start = newLabel();
			loops_.append(inside);
			block(s->a);
			loops_.removeLast();
			place(inside.start);
			byte(0x73);
			place(l.back);
			jump(0x52, l.start);
			place(l.exit);
			byte(0x6e);
			byte(-l.finder);
			return;
		}
		place(l.start);
		if (!s->endless)
		{
			loops_.append(l);
			block(s->pre);
			loops_.removeLast();
			line_ = s->cond && s->line ? s->line : line_;
			test(s->cond);
			jump(0x51, l.exit);
		}
		loops_.append(l);
		block(s->a);
		loops_.removeLast();
		place(l.back);
		jump(0x52, l.start);
		place(l.exit);
	}
};

}

QString routineKey(int classId, int offset)
{
	return QStringLiteral("%1::%2").arg(classId).arg(offset, 4, 16, QLatin1Char('0'));
}

int argumentBytes(const Block &body)
{
	int most = 0;
	try
	{
		for (const S &s : body)
		{
			if (s->kind != Stmt::Decl || s->lhs == QLatin1String("frame"))
				continue;
			const Ty t = parseType(s->lhs.startsWith(QLatin1String("own")) ? s->lhs.section(QChar(' '), 1) : s->lhs);
			for (const QString &n : s->text.split(QStringLiteral(", ")))
				if (const int64_t off = offsetOf(n); off >= 6)
					most = std::max(most, int(off) + t.size() - 6);
		}
	}
	catch (const Bad &)
	{
		// compile says what is wrong with the declaration.
	}
	return most;
}

int localBytes(const Block &body)
{
	int most = 0;
	for (const S &s : body)
		if (s->kind == Stmt::Decl && s->lhs != QLatin1String("frame"))
			for (const QString &n : s->text.split(QStringLiteral(", ")))
				if (n.startsWith(QLatin1String("local_")))
					most = std::max(most, n.mid(6).toInt());
	return most;
}

bool borrows(const Block &body)
{
	for (const S &s : body)
		if (s->kind == Stmt::Decl && (s->lhs.startsWith(QLatin1String("string")) || s->lhs.startsWith(QLatin1String("list")))
			&& s->text.contains(QLatin1String("arg_")))
			return true;
	return false;
}

// The argument bytes an instruction reaches, as Signatures::Args::needs.
static int reaches(const Ucasm::Insn &i)
{
	int size = 0;
	switch (i.op)
	{
	case 0x00: case 0x01: case 0x3e: case 0x3f: case 0x41: case 0x43: case 0x42: case 0x62: case 0x63: case 0x64:
		size = 2;
		break;
	case 0x02: case 0x40:
		size = 4;
		break;
	case 0x03: case 0x45:
		size = int(i.args[1]);
		break;
	default:
		return 0;
	}
	return i.args[0] >= 6 ? int(i.args[0]) + size - 6 : 0;
}

Signatures signatures(const Usecode &u)
{
	Signatures s;
	QHash<QString, QHash<int, int>> seen;
	for (int k = 0; k < u.classCount(); k++)
	{
		if (!u.hasClass(k))
			continue;
		QVector<Ucasm::Insn> v;
		if (!Ucasm::decodeInsns(u.record(k).mid(12), &v, nullptr))
			continue;
		QString routine;
		for (int i = 0; i < v.size(); i++)
		{
			if (routine.isEmpty())
			{
				routine = routineKey(k, v[i].at);
				s.routines[routine];
			}
			Signatures::Args &own = s.routines[routine];
			own.needs = std::max(own.needs, reaches(v[i]));
			if (v[i].op == 0x79)
				routine.clear();
			if (v[i].op == 0x57)
			{
				int &p = s.routines[routineKey(int(v[i].args[2]), int(v[i].args[3]))].passed;
				p = std::max(p, int(v[i].args[0]) + 4);
			}
			if (v[i].op == 0x11)
			{
				int j = i + 1;
				while (j < v.size() && v[j].name.startsWith(QLatin1String("free_")))
					j++;
				if (j < v.size() && v[j].op == 0x6e)
				{
					int &p = s.routines[routineKey(int(v[i].args[0]), int(v[i].args[1]))].passed;
					p = std::max(p, int(-v[j].args[0]));
				}
			}
			QString key;
			if (v[i].op == 0x0f)
				key = QStringLiteral("i:%1").arg(v[i].args[1]);
			else if (v[i].op == 0x11)
				key = QStringLiteral("c:%1::%2").arg(v[i].args[0]).arg(v[i].args[1], 4, 16, QLatin1Char('0'));
			else
				continue;
			int j = i + 1;
			while (j < v.size() && (v[j].name.startsWith(QLatin1String("free_")) || v[j].op == 0x6e))
				j++;
			if (j < v.size() && (v[j].op == 0x5d || v[j].op == 0x5e || v[j].op == 0x5f))
				seen[key][v[j].op]++;
		}
	}
	// A few shipped routines read a byte past what they are given: what is passed is right.
	for (Signatures::Args &a : s.routines)
		if (a.passed > 0)
			a.needs = std::min(a.needs, a.passed);
	for (auto it = seen.cbegin(); it != seen.cend(); ++it)
	{
		int best = 0, bestN = -1;
		for (auto o = it.value().cbegin(); o != it.value().cend(); ++o)
			if (o.value() > bestN)
			{
				best = o.key();
				bestN = o.value();
			}
		s.result.insert(it.key(), uint8_t(best));
	}
	return s;
}

QByteArray compile(const Block &body, const Signatures *sigs, QString *error, int *line, int classId, int start)
{
	Comp c;
	c.sigs_ = sigs;
	c.classId_ = classId;
	c.start_ = start;
	try
	{
		return c.run(body);
	}
	catch (const Bad &b)
	{
		if (error)
			*error = b.why;
		if (line)
			*line = c.line_;
		return QByteArray();
	}
}

}
