#include "data/ucparse.h"

#include <QObject>
#include <QRegularExpression>
#include <QStringList>

#include <stdexcept>

using namespace Ucast;

namespace Ucparse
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

// ---- Expressions: a recursive descent parser over one line's text ----

class ExprParser
{
public:
	ExprParser(const QString &text) : t_(text) {}

	E parse()
	{
		E e = binary(0);
		skip();
		return e;
	}
	bool atEnd()
	{
		skip();
		return i_ >= t_.size();
	}
	// Consumes the text if it comes next.
	bool take(const QString &s)
	{
		skip();
		if (t_.mid(i_, s.size()) == s)
		{
			i_ += s.size();
			return true;
		}
		return false;
	}
	void expect(const QString &s)
	{
		if (!take(s))
			bad(QObject::tr("expected %1 at '%2'").arg(s, t_.mid(i_, 12)));
	}
	int pos() const { return i_; }
	QString rest() const { return t_.mid(i_); }

private:
	const QString t_;
	int i_ = 0;

	void skip()
	{
		while (i_ < t_.size() && t_[i_].isSpace())
			i_++;
	}

	// The binary operator at the cursor and its length, or "".
	QString peekOp()
	{
		skip();
		static const char *const ops[] = {"||", "&&", "==", "!=", "<=", ">=", "<<", ">>", "<", ">", "+", "-", "*", "/",
			"%", "|", "&", "^"};
		for (const char *op : ops)
		{
			const QString o = QString::fromLatin1(op);
			if (t_.mid(i_, o.size()) == o)
			{
				// "&&" before "&", "<<" before "<": the list is in that order. A '&' that starts
				// "&&" is taken above; one here is bitwise.
				return o;
			}
		}
		// "in" as a word.
		if (t_.mid(i_, 2) == QLatin1String("in") && (i_ + 2 >= t_.size() || t_[i_ + 2].isSpace()))
			return QStringLiteral("in");
		return QString();
	}

	E binary(int minPrec)
	{
		E left = unary();
		for (;;)
		{
			const QString op = peekOp();
			if (op.isEmpty())
				break;
			const int p = prec(op);
			if (p == 0 || p < minPrec)
				break;
			i_ += op.size();
			E right = binary(p + 1);
			left = make(Expr::Bin, op, {left, right});
		}
		return left;
	}

	QString word()
	{
		skip();
		int j = i_;
		while (j < t_.size() && (t_[j].isLetterOrNumber() || t_[j] == '_' || t_[j] == ':'))
			j++;
		const QString w = t_.mid(i_, j - i_);
		i_ = j;
		return w;
	}

	E unary()
	{
		skip();
		if (i_ >= t_.size())
			bad(QObject::tr("an expression is expected"));
		const QChar c = t_[i_];
		if (c == '!' && t_.mid(i_, 2) != QLatin1String("!="))
		{
			i_++;
			return make(Expr::Un, QStringLiteral("!"), {unary()});
		}
		if (c == '~')
		{
			i_++;
			return make(Expr::Un, QStringLiteral("~"), {unary()});
		}
		if (c == '*')
		{
			i_++;
			return make(Expr::Deref, QString(), {unary()});
		}
		if (c == '&')
		{
			i_++;
			skip();
			if (i_ < t_.size() && t_[i_] == '(')
			{
				i_++;
				if (take(QStringLiteral("@")))
				{
					const int64_t n = number();
					expect(QStringLiteral(")"));
					return make(Expr::Ref, QStringLiteral("@"), {}, n);
				}
				E inner = binary(0);
				expect(QStringLiteral(")"));
				return make(Expr::Ref, QString(), {inner});
			}
			return make(Expr::Addr, QString(), {unary()});
		}
		if (c == '-' && i_ + 1 < t_.size() && t_[i_ + 1].isDigit())
		{
			i_++;
			return konst(-number());
		}
		if (c == '(')
		{
			// A cast, "(long)x", or a parenthesised expression.
			const int save = i_;
			i_++;
			const QString w = word();
			if ((w == QLatin1String("long") || w == QLatin1String("int") || w == QLatin1String("ptr")) && take(QStringLiteral(")")))
				return make(Expr::Cast, w, {unary()});
			if (w == QLatin1String("word") && take(QStringLiteral(")")))
			{
				// The first word of a block of bytes: the variable, marked.
				auto v = std::make_shared<Expr>(*unary());
				v->w = 1;
				return v;
			}
			i_ = save + 1;
			E inner = binary(0);
			expect(QStringLiteral(")"));
			return inner;
		}
		if (c == '"')
			return string();
		if (c == '#')
		{
			i_++;
			return make(Expr::Const, QStringLiteral("token"), {}, number());
		}
		if (c.isDigit())
		{
			// A number, or a class::routine name ("124::10c3").
			int j = i_;
			while (j < t_.size() && t_[j].isLetterOrNumber())
				j++;
			if (t_.mid(j, 2) == QLatin1String("::"))
				return named();
			// Four hex digits for a value that fits a byte: a word all the same.
			const bool word = t_.mid(i_, 2) == QLatin1String("0x") && j - i_ == 6;
			const int64_t v = number();
			if (word && (v <= 0x7f || v >= 0xff80))
				return make(Expr::Const, QStringLiteral("word"), {}, v >= 0xff80 ? v - 0x10000 : v);
			return konst(v);
		}
		return named();
	}

	int64_t number()
	{
		skip();
		int j = i_;
		bool hex = t_.mid(i_, 2) == QLatin1String("0x");
		if (hex)
			j += 2;
		while (j < t_.size() && (hex ? t_[j].isLetterOrNumber() : t_[j].isDigit()))
			j++;
		bool ok;
		const int64_t v = t_.mid(i_, j - i_).toLongLong(&ok, 0);
		if (!ok)
			bad(QObject::tr("bad number '%1'").arg(t_.mid(i_, j - i_)));
		i_ = j;
		return v;
	}

	E string()
	{
		i_++;	// the quote
		QByteArray bytes;
		while (i_ < t_.size() && t_[i_] != '"')
		{
			if (t_[i_] == '\\' && i_ + 1 < t_.size() && (t_[i_ + 1] == '"' || t_[i_ + 1] == '\\'))
			{
				bytes.append(char(t_[i_ + 1].unicode()));
				i_ += 2;
			}
			else if (t_[i_] == '\\' && i_ + 3 < t_.size() && t_[i_ + 1] == 'x')
			{
				bool ok;
				bytes.append(char(t_.mid(i_ + 2, 2).toInt(&ok, 16)));
				if (!ok)
					bad(QObject::tr("bad escape in a string"));
				i_ += 4;
			}
			else if (t_[i_] == '\\')
				bad(QObject::tr("a \\ in a string is written \\\\; a character by its number is \\x and two hex digits"));
			else if (t_[i_].unicode() < 32 || t_[i_].unicode() > 126)
				bad(QObject::tr("'%1' in a string must be written by its number in the game's font, \\x and two hex digits").arg(t_[i_]));
			else
				bytes.append(char(t_[i_++].unicode()));
		}
		if (i_ >= t_.size())
			bad(QObject::tr("a string is not closed"));
		i_++;
		return str(bytes);
	}

	E named()
	{
		QString w = word();
		if (w.isEmpty())
			bad(QObject::tr("unexpected '%1'").arg(t_.mid(i_, 12)));
		if (w == QLatin1String("flag") && take(QStringLiteral("[")))
		{
			const int64_t bit = number();
			int width = 1;
			if (take(QStringLiteral(":")))
				width = int(number());
			expect(QStringLiteral("]"));
			return flag(bit, width);
		}
		if (w == QLatin1String("await"))
			return make(Expr::Call, w, {unary()});
		if (w == QLatin1String("spawn"))
			w += QStringLiteral(" ") + word();
		if (take(QStringLiteral("(")))
		{
			std::vector<E> args;
			if (!take(QStringLiteral(")")))
			{
				do
					args.push_back(binary(0));
				while (take(QStringLiteral(",")));
				expect(QStringLiteral(")"));
			}
			int64_t local = 0;
			if (w.startsWith(QLatin1String("search_")) && w != QLatin1String("search_next"))
				local = 0;	// set by the foreach that holds it
			return make(Expr::Call, w, args, local);
		}
		if (w == QLatin1String("pid"))
			return make(Expr::Pid);
		if (w == QLatin1String("finder"))
			return make(Expr::Finder);
		return var(w);
	}
};

E parseExpr(const QString &text)
{
	ExprParser p(text);
	E e = p.parse();
	if (!p.atEnd())
		bad(QObject::tr("unexpected '%1'").arg(p.rest().left(16)));
	return e;
}

// The offset a local_N / arg_N name stands for.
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
	bad(QObject::tr("%1 is not a local or an argument").arg(name));
}

// The position of the first " = " outside strings and brackets, or -1.
int assignAt(const QString &line)
{
	int depth = 0;
	bool inString = false;
	for (int i = 0; i < line.size(); i++)
	{
		const QChar c = line[i];
		if (inString)
		{
			if (c == '\\')
				i++;
			else if (c == '"')
				inString = false;
			continue;
		}
		if (c == '"')
			inString = true;
		else if (c == '(' || c == '[')
			depth++;
		else if (c == ')' || c == ']')
			depth--;
		else if (depth == 0 && line.mid(i, 3) == QLatin1String(" = "))
			return i;
	}
	return -1;
}

// ---- Statements: a line at a time ----

class BlockParser
{
public:
	BlockParser(const QStringList &lines) : lines_(lines) {}

	Block block()
	{
		Block out;
		depth_++;
		while (!done())
		{
			const QString line = lines_[i_];
			if (line == QLatin1String("}") || line == QLatin1String("} else {") || elseIf(line))
				break;
			at_ = i_ + 1;
			const int from = at_;
			S s = statement();
			s->line = from;
			if (s->kind == Stmt::Decl && depth_ > 1)
			{
				at_ = from;
				bad(QObject::tr("declarations go at the top of the routine"));
			}
			out.push_back(s);
		}
		depth_--;
		return out;
	}
	// Past blank lines; true at the end of the text.
	bool done()
	{
		while (i_ < lines_.size() && lines_[i_].isEmpty())
			i_++;
		return i_ >= lines_.size();
	}
	QString closing() { return lines_[i_]; }
	// The line being read, from 1, for errors.
	int line() const { return at_; }
	void mark() { at_ = i_ + 1; }

private:
	const QStringList &lines_;	// trimmed, without comments
	int i_ = 0;
	int at_ = 1;
	int depth_ = 0;

	static bool elseIf(const QString &line)
	{
		return line.startsWith(QLatin1String("} else if (")) && line.endsWith(QLatin1String(") {"));
	}

	[[noreturn]] void failHere(const QString &why) { bad(QObject::tr("%1 in '%2'").arg(why, lines_[i_])); }

	S statement()
	{
		const QString line = lines_[i_];
		if (line.startsWith(QLatin1String("if (")) && line.endsWith(QLatin1String(") {")))
			return ifStatement(line);
		if (line.startsWith(QLatin1String("while (")) && line.endsWith(QLatin1String(") {")))
			return whileStatement(line);
		if (line.startsWith(QLatin1String("foreach (")) && line.endsWith(QLatin1String(") {")))
			return foreachStatement(line);
		if (line.startsWith(QLatin1String("after (")) && line.endsWith(QLatin1String(") {")))
			return afterStatement(line);
		if (!line.endsWith(QChar(';')))
			failHere(QObject::tr("a statement (ending in ;) or a block (`if (...) {`, `while (...) {`, `foreach (... in ...) {`, `after (...) {`) is expected"));
		i_++;
		return simple(line.left(line.size() - 1));
	}

	S simple(const QString &text)
	{
		static const QRegularExpression decl(QStringLiteral("^(frame|(?:own(?:<\\d>)? )?(?:byte|int|long|string|strings|list<\\d+>|bytes<\\d+>)) (\\w+(, \\w+)*)$"));
		const QRegularExpressionMatch dm = decl.match(text);
		if (dm.hasMatch())
		{
			S s = Ucast::stmt(Stmt::Decl);
			s->lhs = dm.captured(1);
			s->text = dm.captured(2);
			return s;
		}
		if (text.startsWith(QLatin1String("if (!")) && text.endsWith(QLatin1String(") break")))
		{
			// The test of the loop it is in, or (after another one) a way out of it.
			S s = plain(text);
			s->cond = parseExpr(text.mid(5, text.size() - 5 - 7));
			return s;
		}
		static const char *const plains[] = {"set_process_info(", "exclusive()", "suspend()", "return", "break", "continue"};
		for (const char *p : plains)
			if (text == QLatin1String(p) || (text.startsWith(QLatin1String(p)) && text.startsWith(QLatin1String("set_process_info("))))
			{
				if (text.startsWith(QLatin1String("set_process_info(")))
				{
					// Both arguments must parse, as expressions.
					ExprParser ep(text.mid(17));
					S s = plain(text);
					s->cond = ep.parse();
					ep.expect(QStringLiteral(","));
					s->expr = ep.parse();
					ep.expect(QStringLiteral(")"));
					return s;
				}
				return plain(text);
			}
		static const QRegularExpression further(QStringLiteral("^(break|continue) [2-9]$"));
		if (further.match(text).hasMatch())
			return plain(text);
		if (text.startsWith(QLatin1String("push ")))
		{
			// A value left on the stack, used by nothing the text shows.
			S s = plain(text);
			s->expr = parseExpr(text.mid(5));
			return s;
		}
		if (text.startsWith(QLatin1String("await ")))
		{
			S s = Ucast::stmt(Stmt::Wait);
			s->expr = parseExpr(text.mid(6));
			return s;
		}
		if (text.startsWith(QLatin1String("implies(")) && text.endsWith(QChar(')')))
		{
			ExprParser ep(text.mid(8));
			S s = Ucast::stmt(Stmt::Implies);
			s->cond = ep.parse();
			ep.expect(QStringLiteral(","));
			s->expr = ep.parse();
			while (ep.take(QStringLiteral(",")))
				s->chain.push_back(ep.parse());
			ep.expect(QStringLiteral(")"));
			return s;
		}
		const int eq = assignAt(text);
		if (eq < 0)
		{
			S s = Ucast::stmt(Stmt::Call);
			s->expr = parseExpr(text);
			if (s->expr->kind != Expr::Call)
				bad(QObject::tr("'%1' is not a statement").arg(text));
			return s;
		}
		const QString lhs = text.left(eq);
		E value = parseExpr(text.mid(eq + 3));
		if (lhs.startsWith(QLatin1String("tmp")) && value->kind == Expr::Call)
		{
			S s = Ucast::stmt(Stmt::Call);
			s->var = lhs;
			s->expr = value;
			return s;
		}
		S s = Ucast::stmt(Stmt::Assign);
		s->lhs = lhs;
		s->expr = value;
		if (lhs.startsWith(QChar('*')))
			s->lhsE = parseExpr(lhs.mid(1));
		else if (lhs.startsWith(QLatin1String("element(")))
			s->lhsE = parseExpr(lhs);
		return s;
	}

	void close(const QString &what)
	{
		if (done() || closing() != QLatin1String("}"))
			bad(QObject::tr("the %1 that starts here is not closed").arg(what));
		i_++;
	}

	S ifStatement(const QString &line)
	{
		S s = Ucast::stmt(Stmt::If);
		s->cond = parseExpr(line.mid(4, line.size() - 4 - 3));
		const int from = at_;
		i_++;
		s->a = block();
		if (!done() && elseIf(closing()))
		{
			// The else part is one if, which takes the closing brace with it.
			s->hasElse = true;
			at_ = i_ + 1;
			const int at = at_;
			S inner = ifStatement(closing().mid(7));
			inner->line = at;
			s->b.push_back(inner);
			return s;
		}
		if (!done() && closing() == QLatin1String("} else {"))
		{
			i_++;
			s->hasElse = true;
			s->b = block();
		}
		at_ = from;
		close(QStringLiteral("if"));
		return s;
	}

	S whileStatement(const QString &line)
	{
		S s = Ucast::stmt(Stmt::While);
		const QString cond = line.mid(7, line.size() - 7 - 3);
		const int from = at_;
		i_++;
		Block body = block();
		at_ = from;
		close(QStringLiteral("while"));
		if (cond == QLatin1String("true"))
		{
			// "while (true)" is endless, unless a line "if (!test) break;" splits a test from what
			// it needs first (the printer's form of a loop whose test follows statements).
			for (size_t k = 0; k < body.size(); k++)
				if (body[k]->kind == Stmt::Plain && body[k]->text.startsWith(QLatin1String("if (!")))
				{
					s->cond = body[k]->cond;
					s->pre.assign(body.begin(), body.begin() + k);
					s->a.assign(body.begin() + k + 1, body.end());
					return s;
				}
			s->endless = true;
			s->a = std::move(body);
			return s;
		}
		s->cond = parseExpr(cond);
		s->a = std::move(body);
		return s;
	}

	S afterStatement(const QString &line)
	{
		S s = Ucast::stmt(Stmt::After);
		ExprParser ep(line.mid(7, line.size() - 7 - 2));
		s->expr = ep.parse();
		while (ep.take(QStringLiteral(",")))
			s->chain.push_back(ep.parse());
		ep.expect(QStringLiteral(")"));
		const int from = at_;
		i_++;
		s->a = block();
		at_ = from;
		close(QStringLiteral("after"));
		return s;
	}

	S foreachStatement(const QString &line)
	{
		S s = Ucast::stmt(Stmt::While);
		const QString inner = line.mid(9, line.size() - 9 - 3);
		const int in = inner.indexOf(QLatin1String(" in "));
		if (in < 0)
			failHere(QObject::tr("foreach needs 'in'"));
		const QString v = inner.left(in);
		s->cond = parseExpr(inner.mid(in + 4));
		if (s->cond->kind == Expr::Call && s->cond->s.startsWith(QLatin1String("search_")) && s->cond->s != QLatin1String("search_next"))
		{
			auto e = std::make_shared<Expr>(*s->cond);
			e->v = offsetOf(v);
			s->cond = e;
		}
		else
		{
			s->each = true;
			s->lhs = v;
		}
		const int from = at_;
		i_++;
		s->a = block();
		at_ = from;
		close(QStringLiteral("foreach"));
		return s;
	}
};

}

QString withoutComment(const QString &line)
{
	bool inString = false;
	for (int i = 0; i < line.size(); i++)
	{
		if (inString && line[i] == '\\')
			i++;
		else if (line[i] == '"')
			inString = !inString;
		else if (!inString && line[i] == '/' && i + 1 < line.size() && line[i + 1] == '/')
			return line.left(i);
	}
	return line;
}

bool parseBlock(const QString &text, Block *out, QString *error, int *line)
{
	QStringList lines = text.split(QChar('\n'));
	for (QString &l : lines)
		l = withoutComment(l).trimmed();
	BlockParser p(lines);
	try
	{
		// "if (!test) break;" is one line that is not a block: it parses as a plain statement.
		*out = p.block();
		if (!p.done())
			p.mark(), bad(QObject::tr("an unexpected '%1'").arg(p.closing()));
		return true;
	}
	catch (const Bad &b)
	{
		if (error)
			*error = b.why;
		if (line)
			*line = p.line();
		return false;
	}
}

}
